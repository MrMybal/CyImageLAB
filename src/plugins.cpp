#include <cyimagelab/plugin_abi.h>
#include <cyimagelab/plugins.hpp>

#include "shared_library.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <limits>
#include <mutex>
#include <set>
#include <type_traits>

namespace cyimagelab {
namespace {

constexpr std::array tasks{Task::metadata, Task::provenance, Task::manipulation, Task::camera, Task::synthetic,
                           Task::hidden_data, Task::barcode, Task::ocr, Task::vision, Task::forensic};
constexpr std::array statuses{Status::completed, Status::unavailable, Status::unsupported, Status::inconclusive,
                              Status::failed};

std::string copy_text(cyil_string_v1 input, std::size_t limit, bool required = false) {
    if (input.size > limit) throw Error(ErrorCode::limit, "Plugin text exceeds its limit.");
    if ((!input.data && input.size) || (required && !input.size)) {
        throw Error(ErrorCode::malformed, "Invalid plugin text.");
    }
    if (!input.size) return {};
    std::string text(input.data, static_cast<std::size_t>(input.size));
    if (text.find('\0') != std::string::npos) throw Error(ErrorCode::malformed, "Plugin text contains an embedded zero.");
    return text;
}

cyil_string_v1 borrowed(std::string_view text) { return {text.data(), text.size()}; }

struct BorrowedImage {
    std::vector<cyil_string_v1> names;
    cyil_pixels_v1 pixels{};
    cyil_image_v1 image{};

    BorrowedImage(const Image& input, const Pixels* raster) {
        image = {borrowed(input.name()), borrowed(format_name(input.format())), borrowed(input.digest()),
                 input.bytes().data(), input.bytes().size(), nullptr};
        if (raster) {
            for (const auto& name : raster->channel_names) names.push_back(borrowed(name));
            std::visit([&](const auto& samples) {
                using T = typename std::decay_t<decltype(samples)>::value_type;
                constexpr auto type = std::is_same_v<T, std::uint8_t> ? CYIL_SAMPLE_U8 :
                                      std::is_same_v<T, std::uint16_t> ? CYIL_SAMPLE_U16 : CYIL_SAMPLE_F32;
                pixels = {raster->width, raster->height, raster->channels, raster->frame,
                          type, 0, samples.data(), samples.size(), names.empty() ? nullptr : names.data()};
            }, raster->samples);
            image.pixels = &pixels;
        }
    }
    // image.pixels and pixels.channel_names point into this object: a copy or move would leave them dangling.
    BorrowedImage(const BorrowedImage&) = delete;
    BorrowedImage& operator=(const BorrowedImage&) = delete;
};

struct Module {
    explicit Module(const std::filesystem::path& path) : library(path) {}
    detail::SharedLibrary library;
    std::mutex mutex;
};

struct Writer {
    AnalysisResult result;
    std::exception_ptr failure;
    std::size_t bytes_left;
    std::size_t items_left;
    const AnalysisContext& context;

    void charge(std::uint64_t bytes, bool item = true) {
        if (bytes > bytes_left || (item && !items_left)) throw Error(ErrorCode::limit, "Plugin output exceeds its budget.");
        bytes_left -= static_cast<std::size_t>(bytes);
        if (item) --items_left;
    }

    std::string text(cyil_string_v1 value, bool required = false) {
        charge(value.size, false);
        return copy_text(value, 65536, required);
    }

    std::optional<ByteRange> byte_range(const cyil_byte_range_v1* input) const {
        if (!input) return {};
        const auto size = context.image.bytes().size();
        if (input->offset > size || input->length > size - input->offset) {
            throw Error(ErrorCode::malformed, "Plugin byte range lies outside the original file.");
        }
        return ByteRange{static_cast<std::size_t>(input->offset), static_cast<std::size_t>(input->length)};
    }

    std::optional<Region> region(const cyil_region_v1* input) const {
        if (!input) return {};
        const auto w = context.pixels ? context.pixels->width : std::numeric_limits<std::size_t>::max();
        const auto h = context.pixels ? context.pixels->height : std::numeric_limits<std::size_t>::max();
        if (!input->width || !input->height || input->x > w || input->y > h ||
            input->width > w - input->x || input->height > h - input->y) {
            throw Error(ErrorCode::malformed, "Invalid plugin image region.");
        }
        return Region{static_cast<std::size_t>(input->x), static_cast<std::size_t>(input->y),
                      static_cast<std::size_t>(input->width), static_cast<std::size_t>(input->height)};
    }

    template<class Function>
    static int32_t guard(void* ptr, Function&& fn) noexcept {
        auto& self = *static_cast<Writer*>(ptr);
        if (self.failure) return -1;
        try {
            fn(self);
            return 0;
        } catch (...) {
            self.failure = std::current_exception();
            return -1;
        }
    }

    static int32_t CYIL_PLUGIN_CALL field(void* ptr, cyil_string_v1 name, cyil_string_v1 value,
                                         const cyil_byte_range_v1* range) noexcept {
        return guard(ptr, [&](Writer& out) {
            out.charge(sizeof(Field));
            out.result.fields.push_back({out.text(name, true), out.text(value), out.byte_range(range)});
        });
    }

    static int32_t CYIL_PLUGIN_CALL finding(void* ptr, cyil_string_v1 id, cyil_string_v1 description,
                                          const cyil_region_v1* coords, const cyil_byte_range_v1* bytes,
                                          const double* score) noexcept {
        return guard(ptr, [&](Writer& out) {
            out.charge(sizeof(Finding));
            if (score && !std::isfinite(*score)) throw Error(ErrorCode::malformed, "Plugin score is not finite.");
            out.result.findings.push_back({out.text(id, true), out.text(description), out.region(coords),
                out.byte_range(bytes), score ? std::optional<double>(*score) : std::nullopt});
        });
    }

    static int32_t CYIL_PLUGIN_CALL map(void* ptr, cyil_string_v1 name, uint64_t width, uint64_t height,
                                      const float* data, uint64_t count) noexcept {
        return guard(ptr, [&](Writer& out) {
            out.charge(sizeof(Map));
            if (!width || !height || !data || height > count || width > count / height || width * height != count) {
                throw Error(ErrorCode::malformed, "Invalid plugin map dimensions.");
            }
            if (count > out.bytes_left / sizeof(float)) throw Error(ErrorCode::limit, "Plugin map exceeds its byte limit.");
            out.charge(count * sizeof(float), false);
            const std::span samples(data, static_cast<std::size_t>(count));
            if (std::ranges::any_of(samples, [](float value) { return !std::isfinite(value); })) {
                throw Error(ErrorCode::malformed, "Plugin map contains non-finite values.");
            }
            out.result.maps.push_back({out.text(name, true), static_cast<std::size_t>(width), static_cast<std::size_t>(height),
                                       {samples.begin(), samples.end()}});
        });
    }

    static int32_t CYIL_PLUGIN_CALL diagnostic(void* ptr, cyil_string_v1 message) noexcept {
        return guard(ptr, [&](Writer& out) {
            out.charge(0);
            out.result.diagnostic = out.text(message);
        });
    }
};

class PluginAnalyzer final : public Analyzer {
public:
    PluginAnalyzer(std::shared_ptr<Module> module, std::string id, cyil_analyzer_v1 descriptor, PluginOptions options) :
        module_(std::move(module)), id_(std::move(id)), descriptor_(descriptor), options_(options) {}

    std::string_view id() const noexcept override { return id_; }
    Task task() const noexcept override { return tasks[descriptor_.task]; }
    bool needs_pixels() const noexcept override { return (descriptor_.flags & CYIL_NEEDS_PIXELS) != 0; }
    bool needs_reference_pixels() const noexcept override { return (descriptor_.flags & CYIL_NEEDS_REFERENCE_PIXELS) != 0; }

    AnalysisResult analyze(const AnalysisContext& ctx) const override {
        const BorrowedImage image(ctx.image, needs_pixels() ? ctx.pixels : nullptr);
        std::optional<BorrowedImage> reference;
        if (ctx.reference) reference.emplace(*ctx.reference, needs_reference_pixels() ? ctx.reference_pixels : nullptr);
        const cyil_analysis_v1 input{sizeof(cyil_analysis_v1), 0, &image.image, reference ? &reference->image : nullptr};
        Writer state{{}, {}, options_.max_output_bytes, options_.max_output_items, ctx};
        const cyil_writer_v1 writer{sizeof(cyil_writer_v1), 0, &state, Writer::field, Writer::finding,
                                    Writer::map, Writer::diagnostic};
        auto status = static_cast<std::uint32_t>(CYIL_STATUS_FAILED);
        {
            const std::lock_guard lock(module_->mutex);
            status = descriptor_.analyze(descriptor_.user, &input, &writer);
        }
        if (state.failure) std::rethrow_exception(state.failure);
        if (status >= statuses.size()) throw Error(ErrorCode::malformed, "Plugin returned an invalid status.");
        state.result.status = statuses[status];
        return std::move(state.result);
    }

private:
    std::shared_ptr<Module> module_;
    std::string id_;
    cyil_analyzer_v1 descriptor_;
    PluginOptions options_;
};

} // namespace

std::vector<std::filesystem::path> discover_plugins(const std::filesystem::path& directory) {
    if (directory.empty()) throw Error(ErrorCode::invalid_argument, "A plugin directory is required.");
    const auto root = std::filesystem::absolute(directory);
    std::vector<std::filesystem::path> candidates;
    std::error_code error;
    std::filesystem::directory_iterator cursor(root, error), end;
    for (; !error && cursor != end; cursor.increment(error)) {
        if (!cursor->is_regular_file(error) || error) continue;
        auto extension = cursor->path().extension().string();
        std::ranges::transform(extension, extension.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        });
#ifdef _WIN32
        const auto supported = extension == ".dll";
#elif defined(__APPLE__)
        const auto supported = extension == ".dylib" || extension == ".so";
#else
        const auto supported = extension == ".so";
#endif
        if (supported) candidates.push_back(cursor->path());
    }
    if (error) throw Error(ErrorCode::io, "Cannot enumerate the plugin directory. " + error.message());
    std::ranges::sort(candidates);
    return candidates;
}

LoadedPlugin load_plugin(const std::filesystem::path& path, PluginOptions options) {
    if (!options.max_output_items || options.max_output_items > 65536 || !options.max_output_bytes ||
        options.max_output_bytes > 512 * 1024 * 1024) {
        throw Error(ErrorCode::invalid_argument, "Invalid plugin output budget.");
    }
    const auto module = std::make_shared<Module>(path);
    const auto entry = module->library.symbol<cyil_get_plugin_fn_v1>(CYIL_PLUGIN_ENTRY_V1);
    const auto* descriptor = entry();
    if (!descriptor || descriptor->struct_size != sizeof(cyil_plugin_v1) || descriptor->abi_version != CYIL_PLUGIN_ABI_V1) {
        throw Error(ErrorCode::unsupported, "Plugin ABI version or descriptor size does not match.");
    }
    if (!descriptor->analyzers || !descriptor->analyzer_count || descriptor->analyzer_count > 256) {
        throw Error(ErrorCode::malformed, "Invalid plugin analyzer list.");
    }
    LoadedPlugin result{copy_text(descriptor->id, 128, true), {}};
    std::set<std::string> ids;
    for (std::size_t i = 0; i < descriptor->analyzer_count; ++i) {
        const auto& tool = descriptor->analyzers[i];
        if (tool.struct_size != sizeof(cyil_analyzer_v1) || !tool.analyze || tool.task >= tasks.size() ||
            (tool.flags & ~(CYIL_NEEDS_PIXELS | CYIL_NEEDS_REFERENCE_PIXELS)) || tool.reserved != 0) {
            throw Error(ErrorCode::malformed, "Invalid plugin analyzer descriptor.");
        }
        auto id = copy_text(tool.id, 128, true);
        if (!ids.insert(id).second) throw Error(ErrorCode::malformed, "Duplicate plugin analyzer ID.");
        result.analyzers.push_back(std::make_shared<PluginAnalyzer>(module, std::move(id), tool, options));
    }
    return result;
}

void register_plugin(Engine& engine, const LoadedPlugin& plugin) {
    if (plugin.id.empty() || plugin.analyzers.empty()) throw Error(ErrorCode::invalid_argument, "An initialized plugin is required.");
    engine.add_analyzers(plugin.analyzers);
}

} // namespace cyimagelab
