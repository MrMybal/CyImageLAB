#include "detail.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <type_traits>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include <stb_image.h>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

namespace cyimagelab {
namespace {

using Bytes = std::span<const std::uint8_t>;

class StbDecoder final : public Decoder {
public:
    std::string_view id() const noexcept override { return "stb"; }
    std::vector<std::string> formats() const override {
        return {"bmp", "gif", "hdr", "jpeg", "pic", "png", "pnm", "psd", "tga"};
    }

    std::optional<Pixels> decode(const Image& image, const DecodeOptions& options) const override {
        if (options.frame != 0) return std::nullopt;
        switch (image.format()) {
        case ImageFormat::unknown:
        case ImageFormat::jpeg:
        case ImageFormat::png:
        case ImageFormat::gif:
        case ImageFormat::bmp:
        case ImageFormat::hdr:
        case ImageFormat::psd:
        case ImageFormat::pnm:
        case ImageFormat::tga: break;
        default: return std::nullopt;
        }

        const auto bytes = image.bytes();
        if (bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) return std::nullopt;
        const auto length = static_cast<int>(bytes.size());
        int width = 0, height = 0, channels = 0;
        if (!stbi_info_from_memory(bytes.data(), length, &width, &height, &channels)) {
            if (image.format() == ImageFormat::jpeg || image.format() == ImageFormat::png) {
                throw Error(ErrorCode::malformed, "Cannot read the image header with stb.");
            }
            return std::nullopt;
        }
        detail::sample_count(width, height, channels, options.limits);
        Pixels pixels;
        if (stbi_is_hdr_from_memory(bytes.data(), length)) {
            auto* data = stbi_loadf_from_memory(bytes.data(), length, &width, &height, &channels, 0);
            pixels.samples = copy_samples(data, width, height, channels, options.limits);
        } else if (stbi_is_16_bit_from_memory(bytes.data(), length)) {
            auto* data = stbi_load_16_from_memory(bytes.data(), length, &width, &height, &channels, 0);
            pixels.samples = copy_samples(data, width, height, channels, options.limits);
        } else {
            auto* data = stbi_load_from_memory(bytes.data(), length, &width, &height, &channels, 0);
            pixels.samples = copy_samples(data, width, height, channels, options.limits);
        }
        pixels.width = width;
        pixels.height = height;
        pixels.channels = channels;
        switch (channels) {
        case 1: pixels.channel_names = {"Y"}; break;
        case 2: pixels.channel_names = {"Y", "A"}; break;
        case 3: pixels.channel_names = {"R", "G", "B"}; break;
        case 4: pixels.channel_names = {"R", "G", "B", "A"}; break;
        default: break;
        }
        pixels.decoder = id();
        pixels.format = format_name(image.format());
        return pixels;
    }

private:
    template<class T>
    static std::vector<T> copy_samples(T* data, int width, int height, int channels, const Limits& limits) {
        const std::unique_ptr<T, decltype(&stbi_image_free)> owner(data, &stbi_image_free);
        if (!owner) throw Error(ErrorCode::malformed, "Cannot decode the image with stb.");
        const auto count = detail::sample_count(width, height, channels, limits);
        return {owner.get(), owner.get() + count};
    }
};

template<class T>
float normalized_value(T value) {
    if constexpr (std::is_floating_point_v<T>) {
        return std::isfinite(value) ? value : 0.0f;
    } else {
        return static_cast<float>(value) / static_cast<float>(std::numeric_limits<T>::max());
    }
}

bool has_rgb(const Pixels& pixels) {
    return pixels.channels >= 3 &&
           (pixels.channel_names.empty() ||
            (pixels.channel_names[0] == "R" && pixels.channel_names[1] == "G" && pixels.channel_names[2] == "B"));
}

template<class Buffer>
float intensity(const Buffer& samples, std::size_t offset, bool rgb) {
    if (!rgb) return normalized_value(samples[offset]);
    return 0.2126f * normalized_value(samples[offset]) + 0.7152f * normalized_value(samples[offset + 1]) +
           0.0722f * normalized_value(samples[offset + 2]);
}

template<class Output>
void read_plane(const Pixels& pixels, std::size_t channel, unsigned bit, std::size_t count, Output output) {
    if (channel >= pixels.channels) throw Error(ErrorCode::invalid_argument, "Invalid channel index.");
    std::visit([&](const auto& samples) {
        using T = typename std::decay_t<decltype(samples)>::value_type;
        if constexpr (std::is_integral_v<T>) {
            if (bit >= std::numeric_limits<T>::digits) {
                throw Error(ErrorCode::invalid_argument, "The bit is outside the decoded sample depth.");
            }
            for (std::size_t i = 0; i < count; ++i) output(i, (samples[i * pixels.channels + channel] >> bit) & 1u);
        } else {
            throw Error(ErrorCode::unsupported, "Bit planes require integer samples.");
        }
    }, pixels.samples);
}

std::vector<std::uint8_t> jpeg_samples(const Pixels& pixels, std::size_t channels) {
    std::vector<std::uint8_t> image(pixels.width * pixels.height * channels);
    std::visit([&](const auto& src) {
        for (std::size_t pixel = 0; pixel < pixels.width * pixels.height; ++pixel) {
            for (std::size_t channel = 0; channel < channels; ++channel) {
                const auto sample = normalized_value(src[pixel * pixels.channels + channel]);
                image[pixel * channels + channel] =
                    static_cast<std::uint8_t>(std::lround(std::clamp(sample, 0.0f, 1.0f) * 255.0f));
            }
        }
    }, pixels.samples);
    return image;
}

struct JpegOutput {
    std::vector<std::uint8_t> bytes;
    std::exception_ptr error;
};

void write_jpeg(void* context, void* buffer, int length) noexcept {
    auto& output = *static_cast<JpegOutput*>(context);
    if (output.error || length <= 0) return;
    try {
        const auto* bytes = static_cast<const std::uint8_t*>(buffer);
        output.bytes.insert(output.bytes.end(), bytes, bytes + length);
    } catch (...) {
        output.error = std::current_exception();
    }
}

} // namespace

namespace detail {
std::shared_ptr<const Decoder> make_stb_decoder() { return std::make_shared<StbDecoder>(); }

std::vector<float> normalized_samples(const Pixels& pixels) {
    validate_pixels(pixels, {});
    return std::visit([](const auto& samples) {
        std::vector<float> result(samples.size());
        std::ranges::transform(samples, result.begin(), [](auto sample) { return normalized_value(sample); });
        return result;
    }, pixels.samples);
}

void require_matching_rasters(const Pixels& left, const Pixels& right) {
    validate_pixels(left, {});
    validate_pixels(right, {});
    if (left.width != right.width || left.height != right.height || left.channels != right.channels ||
        (!left.channel_names.empty() && !right.channel_names.empty() && left.channel_names != right.channel_names)) {
        throw Error(ErrorCode::unsupported, "Image dimensions and channel layout must match.");
    }
}

std::vector<float> channel_samples(const Pixels& pixels, std::size_t channel) {
    std::vector<float> result(pixels.width * pixels.height);
    std::visit([&](const auto& samples) {
        for (std::size_t i = 0; i < result.size(); ++i) {
            result[i] = normalized_value(samples[i * pixels.channels + channel]);
        }
    }, pixels.samples);
    return result;
}

std::vector<float> luminance(const Pixels& pixels) {
    validate_pixels(pixels, {});
    const auto rgb = has_rgb(pixels);
    std::vector<float> gray(pixels.width * pixels.height);
    std::visit([&](const auto& samples) {
        for (std::size_t i = 0; i < gray.size(); ++i) {
            gray[i] = intensity(samples, i * pixels.channels, rgb);
        }
    }, pixels.samples);
    return gray;
}

std::vector<std::uint8_t> grayscale8(const Pixels& pixels) {
    validate_pixels(pixels, {});
    const auto rgb = has_rgb(pixels);
    std::vector<std::uint8_t> gray(pixels.width * pixels.height);
    std::visit([&](const auto& samples) {
        for (std::size_t i = 0; i < gray.size(); ++i) {
            const auto value = intensity(samples, i * pixels.channels, rgb);
            gray[i] = static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
        }
    }, pixels.samples);
    return gray;
}

std::vector<std::uint8_t> encode_rgb_ppm(const Pixels& pixels) {
    validate_pixels(pixels, {});
    const auto rgb = has_rgb(pixels);
    if (!rgb && pixels.channels > 2) {
        throw Error(ErrorCode::unsupported, "The local vision worker requires an RGB or grayscale raster.");
    }
    const auto header = "P6\n" + std::to_string(pixels.width) + " " + std::to_string(pixels.height) + "\n255\n";
    std::vector<std::uint8_t> bytes(header.begin(), header.end());
    bytes.resize(header.size() + pixels.width * pixels.height * 3);
    const auto has_alpha = (pixels.channels == 2 || pixels.channels == 4) &&
                           (pixels.channel_names.empty() || pixels.channel_names.back() == "A");
    std::visit([&](const auto& samples) {
        for (std::size_t i = 0; i < pixels.width * pixels.height; ++i) {
            const auto first = i * pixels.channels;
            const auto alpha = has_alpha ? std::clamp(normalized_value(samples[first + pixels.channels - 1]), 0.0f, 1.0f) : 1.0f;
            for (std::size_t channel = 0; channel < 3; ++channel) {
                const auto sample = std::clamp(normalized_value(samples[first + (rgb ? channel : 0)]), 0.0f, 1.0f);
                bytes[header.size() + i * 3 + channel] =
                    static_cast<std::uint8_t>(std::lround(std::lerp(1.0f, sample, alpha) * 255.0f));
            }
        }
    }, pixels.samples);
    return bytes;
}
} // namespace detail

Map bit_plane(const Pixels& pixels, std::size_t channel, unsigned bit) {
    detail::validate_pixels(pixels, {});
    Map map{"bit-plane", pixels.width, pixels.height, std::vector<float>(pixels.width * pixels.height)};
    read_plane(pixels, channel, bit, map.values.size(), [&](std::size_t i, unsigned value) {
        map.values[i] = static_cast<float>(value);
    });
    return map;
}

std::vector<std::uint8_t> extract_bits(const Pixels& pixels, std::size_t channel, unsigned bit,
                                       std::size_t max_bytes) {
    return extract_bits(pixels, BitStreamOptions{.selection = {{channel, bit}}, .max_bytes = max_bytes});
}

std::vector<std::uint8_t> extract_bits(const Pixels& pixels, const BitStreamOptions& options) {
    detail::validate_pixels(pixels, {});
    const auto pixels_count = pixels.width * pixels.height;
    if (options.selection.empty() || options.selection.size() > 64 || options.start_pixel > pixels_count) {
        throw Error(ErrorCode::invalid_argument, "Invalid bit stream selection.");
    }
    const auto output_size = std::min((pixels_count - options.start_pixel) * options.selection.size() / 8,
                                      options.max_bytes);
    return std::visit([&](const auto& samples) -> std::vector<std::uint8_t> {
        using T = typename std::decay_t<decltype(samples)>::value_type;
        if constexpr (std::is_integral_v<T>) {
            for (const auto& item : options.selection) {
                if (item.channel >= pixels.channels || item.bit >= std::numeric_limits<T>::digits) {
                    throw Error(ErrorCode::invalid_argument, "The selection contains an invalid channel or bit.");
                }
            }
            std::vector<std::uint8_t> bytes(output_size);
            for (std::size_t i = 0; i < bytes.size() * 8; ++i) {
                const auto& selected = options.selection[i % options.selection.size()];
                const auto position = options.start_pixel + i / options.selection.size();
                const auto pixel = options.order == PixelOrder::row_major ? position :
                                   position % pixels.height * pixels.width + position / pixels.height;
                const auto bit = (samples[pixel * pixels.channels + selected.channel] >> selected.bit) & 1u;
                const auto shift = options.packing == BitPacking::most_significant_first ? 7 - i % 8 : i % 8;
                bytes[i / 8] |= static_cast<std::uint8_t>(bit << shift);
            }
            return bytes;
        } else {
            throw Error(ErrorCode::unsupported, "Bit extraction requires integer samples.");
        }
    }, pixels.samples);
}

Map noise_residual(const Pixels& pixels) {
    detail::validate_pixels(pixels, {});
    Map map{"noise-residual", pixels.width, pixels.height, std::vector<float>(pixels.width * pixels.height)};
    const auto rgb = has_rgb(pixels);
    std::visit([&](const auto& samples) {
        for (std::size_t y = 0; y < pixels.height; ++y) {
            const auto above = y == 0 ? y : y - 1;
            const auto below = std::min(y + 1, pixels.height - 1);
            for (std::size_t x = 0; x < pixels.width; ++x) {
                const auto left = x == 0 ? x : x - 1;
                const auto right = std::min(x + 1, pixels.width - 1);
                const auto index = y * pixels.width + x;
                const auto center = intensity(samples, index * pixels.channels, rgb);
                const auto mean = (intensity(samples, (above * pixels.width + x) * pixels.channels, rgb) +
                                   intensity(samples, (below * pixels.width + x) * pixels.channels, rgb) +
                                   intensity(samples, (y * pixels.width + left) * pixels.channels, rgb) +
                                   intensity(samples, (y * pixels.width + right) * pixels.channels, rgb)) * 0.25f;
                map.values[index] = std::abs(center - mean);
            }
        }
    }, pixels.samples);
    return map;
}

detail::JpegRecompression detail::recompress_jpeg(const Pixels& pixels, int quality) {
    detail::validate_pixels(pixels, {});
    if (quality < 1 || quality > 100) throw Error(ErrorCode::invalid_argument, "JPEG quality must be 1 to 100.");
    if (pixels.width > 65535 || pixels.height > 65535) throw Error(ErrorCode::limit, "Image exceeds JPEG dimensions.");
    const auto channels = has_rgb(pixels) ? std::size_t{3} : std::size_t{1};
    auto image = jpeg_samples(pixels, channels);
    JpegOutput output;
    const auto encoded = stbi_write_jpg_to_func(&write_jpeg, &output, static_cast<int>(pixels.width),
                                               static_cast<int>(pixels.height), static_cast<int>(channels),
                                               image.data(), quality);
    if (output.error) std::rethrow_exception(output.error);
    if (!encoded) throw Error(ErrorCode::io, "Cannot encode the intermediate JPEG.");
    if (output.bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw Error(ErrorCode::limit, "The intermediate JPEG exceeds the decoder limit.");
    }
    int width = 0, height = 0, source_channels = 0;
    std::unique_ptr<stbi_uc[], decltype(&stbi_image_free)> decoded(
        stbi_load_from_memory(output.bytes.data(), static_cast<int>(output.bytes.size()), &width, &height,
                             &source_channels, static_cast<int>(channels)), &stbi_image_free);
    if (!decoded || width != static_cast<int>(pixels.width) || height != static_cast<int>(pixels.height)) {
        throw Error(ErrorCode::io, "Cannot decode the intermediate JPEG.");
    }
    return {channels, std::move(image), std::move(decoded)};
}

Map jpeg_error_levels(const Pixels& pixels, int quality) {
    const auto [channels, image, recompressed] = detail::recompress_jpeg(pixels, quality);
    Map map{"jpeg-error-levels", pixels.width, pixels.height, std::vector<float>(pixels.width * pixels.height)};
    for (std::size_t i = 0; i < image.size(); ++i) {
        map.values[i / channels] += std::abs(static_cast<int>(image[i]) - recompressed[i]) / (255.0f * channels);
    }
    return map;
}

Map difference(const Pixels& left, const Pixels& right) {
    detail::require_matching_rasters(left, right);
    Map map{"reference-difference", left.width, left.height, std::vector<float>(left.width * left.height)};
    std::visit([&](const auto& a, const auto& b) {
        for (std::size_t i = 0; i < a.size(); ++i) {
            map.values[i / left.channels] += std::abs(normalized_value(a[i]) - normalized_value(b[i])) /
                                              static_cast<float>(left.channels);
        }
    }, left.samples, right.samples);
    return map;
}

} // namespace cyimagelab
