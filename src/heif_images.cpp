#include <cyimagelab/embedded.hpp>

#include "detail.hpp"

#ifdef CYIMAGELAB_WITH_LIBHEIF
#include "shared_library.hpp"
#include <libheif/heif.h>

#include <algorithm>
#include <cstring>
#include <unordered_set>

namespace cyimagelab {
namespace {

void require_heif(heif_error error) {
    if (error.code != heif_error_Ok) {
        const auto code = error.code == heif_error_Unsupported_filetype || error.code == heif_error_Unsupported_feature
            ? ErrorCode::unsupported : ErrorCode::malformed;
        throw Error(code, "libheif: " + std::string(error.message ? error.message : "no diagnostic"));
    }
}

} // namespace

std::vector<EmbeddedImage> read_heif_images(const Image& image, const std::filesystem::path& runtime,
                                           EmbeddedOptions options) {
    if (image.format() != ImageFormat::heif && image.format() != ImageFormat::avif) {
        throw Error(ErrorCode::unsupported, "Container image extraction requires HEIF or AVIF.");
    }
    if (!options.max_items || options.max_items > 256 || !options.max_total_bytes) {
        throw Error(ErrorCode::invalid_argument, "Invalid embedded image limits.");
    }
    if (image.bytes().size() > options.limits.max_file_bytes) throw Error(ErrorCode::limit, "Container exceeds the byte limit.");
    const detail::SharedLibrary library(runtime);
#define HEIF_API(name) const auto name = library.symbol<decltype(&::name)>(#name)
    HEIF_API(heif_init);
    HEIF_API(heif_deinit);
    HEIF_API(heif_context_alloc);
    HEIF_API(heif_context_free);
    HEIF_API(heif_context_read_from_memory_without_copy);
    HEIF_API(heif_context_get_primary_image_ID);
    HEIF_API(heif_context_get_list_of_top_level_image_IDs);
    HEIF_API(heif_context_get_number_of_top_level_images);
    HEIF_API(heif_context_get_image_handle);
    HEIF_API(heif_image_handle_get_list_of_thumbnail_IDs);
    HEIF_API(heif_image_handle_get_number_of_thumbnails);
    HEIF_API(heif_image_handle_get_thumbnail);
    HEIF_API(heif_image_handle_get_list_of_auxiliary_image_IDs);
    HEIF_API(heif_image_handle_get_number_of_auxiliary_images);
    HEIF_API(heif_image_handle_get_auxiliary_image_handle);
    HEIF_API(heif_image_handle_get_auxiliary_type);
    HEIF_API(heif_image_handle_free_auxiliary_types);
    HEIF_API(heif_image_handle_release);
    HEIF_API(heif_image_handle_get_width);
    HEIF_API(heif_image_handle_get_height);
    HEIF_API(heif_image_handle_has_alpha_channel);
    HEIF_API(heif_image_get_primary_width);
    HEIF_API(heif_image_get_primary_height);
    HEIF_API(heif_image_get_plane_readonly);
    HEIF_API(heif_image_get_bits_per_pixel_range);
    HEIF_API(heif_image_get_bits_per_pixel);
    HEIF_API(heif_decode_image);
    HEIF_API(heif_image_release);
#undef HEIF_API
    require_heif(heif_init(nullptr));
    const auto deinit = [&](const int*) { heif_deinit(); };
    const int initialized = 1;
    const std::unique_ptr<const int, decltype(deinit)> session(&initialized, deinit);
    const std::unique_ptr<heif_context, decltype(heif_context_free)> ctx(heif_context_alloc(), heif_context_free);
    if (!ctx) throw Error(ErrorCode::io, "Cannot allocate libheif context.");
    require_heif(heif_context_read_from_memory_without_copy(ctx.get(), image.bytes().data(), image.bytes().size(), nullptr));
    heif_item_id primary = 0;
    require_heif(heif_context_get_primary_image_ID(ctx.get(), &primary));
    const auto count = heif_context_get_number_of_top_level_images(ctx.get());
    if (count <= 0) throw Error(ErrorCode::malformed, "HEIF contains no top-level image.");
    if (static_cast<std::size_t>(count - 1) > options.max_items) throw Error(ErrorCode::limit, "Too many top-level HEIF images.");
    std::vector<heif_item_id> roots(count);
    roots.resize(heif_context_get_list_of_top_level_image_IDs(ctx.get(), roots.data(), count));
    using Handle = std::unique_ptr<heif_image_handle, decltype(heif_image_handle_release)>;
    std::size_t remaining = options.max_total_bytes;
    std::vector<EmbeddedImage> result;
    std::unordered_set<heif_item_id> visited;
    const auto append = [&](heif_item_id id, EmbeddedKind kind, const Handle& handle, std::string role) {
        if (!visited.insert(id).second) return;
        if (result.size() >= options.max_items) throw Error(ErrorCode::limit, "Too many contained HEIF images.");
        EmbeddedImage item{std::to_string(id), kind, std::move(role), {}, {}, {}};
        const auto width = heif_image_handle_get_width(handle.get());
        const auto height = heif_image_handle_get_height(handle.get());
        if (width <= 0 || height <= 0) throw Error(ErrorCode::malformed, "Invalid HEIF item geometry.");
        const bool mono = item.role.find("depth") != std::string::npos || item.role.find("alpha") != std::string::npos ||
                          item.role.ends_with(":auxid:1") || item.role.ends_with(":auxid:2");
        const bool alpha = !mono && heif_image_handle_has_alpha_channel(handle.get()) != 0;
        const auto channels = mono ? 1u : alpha ? 4u : 3u;
        const auto upper_samples = detail::sample_count(width, height, channels, options.limits);
        if (upper_samples > remaining) throw Error(ErrorCode::limit, "HEIF items exceed their output byte limit.");
        heif_image* output = nullptr;
        const auto error = heif_decode_image(handle.get(), &output,
            mono ? heif_colorspace_monochrome : heif_colorspace_RGB,
            mono ? heif_chroma_monochrome : alpha ? heif_chroma_interleaved_RGBA : heif_chroma_interleaved_RGB, nullptr);
        const std::unique_ptr<heif_image, decltype(heif_image_release)> raster(output, heif_image_release);
        if (error.code != heif_error_Ok || !raster) {
            item.diagnostic = error.message ? error.message : "No raster returned for the item.";
            result.push_back(std::move(item));
            return;
        }
        const auto w = heif_image_get_primary_width(raster.get()), h = heif_image_get_primary_height(raster.get());
        if (w <= 0 || h <= 0) throw Error(ErrorCode::malformed, "Invalid decoded HEIF item dimensions.");
        const auto samples = detail::sample_count(w, h, channels, options.limits);
        const auto channel = mono ? heif_channel_Y : heif_channel_interleaved;
        const auto bit_depth = heif_image_get_bits_per_pixel_range(raster.get(), channel);
        const bool wide = mono && heif_image_get_bits_per_pixel(raster.get(), channel) == 16;
        const auto bytes = samples * (wide ? 2 : 1);
        if (bytes > remaining) throw Error(ErrorCode::limit, "HEIF items exceed their output byte limit.");
        int stride = 0;
        const auto* source = heif_image_get_plane_readonly(raster.get(), channel, &stride);
        const auto row_samples = static_cast<std::size_t>(w) * channels;
        if (!source || stride <= 0 || static_cast<std::size_t>(stride) < row_samples * (wide ? 2 : 1)) {
            throw Error(ErrorCode::malformed, "Invalid HEIF image plane.");
        }
        Pixels pixels{static_cast<std::size_t>(w), static_cast<std::size_t>(h), channels, {},
                      mono ? std::vector<std::string>{"Y"} : alpha ? std::vector<std::string>{"R", "G", "B", "A"} :
                                                                    std::vector<std::string>{"R", "G", "B"},
                      0, "libheif", std::string(format_name(image.format()))};
        if (wide) {
            std::vector<std::uint16_t> values(samples);
            for (std::size_t y = 0; y < pixels.height; ++y) {
                std::memcpy(values.data() + y * row_samples, source + y * stride, row_samples * sizeof(std::uint16_t));
            }
            if (bit_depth > 0 && bit_depth < 16) {
                const auto maximum = (1u << bit_depth) - 1;
                for (auto& v : values) v = static_cast<std::uint16_t>(std::min<unsigned>(v, maximum) * 65535u / maximum);
            }
            pixels.samples = std::move(values);
        } else {
            std::vector<std::uint8_t> values(samples);
            for (std::size_t y = 0; y < pixels.height; ++y) {
                std::copy_n(source + y * stride, row_samples, values.begin() + y * row_samples);
            }
            pixels.samples = std::move(values);
        }
        remaining -= bytes;
        item.pixels = std::move(pixels);
        result.push_back(std::move(item));
    };

    for (const auto id : roots) {
        heif_image_handle* root = nullptr;
        require_heif(heif_context_get_image_handle(ctx.get(), id, &root));
        const Handle parent(root, heif_image_handle_release);
        if (id != primary) append(id, EmbeddedKind::secondary, parent, "top-level");
        const auto thumbnails = heif_image_handle_get_number_of_thumbnails(parent.get());
        const auto auxiliary = heif_image_handle_get_number_of_auxiliary_images(parent.get(), 0);
        if (thumbnails < 0 || auxiliary < 0 || static_cast<std::size_t>(thumbnails) > options.max_items ||
            static_cast<std::size_t>(auxiliary) > options.max_items) {
            throw Error(ErrorCode::limit, "Too many related HEIF items.");
        }
        std::vector<heif_item_id> children(thumbnails);
        if (thumbnails) {
            children.resize(heif_image_handle_get_list_of_thumbnail_IDs(parent.get(), children.data(), thumbnails));
            for (const auto child : children) {
                heif_image_handle* handle = nullptr;
                require_heif(heif_image_handle_get_thumbnail(parent.get(), child, &handle));
                append(child, EmbeddedKind::thumbnail, Handle(handle, heif_image_handle_release), "thumbnail-of-" + std::to_string(id));
            }
        }
        if (auxiliary) {
            children.resize(auxiliary);
            children.resize(heif_image_handle_get_list_of_auxiliary_image_IDs(parent.get(), 0, children.data(), auxiliary));
            for (const auto child : children) {
                heif_image_handle* handle = nullptr;
                require_heif(heif_image_handle_get_auxiliary_image_handle(parent.get(), child, &handle));
                const Handle item(handle, heif_image_handle_release);
                const char* type = nullptr;
                auto role = std::string("auxiliary");
                if (heif_image_handle_get_auxiliary_type(item.get(), &type).code == heif_error_Ok && type) {
                    const auto release = [&](const char* ptr) { heif_image_handle_free_auxiliary_types(item.get(), &ptr); };
                    const std::unique_ptr<const char, decltype(release)> guard(type, release);
                    role = type;
                }
                append(child, EmbeddedKind::auxiliary, item, std::move(role));
            }
        }
    }
    return result;
}

} // namespace cyimagelab
#else
namespace cyimagelab {
std::vector<EmbeddedImage> read_heif_images(const Image&, const std::filesystem::path&, EmbeddedOptions) {
    throw Error(ErrorCode::unavailable, "Build with CYIMAGELAB_WITH_LIBHEIF to read embedded HEIF images.");
}
} // namespace cyimagelab
#endif
