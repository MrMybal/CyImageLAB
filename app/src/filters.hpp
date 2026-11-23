#pragma once

#include <cyimagelab/cyimagelab.hpp>

#include <array>
#include <atomic>
#include <span>
#include <string>
#include <vector>

namespace cyimagelab::app {

// Examination filters. Each step reads and writes straight RGBA in floating point, normally 0 to 1.
// Nothing here draws or translates, so a whole chain can run in the background.
enum class FilterKind {
    levels, tone, invert, equalize, channel, edges, gradient, blur, median, noise, sharpen, pca, false_colour,
    posterize, threshold
};

struct FilterStep {
    FilterKind kind = FilterKind::levels;
    bool enabled = true;
    std::array<float, 3> values{};
    int option = 0;
    bool flag = false;

    friend bool operator==(const FilterStep&, const FilterStep&) = default;
};

struct FilterParameter {
    const char* name = nullptr;
    float minimum = 0, maximum = 1, initial = 0;
    const char* format = "%.2f";
    const char* help = nullptr;
};

struct FilterInfo {
    FilterKind kind;
    const char* name;
    const char* help;
    const char* read; // How to read the result.
    std::array<FilterParameter, 3> parameters;
    std::size_t parameter_count = 0;
    const char* option_name = nullptr;
    std::array<const char*, 13> options{};
    std::size_t option_count = 0;
    const char* flag_name = nullptr;
    bool flag_initial = false;
};

[[nodiscard]] std::span<const FilterInfo> filter_catalog();
[[nodiscard]] const FilterInfo& filter_info(FilterKind);
[[nodiscard]] FilterStep make_filter_step(FilterKind);

struct FilterPreset {
    const char* name;
    const char* help;
    std::vector<FilterStep> steps;
};
[[nodiscard]] std::vector<FilterPreset> filter_presets();

struct RgbaImage {
    std::size_t width = 0, height = 0;
    std::vector<float> rgba; // Row-major, four values per pixel.
};

// Converts decoded samples to RGBA. Integer samples are normalized; a gray image is replicated.
// A longest side above max_side is resampled down (nearest sample) to bound memory.
[[nodiscard]] RgbaImage to_rgba(const Pixels&, std::size_t max_side = 0);
// Box-filtered reduction so that width * height <= max_pixels.
[[nodiscard]] RgbaImage shrink_to(const RgbaImage&, std::size_t max_pixels);
// 8-bit RGBA, rounded and clamped, with channel names R, G, B and A.
[[nodiscard]] Pixels to_pixels(const RgbaImage&);
[[nodiscard]] std::vector<std::uint8_t> to_rgba8(const RgbaImage&);

// Returns false when `cancel` became true before the chain finished; the image is then partial.
bool apply_filters(RgbaImage&, std::span<const FilterStep>, const std::atomic<bool>* cancel = nullptr);

struct Histogram {
    std::array<std::array<std::uint32_t, 256>, 4> bins{}; // R, G, B and luma.
    std::array<float, 4> mean{};
    std::uint32_t clipped_low = 0, clipped_high = 0; // Pixels with luma at 0 or 1.
};
[[nodiscard]] Histogram histogram(const RgbaImage&);

} // namespace cyimagelab::app
