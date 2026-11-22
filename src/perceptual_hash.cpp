#include <cyimagelab/visual_index.hpp>

#include "detail.hpp"

#include <pdq/cpp/hashing/pdqhashing.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <type_traits>

namespace cyimagelab {

PerceptualHash perceptual_hash(const Pixels& pixels) {
    detail::validate_pixels(pixels, {});
    if (pixels.width < 5 || pixels.height < 5) throw Error(ErrorCode::unsupported, "PDQ requires at least 5x5 pixels.");
    const auto rgb = pixels.channels >= 3 && (pixels.channel_names.empty() ||
                     (pixels.channel_names[0] == "R" && pixels.channel_names[1] == "G" && pixels.channel_names[2] == "B"));
    std::vector<float> luma(pixels.width * pixels.height);
    std::visit([&](const auto& data) {
        using Sample = typename std::decay_t<decltype(data)>::value_type;
        const auto sample = [](Sample value) {
            if constexpr (std::is_same_v<Sample, float>) {
                return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) * 255.0f : 0.0f;
            } else {
                return static_cast<float>(value) * (255.0f / std::numeric_limits<Sample>::max());
            }
        };
        for (std::size_t i = 0; i < luma.size(); ++i) {
            const auto j = i * pixels.channels;
            luma[i] = rgb ? 0.299f * sample(data[j]) + 0.587f * sample(data[j + 1]) + 0.114f * sample(data[j + 2]) :
                            sample(data[j]);
        }
    }, pixels.samples);
    std::vector<float> scratch(luma.size());
    float small[64][64], intermediary[16][64], coefficients[16][16];
    facebook::pdq::hashing::Hash256 hash;
    PerceptualHash result{};
    facebook::pdq::hashing::pdqHash256FromFloatLuma(luma.data(), scratch.data(),
        static_cast<int>(pixels.height), static_cast<int>(pixels.width), small, intermediary, coefficients, hash,
        result.quality);
    for (std::size_t i = 0; i < 16; ++i) {
        const auto word = hash.w[15 - i];
        result.bytes[2 * i] = static_cast<std::uint8_t>(word >> 8);
        result.bytes[2 * i + 1] = static_cast<std::uint8_t>(word);
    }
    return result;
}

unsigned perceptual_distance(const PerceptualHash& a, const PerceptualHash& b) noexcept {
    unsigned distance = 0;
    for (std::size_t i = 0; i < a.bytes.size(); ++i) {
        distance += static_cast<unsigned>(std::popcount(static_cast<unsigned>(a.bytes[i] ^ b.bytes[i])));
    }
    return distance;
}

} // namespace cyimagelab
