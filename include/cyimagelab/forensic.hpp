#pragma once

#include <cyimagelab/cyimagelab.hpp>

#include <array>

namespace cyimagelab {

struct SpectralPeak {
    double x_cycles_per_pixel;
    double y_cycles_per_pixel;
    double power_fraction;
};

struct FrequencyAnalysis {
    Region source;
    Map log_spectrum;
    std::array<double, 3> radial_power{}; // Below 1/8, 1/8 to 1/4, and at/above 1/4 cycles per pixel.
    std::vector<SpectralPeak> peaks;
};

[[nodiscard]] FrequencyAnalysis analyze_frequency(const Pixels&, std::size_t max_side = 512);

struct GridAnalysis {
    std::array<double, 8> horizontal{}; // Abscissa modulo 8 for edges across columns.
    std::array<double, 8> vertical{};   // Ordinate modulo 8 for edges across rows.
};

[[nodiscard]] GridAnalysis measure_block_grid(const Pixels&);

struct ResamplingSignal {
    std::size_t period;
    double correlation;
    bool across_columns;
};

[[nodiscard]] std::vector<ResamplingSignal> measure_resampling_periodicity(const Pixels&);

struct JpegSweep {
    Map best_quality;
    Map error_spread;
    std::vector<double> mean_error; // Provided quality order.
};

[[nodiscard]] JpegSweep sweep_jpeg_recompression(const Pixels&, std::span<const int> qualities);

struct AdvancedForensicOptions {
    std::size_t max_fft_side = 512;
    std::vector<int> jpeg_qualities{70, 80, 90, 95};
    std::size_t max_sweep_pixels = 4 * 1024 * 1024;
};

[[nodiscard]] std::shared_ptr<const Analyzer> make_advanced_forensic_analyzer(AdvancedForensicOptions = {});

struct RegistrationOptions {
    std::size_t max_feature_side = 2048;
    int max_features = 4000;
    std::size_t min_inliers = 12;
    double reprojection_error = 3.0; // Decoded image pixels.
    bool allow_affine = false;
};

struct Alignment {
    std::array<double, 6> reference_to_image; // Row-major affine matrix.
    std::size_t inliers;
    double rms_error;
};

struct AlignedComparison {
    Alignment alignment;
    Map difference;
    Map overlap;
    Map aligned_reference; // Reference luminance in the image grid.
};

struct CloneMatch {
    Region first;
    Region second;
    Alignment first_to_second;
    std::vector<std::array<ImagePoint, 2>> correspondences;
};

[[nodiscard]] AlignedComparison compare_aligned(const Pixels&, const Pixels& reference, RegistrationOptions = {});
[[nodiscard]] std::vector<CloneMatch> find_transformed_clones(const Pixels&, RegistrationOptions = {},
                                                            std::size_t max_groups = 4);
[[nodiscard]] std::shared_ptr<const Analyzer> make_geometric_forensic_analyzer(RegistrationOptions = {});

struct PceOptions {
    std::size_t patch_side = 96;
    std::size_t max_shift = 32;
    std::vector<double> query_to_reference_scales{1.0};
    std::size_t exclusion_radius = 5;
};

struct CameraMatch {
    double pce;
    double correlation;
    double scale;
    std::ptrdiff_t shift_x;
    std::ptrdiff_t shift_y;
    std::size_t positions_tested;
    std::size_t scales_tested;
    Region query_region;
};

[[nodiscard]] CameraMatch match_camera_pce(const Pixels&, const CameraFingerprint&, const PceOptions& = {});
[[nodiscard]] std::shared_ptr<const Analyzer> make_pce_camera_analyzer(
    std::shared_ptr<const CameraFingerprint>, PceOptions = {});

} // namespace cyimagelab
