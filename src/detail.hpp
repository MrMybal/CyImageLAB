#pragma once

#include <cyimagelab/cyimagelab.hpp>

namespace cyimagelab::detail {

std::size_t sample_count(std::size_t width, std::size_t height, std::size_t channels, const Limits&);
void validate_pixels(const Pixels&, const Limits&);
std::shared_ptr<const Decoder> make_stb_decoder();
std::vector<std::uint8_t> grayscale8(const Pixels&);
std::vector<std::uint8_t> encode_rgb_ppm(const Pixels&);
std::vector<float> luminance(const Pixels&);
std::vector<float> channel_samples(const Pixels&, std::size_t channel);
std::vector<float> normalized_samples(const Pixels&);
void require_matching_rasters(const Pixels&, const Pixels&);

struct JpegRecompression {
    std::size_t channels;
    std::vector<std::uint8_t> input;
    std::unique_ptr<std::uint8_t[], void (*)(void*)> recompressed;
};
JpegRecompression recompress_jpeg(const Pixels&, int quality);
std::string_view task_name(Task);

std::uint16_t be16(std::span<const std::uint8_t> bytes, std::size_t pos);
std::uint32_t be32(std::span<const std::uint8_t> bytes, std::size_t pos);

} // namespace cyimagelab::detail
