#pragma once

#include <cyimagelab/cyimagelab.hpp>

#include <array>

namespace cyimagelab {

struct JpegComponent {
    std::size_t block_width;
    std::size_t block_height;
    unsigned sample_x;
    unsigned sample_y;
    std::array<std::uint16_t, 64> quantization; // DCT frequency order, not zig-zag.
    std::vector<std::int16_t> coefficients;   // Row-major blocks, each in DCT frequency order.
};

struct JpegCoefficients {
    std::size_t width;
    std::size_t height;
    bool luminance_first;
    std::vector<JpegComponent> components;
};

[[nodiscard]] JpegCoefficients read_jpeg_coefficients(const Image&, Limits = {});

struct DoubleJpegAnalysis {
    Map aligned_log_gain; // Log-likelihood gain per nonzero AC coefficient in each tile.
    Map shifted_grid_strength;
    std::optional<int> aligned_primary_quality;
    std::optional<int> shifted_primary_quality;
    std::size_t shift_x;
    std::size_t shift_y;
    double aligned_mean_gain;
    double shifted_advantage;
};

[[nodiscard]] DoubleJpegAnalysis analyze_double_jpeg(const JpegCoefficients&, std::size_t tile_blocks = 8);
[[nodiscard]] std::shared_ptr<const Analyzer> make_double_jpeg_analyzer();

inline constexpr std::size_t dctr_feature_count = 8000;

struct DctrFeatures {
    double quantization_step;
    std::size_t windows;
    std::vector<float> values;
};

// An absent step uses the IJG luminance table to estimate quality, when possible.
[[nodiscard]] DctrFeatures extract_dctr(const JpegCoefficients&, std::optional<double> step = {});

struct DctrDetector {
    std::string corpus;
    double quantization_step;
    double bias;
    std::vector<double> weights;
};

[[nodiscard]] DctrDetector fit_dctr_detector(std::span<const DctrFeatures> cover,
                                             std::span<const DctrFeatures> stego, std::string corpus,
                                             double variance_floor = 0.0001);
[[nodiscard]] double score_dctr(const DctrFeatures&, const DctrDetector&);
[[nodiscard]] std::string dctr_detector_json(const DctrDetector&);
[[nodiscard]] DctrDetector load_dctr_detector(const std::filesystem::path&);
[[nodiscard]] std::shared_ptr<const Analyzer> make_jpeg_steganalysis_analyzer(DctrDetector);

} // namespace cyimagelab
