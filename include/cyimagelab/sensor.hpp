#pragma once

#include <cyimagelab/cyimagelab.hpp>

#include <array>

namespace cyimagelab {

struct SensorAnalysisOptions {
    std::size_t tile_side = 64;
    std::size_t min_samples = 100;
};

struct BayerConsistency {
    Map green_phase; // Signed evidence for an even x+y green-sample phase.
    Map support;     // Fraction of usable samples in the tile.
    double overall_phase;
};

struct ChromaticConsistency {
    Map red_shift_x, red_shift_y;
    Map blue_shift_x, blue_shift_y;
    Map model_residual; // Magnitude in pixels. Consult support before interpreting it.
    Map support;        // Fraction of the two channel estimates supported by two-dimensional gradients.
    std::array<double, 3> red_radial_model;  // scale, x offset, y offset
    std::array<double, 3> blue_radial_model;
};

[[nodiscard]] BayerConsistency analyze_bayer_consistency(const Pixels&, SensorAnalysisOptions = {});
[[nodiscard]] ChromaticConsistency analyze_chromatic_consistency(const Pixels&, SensorAnalysisOptions = {});
[[nodiscard]] std::shared_ptr<const Analyzer> make_sensor_consistency_analyzer(SensorAnalysisOptions = {});

struct RawPreview {
    std::optional<Image> encoded;
    std::optional<Pixels> pixels;
};

struct RawSensorImage {
    Pixels mosaic;
    Region active_area;
    std::string cfa_pattern; // Row-major, repeated cfa_width by cfa_height.
    std::size_t cfa_width = 0;
    std::size_t cfa_height = 0;
    std::uint32_t black_level = 0;
    std::uint32_t white_level = 0;
    std::array<std::uint32_t, 4> channel_black_level{};
    std::string camera_make;
    std::string camera_model;
    int orientation = 0; // LibRaw orientation code. Samples are in storage order.
    RawPreview preview;
};

struct RawReadOptions {
    Limits limits;
    std::size_t frame = 0;
    bool include_preview = false;
};

// The runtime must have the same LibRaw major/minor ABI as the build headers.
[[nodiscard]] RawSensorImage read_raw_sensor(const Image&, const std::filesystem::path& libraw_runtime,
                                             RawReadOptions = {});
[[nodiscard]] std::shared_ptr<const Analyzer> make_raw_sensor_analyzer(std::filesystem::path libraw_runtime);

} // namespace cyimagelab
