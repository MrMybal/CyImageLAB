#include <cyimagelab/forensic.hpp>

#include "detail.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <limits>
#include <numbers>
#include <numeric>

namespace cyimagelab {
namespace {

using Complex = std::complex<double>;

void fft(std::span<Complex> line) {
    for (std::size_t i = 1, j = 0; i < line.size(); ++i) {
        auto bit = line.size() >> 1;
        while (j & bit) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        if (i < j) std::swap(line[i], line[j]);
    }
    for (std::size_t length = 2; length <= line.size(); length *= 2) {
        const auto step = std::polar(1.0, -2.0 * std::numbers::pi / static_cast<double>(length));
        for (std::size_t begin = 0; begin < line.size(); begin += length) {
            Complex factor{1.0};
            for (std::size_t i = 0; i < length / 2; ++i) {
                const auto low = line[begin + i];
                const auto high = line[begin + i + length / 2] * factor;
                line[begin + i] = low + high;
                line[begin + i + length / 2] = low - high;
                factor *= step;
            }
        }
    }
}

double window(std::size_t i, std::size_t extent) {
    return (1.0 - std::cos(2.0 * std::numbers::pi * static_cast<double>(i) /
                           static_cast<double>(extent - 1))) * 0.5;
}

void validate_fft_side(std::size_t side) {
    if (!std::has_single_bit(side) || side < 16 || side > 1024) {
        throw Error(ErrorCode::invalid_argument, "FFT maximum side must be a power of two from 16 to 1024.");
    }
}

void validate_qualities(std::span<const int> qualities) {
    if (qualities.size() < 2 || qualities.size() > 16 ||
        !std::ranges::is_sorted(qualities) ||
        std::adjacent_find(qualities.begin(), qualities.end()) != qualities.end() ||
        qualities.front() < 1 || qualities.back() > 100) {
        throw Error(ErrorCode::invalid_argument, "Provide 2 to 16 distinct JPEG qualities, in increasing order from 1 to 100.");
    }
}

double periodic_correlation(std::span<const double> profile, std::size_t lag) {
    const auto count = profile.size() - lag;
    const auto a = profile.first(count);
    const auto b = profile.last(count);
    const auto ma = std::accumulate(a.begin(), a.end(), 0.0) / static_cast<double>(count);
    const auto mb = std::accumulate(b.begin(), b.end(), 0.0) / static_cast<double>(count);
    double xy = 0, xx = 0, yy = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto x = a[i] - ma;
        const auto y = b[i] - mb;
        xy += x * y;
        xx += x * x;
        yy += y * y;
    }
    return xx > 1e-12 && yy > 1e-12 ? std::clamp(xy / std::sqrt(xx * yy), -1.0, 1.0) : 0.0;
}

class AdvancedForensic final : public Analyzer {
public:
    explicit AdvancedForensic(AdvancedForensicOptions options) : options_(std::move(options)) {}
    std::string_view id() const noexcept override { return "advanced-forensic"; }
    Task task() const noexcept override { return Task::forensic; }
    bool needs_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        const auto& pixels = *context.pixels;
        AnalysisResult result;
        if (pixels.width >= 8 && pixels.height >= 8) {
            auto spectrum = analyze_frequency(pixels, options_.max_fft_side);
            result.findings.push_back({"frequency.source", "Source region of the centered FFT.", spectrum.source, {}, {}});
            result.maps.push_back(std::move(spectrum.log_spectrum));
            for (std::size_t i = 0; i < spectrum.radial_power.size(); ++i) {
                result.fields.push_back({"frequency.band." + std::to_string(i), std::to_string(spectrum.radial_power[i]), {}});
            }
            for (const auto& peak : spectrum.peaks) {
                const auto location = std::to_string(peak.x_cycles_per_pixel) + ", " +
                                      std::to_string(peak.y_cycles_per_pixel) + " cycles per pixel";
                result.findings.push_back({"frequency.peak", location, spectrum.source, {}, peak.power_fraction});
            }
        }
        if (pixels.width >= 16 && pixels.height >= 16) {
            const auto grid = measure_block_grid(pixels);
            for (std::size_t i = 0; i < 8; ++i) {
                result.fields.push_back({"grid.x." + std::to_string(i), std::to_string(grid.horizontal[i]), {}});
                result.fields.push_back({"grid.y." + std::to_string(i), std::to_string(grid.vertical[i]), {}});
            }
            for (const auto& signal : measure_resampling_periodicity(pixels)) {
                result.findings.push_back({signal.across_columns ? "periodicity.x" : "periodicity.y",
                                           "Second-difference energy at lag " + std::to_string(signal.period) + " pixels.",
                                           {}, {}, signal.correlation});
            }
        }
        if (context.image.format() == ImageFormat::jpeg && !options_.jpeg_qualities.empty()) {
            if (pixels.width * pixels.height <= options_.max_sweep_pixels &&
                pixels.width <= 65535 && pixels.height <= 65535) {
                auto sweep = sweep_jpeg_recompression(pixels, options_.jpeg_qualities);
                for (std::size_t i = 0; i < sweep.mean_error.size(); ++i) {
                    result.fields.push_back({"jpeg.mean_error." + std::to_string(options_.jpeg_qualities[i]),
                                             std::to_string(sweep.mean_error[i]), {}});
                }
                result.maps.push_back(std::move(sweep.best_quality));
                result.maps.push_back(std::move(sweep.error_spread));
            } else {
                result.diagnostic = "JPEG sweep skipped at the configured pixel limit.";
            }
        }
        if (result.maps.empty() && result.fields.empty()) {
            result.status = Status::inconclusive;
            result.diagnostic = "The image is too small for the configured forensic measurements.";
        }
        return result;
    }

private:
    AdvancedForensicOptions options_;
};

} // namespace

FrequencyAnalysis analyze_frequency(const Pixels& pixels, std::size_t max_side) {
    validate_fft_side(max_side);
    const auto width = std::bit_floor(std::min(pixels.width, max_side));
    const auto height = std::bit_floor(std::min(pixels.height, max_side));
    if (width < 8 || height < 8) throw Error(ErrorCode::unsupported, "Frequency analysis requires at least 8x8 pixels.");
    const auto image = detail::luminance(pixels);
    const Region source{(pixels.width - width) / 2, (pixels.height - height) / 2, width, height};
    const auto pixel = [&](std::size_t x, std::size_t y) { return image[(source.y + y) * pixels.width + source.x + x]; };
    double mean = 0;
    for (std::size_t y = 0; y < height; ++y)
        for (std::size_t x = 0; x < width; ++x) mean += pixel(x, y);
    mean /= static_cast<double>(width * height);
    std::vector<Complex> plane(width * height);
    for (std::size_t y = 0; y < height; ++y) {
        auto row = std::span(plane).subspan(y * width, width);
        const auto wy = window(y, height);
        for (std::size_t x = 0; x < width; ++x) row[x] = (pixel(x, y) - mean) * window(x, width) * wy;
        fft(row);
    }
    std::vector<Complex> column(height);
    for (std::size_t x = 0; x < width; ++x) {
        for (std::size_t y = 0; y < height; ++y) column[y] = plane[y * width + x];
        fft(column);
        for (std::size_t y = 0; y < height; ++y) plane[y * width + x] = column[y];
    }
    FrequencyAnalysis result{source, {"frequency-log-power", width, height, std::vector<float>(width * height)}, {}, {}};
    double total = 0;
    float maximum = 0;
    for (std::size_t y = 0; y < height; ++y) {
        const auto fy = (static_cast<double>(y) - static_cast<double>(height / 2)) / static_cast<double>(height);
        for (std::size_t x = 0; x < width; ++x) {
            if (x == width / 2 && y == height / 2) continue;
            const auto fx = (static_cast<double>(x) - static_cast<double>(width / 2)) / static_cast<double>(width);
            const auto power = std::norm(plane[((y + height / 2) % height) * width + (x + width / 2) % width]);
            total += power;
            const auto radius = std::hypot(fx, fy);
            result.radial_power[radius < 0.125 ? 0 : radius < 0.25 ? 1 : 2] += power;
            auto& display = result.log_spectrum.values[y * width + x];
            display = static_cast<float>(std::log1p(power));
            maximum = std::max(maximum, display);
            if ((fy > 0 || (fy == 0 && fx > 0) || fy == -0.5 || (fy == 0 && fx == -0.5)) &&
                radius >= 0.0625 && power > 0) {
                result.peaks.push_back({fx, fy, power});
            }
        }
    }
    const auto count = std::min(result.peaks.size(), std::size_t{6});
    std::partial_sort(result.peaks.begin(), result.peaks.begin() + count, result.peaks.end(),
                      [](const auto& a, const auto& b) { return a.power_fraction > b.power_fraction; });
    result.peaks.resize(count);
    if (total > 0) {
        for (auto& power : result.radial_power) power /= total;
        for (auto& peak : result.peaks) peak.power_fraction /= total;
    }
    if (maximum > 0)
        for (auto& value : result.log_spectrum.values) value /= maximum;
    return result;
}

GridAnalysis measure_block_grid(const Pixels& pixels) {
    if (pixels.width < 16 || pixels.height < 16) throw Error(ErrorCode::unsupported, "Block grid requires at least 16x16 pixels.");
    const auto image = detail::luminance(pixels);
    GridAnalysis result;
    std::array<std::size_t, 8> x_count{}, y_count{};
    for (std::size_t y = 0; y < pixels.height; ++y) {
        for (std::size_t x = 0; x < pixels.width; ++x) {
            const auto i = y * pixels.width + x;
            if (x > 0) {
                result.horizontal[x % 8] += std::abs(static_cast<double>(image[i]) - image[i - 1]);
                ++x_count[x % 8];
            }
            if (y > 0) {
                result.vertical[y % 8] += std::abs(static_cast<double>(image[i]) - image[i - pixels.width]);
                ++y_count[y % 8];
            }
        }
    }
    for (std::size_t i = 0; i < 8; ++i) {
        result.horizontal[i] /= static_cast<double>(x_count[i]);
        result.vertical[i] /= static_cast<double>(y_count[i]);
    }
    return result;
}

std::vector<ResamplingSignal> measure_resampling_periodicity(const Pixels& pixels) {
    const auto image = detail::luminance(pixels);
    std::vector<ResamplingSignal> result;
    for (const bool across_columns : {true, false}) {
        const auto length = across_columns ? pixels.width : pixels.height;
        if (length < 20) continue;
        const auto count = across_columns ? pixels.height : pixels.width;
        const auto stride = across_columns ? 1 : pixels.width;
        const auto line = across_columns ? pixels.width : 1;
        std::vector<double> profile(length - 2);
        for (std::size_t p = 1; p < length - 1; ++p) {
            for (std::size_t s = 0; s < count; ++s) {
                const auto i = s * line + p * stride;
                const auto second = static_cast<double>(image[i - stride]) + image[i + stride] - 2.0 * image[i];
                profile[p - 1] += second * second;
            }
            profile[p - 1] /= static_cast<double>(count);
        }
        for (std::size_t lag = 2; lag <= std::min(std::size_t{16}, profile.size() / 3); ++lag) {
            result.push_back({lag, periodic_correlation(profile, lag), across_columns});
        }
    }
    return result;
}

JpegSweep sweep_jpeg_recompression(const Pixels& pixels, std::span<const int> qualities) {
    validate_qualities(qualities);
    detail::validate_pixels(pixels, {});
    const auto count = pixels.width * pixels.height;
    JpegSweep result{{"jpeg-best-quality", pixels.width, pixels.height, std::vector<float>(count)},
                     {"jpeg-error-spread", pixels.width, pixels.height, std::vector<float>(count)}, {}};
    std::vector<float> minimum(count, std::numeric_limits<float>::infinity());
    for (int quality : qualities) {
        const auto map = jpeg_error_levels(pixels, quality);
        double sum = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto value = map.values[i];
            sum += value;
            if (value < minimum[i]) {
                minimum[i] = value;
                result.best_quality.values[i] = static_cast<float>(quality);
            }
            result.error_spread.values[i] = std::max(result.error_spread.values[i], value);
        }
        result.mean_error.push_back(sum / static_cast<double>(count));
    }
    for (std::size_t i = 0; i < count; ++i) result.error_spread.values[i] -= minimum[i];
    return result;
}

std::shared_ptr<const Analyzer> make_advanced_forensic_analyzer(AdvancedForensicOptions options) {
    validate_fft_side(options.max_fft_side);
    if (!options.jpeg_qualities.empty()) validate_qualities(options.jpeg_qualities);
    return std::make_shared<AdvancedForensic>(std::move(options));
}

} // namespace cyimagelab
