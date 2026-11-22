#include <cyimagelab/jpeg_forensic.hpp>

#include <json.hpp>

#ifdef CYIMAGELAB_WITH_JPEG
#include "jpeg_bridge.h"
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>

namespace cyimagelab {
namespace {

constexpr std::array<int, 64> ijg_luma{
    16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55,
    14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
    18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92,
    49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99
};

int ijg_step(std::size_t mode, int quality) {
    const auto scale = quality < 50 ? 5000 / quality : 200 - 2 * quality;
    return std::clamp((ijg_luma[mode] * scale + 50) / 100, 1, 255);
}

std::optional<int> ijg_quality(const JpegComponent& component) {
    for (int quality = 100; quality >= 1; --quality) {
        bool equal = true;
        for (std::size_t mode = 0; mode < 64 && equal; ++mode)
            equal = ijg_step(mode, quality) == component.quantization[mode];
        if (equal) return quality;
    }
    return std::nullopt;
}

const JpegComponent& luma(const JpegCoefficients& jpeg) {
    if (!jpeg.luminance_first || jpeg.components.empty()) {
        throw Error(ErrorCode::unsupported, "The coefficient analysis requires a luminance component.");
    }
    const auto& luminance = jpeg.components.front();
    const auto width = jpeg.width / 8 + (jpeg.width % 8 != 0);
    const auto height = jpeg.height / 8 + (jpeg.height % 8 != 0);
    if (!width || !height || width > 32 * 1024 * 1024 / height / 64 ||
        luminance.block_width != width || luminance.block_height != height ||
        luminance.coefficients.size() != width * height * 64 ||
        std::ranges::any_of(luminance.quantization, [](auto value) { return !value; })) {
        throw Error(ErrorCode::malformed, "The luminance plane has inconsistent dimensions or quantization.");
    }
    return luminance;
}

const auto& basis() {
    static const auto table = [] {
        std::array<std::array<float, 8>, 8> values{};
        for (std::size_t k = 0; k < 8; ++k)
            for (std::size_t x = 0; x < 8; ++x)
                values[k][x] = static_cast<float>((k ? 0.5 : std::sqrt(0.125)) *
                    std::cos(std::numbers::pi * static_cast<double>((2 * x + 1) * k) / 16.0));
        return values;
    }();
    return table;
}

std::vector<float> reconstruct(const JpegCoefficients& jpeg, const JpegComponent& component) {
    const auto& matrix = basis();
    std::vector<float> raster(jpeg.width * jpeg.height);
    for (std::size_t by = 0; by < component.block_height; ++by) {
        for (std::size_t bx = 0; bx < component.block_width; ++bx) {
            const auto begin = (by * component.block_width + bx) * 64;
            std::array<float, 64> intermediate{};
            for (std::size_t v = 0; v < 8; ++v)
                for (std::size_t x = 0; x < 8; ++x)
                    for (std::size_t u = 0; u < 8; ++u) {
                        const auto mode = v * 8 + u;
                        intermediate[v * 8 + x] += matrix[u][x] * component.coefficients[begin + mode] *
                                                   component.quantization[mode];
                    }
            for (std::size_t y = 0; y < 8 && by * 8 + y < jpeg.height; ++y) {
                for (std::size_t x = 0; x < 8 && bx * 8 + x < jpeg.width; ++x) {
                    float output = 0;
                    for (std::size_t v = 0; v < 8; ++v) output += matrix[v][y] * intermediate[v * 8 + x];
                    raster[(by * 8 + y) * jpeg.width + bx * 8 + x] = output;
                }
            }
        }
    }
    return raster;
}

constexpr std::array<std::size_t, 6> modes{1, 8, 9, 2, 16, 17};
constexpr std::size_t buckets = 64;

struct Histograms {
    std::array<std::array<std::size_t, buckets>, modes.size()> counts{};
    std::array<std::size_t, modes.size()> total{};
    std::array<double, modes.size()> sum{};
};

Histograms histogram(const JpegComponent& component, std::size_t left, std::size_t top,
                     std::size_t width, std::size_t height) {
    Histograms result;
    for (std::size_t y = top; y < top + height; ++y)
        for (std::size_t x = left; x < left + width; ++x) {
            const auto block = (y * component.block_width + x) * 64;
            for (std::size_t i = 0; i < modes.size(); ++i) {
                const auto value = static_cast<std::size_t>(std::abs(static_cast<int>(component.coefficients[block + modes[i]])));
                if (value == 0 || value >= buckets) continue;
                ++result.counts[i][value];
                ++result.total[i];
                result.sum[i] += static_cast<double>(value);
            }
        }
    return result;
}

double aligned_gain(const Histograms& samples, const JpegComponent& component, int quality) {
    double gain = 0;
    std::size_t count = 0;
    for (std::size_t i = 0; i < modes.size(); ++i) {
        const auto mode = modes[i];
        const auto primary = ijg_step(mode, quality);
        const auto secondary = static_cast<int>(component.quantization[mode]);
        if (primary <= secondary || samples.total[i] < 12) continue;
        const auto ratio = static_cast<double>(primary) / secondary;
        const auto mean = samples.sum[i] / static_cast<double>(samples.total[i]);
        const auto rate = -std::log(std::max(0.12, 1.0 - 1.0 / mean));
        const auto norm = -std::expm1(-rate * ratio) / -std::expm1(-rate);
        for (std::size_t k = 1; k < buckets; ++k) {
            if (!samples.counts[i][k]) continue;
            const auto value = static_cast<double>(k);
            const auto first = std::round(value / ratio);
            auto alternative = 0.0;
            if (first > 0 && std::round(first * ratio) == value) {
                alternative = norm * std::exp(-rate * ((first - 1.0) * ratio - (value - 1.0)));
            }
            gain += static_cast<double>(samples.counts[i][k]) * std::log(0.20 + 0.80 * alternative);
        }
        count += samples.total[i];
    }
    return count >= 48 ? gain / static_cast<double>(count) : 0.0;
}

struct Lattice {
    double sum = 0;
    std::size_t count = 0;
    [[nodiscard]] double average() const { return count ? sum / static_cast<double>(count) : 0.0; }
};

std::array<double, 3> low_modes(std::span<const float> raster, std::size_t width, std::size_t pos) {
    std::array<double, 3> result{};
    const auto& matrix = basis();
    for (std::size_t y = 0; y < 8; ++y)
        for (std::size_t x = 0; x < 8; ++x) {
            const auto value = raster[pos + y * width + x];
            result[0] += value * matrix[0][y] * matrix[1][x];
            result[1] += value * matrix[1][y] * matrix[0][x];
            result[2] += value * matrix[1][y] * matrix[1][x];
        }
    return result;
}

void add_lattice(Lattice& lattice, const std::array<double, 3>& value, int quality) {
    for (std::size_t i = 0; i < value.size(); ++i) {
        const auto normalized = value[i] / ijg_step(modes[i], quality);
        if (std::abs(normalized) < 0.85) continue;
        lattice.sum += std::cos(2.0 * std::numbers::pi * normalized);
        ++lattice.count;
    }
}

struct ShiftFit { std::size_t x = 0, y = 0; int quality = 0; double advantage = 0; };

ShiftFit shifted_grid(const JpegCoefficients& jpeg, const JpegComponent& component, std::span<const float> raster) {
    if (component.block_width < 6 || component.block_height < 6) return {};
    constexpr std::array qualities{50, 55, 60, 65, 70, 75, 80, 85, 90, 95};
    std::array<std::array<Lattice, 64>, qualities.size()> estimates{};
    const auto available_x = (jpeg.width - 7) / 8;
    const auto available_y = (jpeg.height - 7) / 8;
    const auto step = std::max<std::size_t>(1, static_cast<std::size_t>(std::ceil(
        std::sqrt(static_cast<double>(available_x * available_y) / 160.0))));
    for (std::size_t y = 0; y < 8; ++y)
        for (std::size_t x = 0; x < 8; ++x)
            for (std::size_t by = 0; by < available_y; by += step)
                for (std::size_t bx = 0; bx < available_x; bx += step) {
                    const auto pos = (by * 8 + y) * jpeg.width + bx * 8 + x;
                    const auto value = low_modes(raster, jpeg.width, pos);
                    for (std::size_t q = 0; q < qualities.size(); ++q)
                        add_lattice(estimates[q][y * 8 + x], value, qualities[q]);
                }
    ShiftFit result;
    for (std::size_t q = 0; q < qualities.size(); ++q) {
        if (ijg_step(1, qualities[q]) <= component.quantization[1] &&
            ijg_step(8, qualities[q]) <= component.quantization[8]) continue;
        auto samples = estimates[q];
        std::array<double, 64> scores{};
        for (std::size_t i = 0; i < scores.size(); ++i) scores[i] = samples[i].average();
        auto sorted = scores;
        std::ranges::sort(sorted);
        for (std::size_t i = 1; i < scores.size(); ++i) {
            const auto gain = scores[i] - sorted[32];
            if (samples[i].count >= 48 && scores[i] >= 0.2 && gain > std::max(0.08, result.advantage)) {
                result = {i % 8, i / 8, qualities[q], gain};
            }
        }
    }
    return result;
}

void validate_detector(const DctrDetector& detector) {
    if (detector.corpus.empty() || !std::isfinite(detector.quantization_step) || detector.quantization_step < 0.1 ||
        detector.quantization_step > 32 || !std::isfinite(detector.bias) || detector.weights.size() != dctr_feature_count ||
        std::ranges::any_of(detector.weights, [](double value) { return !std::isfinite(value); })) {
        throw Error(ErrorCode::invalid_argument, "Invalid DCTR detector parameters.");
    }
}

void validate_features(const DctrFeatures& features, double step) {
    if (features.quantization_step != step || features.values.size() != dctr_feature_count || !features.windows ||
        std::ranges::any_of(features.values, [](float v) { return !std::isfinite(v) || v < 0 || v > 1; })) {
        throw Error(ErrorCode::invalid_argument, "DCTR features are incompatible with the detector.");
    }
}

class DoubleJpegAnalyzer final : public Analyzer {
public:
    std::string_view id() const noexcept override { return "jpeg-dct-forensic"; }
    Task task() const noexcept override { return Task::forensic; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        auto metrics = analyze_double_jpeg(read_jpeg_coefficients(context.image, context.decode.limits));
        AnalysisResult result;
        if (metrics.aligned_primary_quality) {
            result.fields.push_back({"jpeg.dct.aligned_candidate_q", std::to_string(*metrics.aligned_primary_quality), {}});
            result.findings.push_back({"jpeg.aligned.quantization", "Gain of the aligned requantization model.",
                                       {}, {}, metrics.aligned_mean_gain});
        }
        if (metrics.shifted_primary_quality) {
            result.fields.push_back({"jpeg.dct.shifted_candidate_q", std::to_string(*metrics.shifted_primary_quality), {}});
            result.fields.push_back({"jpeg.dct.shift.x", std::to_string(metrics.shift_x), {}});
            result.fields.push_back({"jpeg.dct.shift.y", std::to_string(metrics.shift_y), {}});
            result.findings.push_back({"jpeg.shifted.lattice", "Relative support for an earlier, shifted quantization grid.",
                                       {}, {}, metrics.shifted_advantage});
        }
        result.fields.push_back({"jpeg.dct.map_cell_pixels", "64", {}});
        if (!metrics.aligned_primary_quality && !metrics.shifted_primary_quality) result.status = Status::inconclusive;
        result.maps.push_back(std::move(metrics.aligned_log_gain));
        result.maps.push_back(std::move(metrics.shifted_grid_strength));
        return result;
    }
};

class StegAnalyzer final : public Analyzer {
public:
    explicit StegAnalyzer(DctrDetector detector) : detector_(std::move(detector)) {}
    std::string_view id() const noexcept override { return "jpeg-dctr"; }
    Task task() const noexcept override { return Task::hidden_data; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        const auto features = extract_dctr(read_jpeg_coefficients(context.image, context.decode.limits),
                                          detector_.quantization_step);
        AnalysisResult result;
        result.fields.push_back({"dctr.training_corpus", detector_.corpus, {}});
        result.fields.push_back({"dctr.quantization_step", std::to_string(features.quantization_step), {}});
        result.findings.push_back({"jpeg.steganalysis.score", "Uncalibrated discriminant score of the enrolled DCTR detector.",
                                   {}, {}, score_dctr(features, detector_)});
        return result;
    }

private:
    DctrDetector detector_;
};

} // namespace

JpegCoefficients read_jpeg_coefficients(const Image& image, Limits limits) {
    if (image.format() != ImageFormat::jpeg) throw Error(ErrorCode::unsupported, "DCT analysis requires an original JPEG file.");
#ifdef CYIMAGELAB_WITH_JPEG
    const auto bytes = image.bytes();
    if (bytes.size() > limits.max_file_bytes || bytes.size() > std::numeric_limits<unsigned long>::max()) {
        throw Error(ErrorCode::limit, "JPEG file exceeds the coefficient reader limits.");
    }
    CyJpegCoefficients raw{};
    std::array<char, 256> message{};
    const auto status = cy_read_jpeg_coefficients(bytes.data(), static_cast<unsigned long>(bytes.size()),
                                                 limits.max_pixels, limits.max_samples, &raw, message.data(), message.size());
    const auto destroy = std::unique_ptr<CyJpegCoefficients, decltype(&cy_free_jpeg_coefficients)>(&raw, cy_free_jpeg_coefficients);
    if (status != CY_JPEG_OK) {
        throw Error(status == CY_JPEG_LIMIT ? ErrorCode::limit : status == CY_JPEG_MEMORY ? ErrorCode::io : ErrorCode::malformed,
                    "Could not read original JPEG DCT coefficients. " + std::string(message.data()));
    }
    JpegCoefficients result{raw.width, raw.height, raw.luminance_first != 0, {}};
    for (std::size_t i = 0; i < raw.count; ++i) {
        const auto& part = raw.components[i];
        JpegComponent entry{part.width, part.height, part.sample_x, part.sample_y, {}, {}};
        std::ranges::copy(part.quantization, entry.quantization.begin());
        entry.coefficients.assign(part.data, part.data + part.width * part.height * 64);
        result.components.push_back(std::move(entry));
    }
    return result;
#else
    (void)limits;
    throw Error(ErrorCode::unavailable, "Build with CYIMAGELAB_WITH_JPEG to read original DCT coefficients.");
#endif
}

DoubleJpegAnalysis analyze_double_jpeg(const JpegCoefficients& jpeg, std::size_t tile_blocks) {
    const auto& component = luma(jpeg);
    if (tile_blocks < 4 || tile_blocks > 64) throw Error(ErrorCode::invalid_argument, "Tile side must be 4 to 64 JPEG blocks.");
    const auto nx = (component.block_width + tile_blocks - 1) / tile_blocks;
    const auto ny = (component.block_height + tile_blocks - 1) / tile_blocks;
    DoubleJpegAnalysis result{{"jpeg-aligned-double-compression", nx, ny, std::vector<float>(nx * ny)},
                              {"jpeg-shifted-grid-support", nx, ny, std::vector<float>(nx * ny)}, {}, {}, 0, 0, 0, 0};
    const auto full = histogram(component, 0, 0, component.block_width, component.block_height);
    for (int quality = 35; quality <= 98; ++quality) {
        const auto gain = aligned_gain(full, component, quality);
        if (gain > std::max(0.025, result.aligned_mean_gain)) {
            result.aligned_mean_gain = gain;
            result.aligned_primary_quality = quality;
        }
    }
    const auto raster = reconstruct(jpeg, component);
    const auto shifted = shifted_grid(jpeg, component, raster);
    if (shifted.quality) {
        result.shifted_primary_quality = shifted.quality;
        result.shift_x = shifted.x;
        result.shift_y = shifted.y;
        result.shifted_advantage = shifted.advantage;
    }
    for (std::size_t y = 0; y < ny; ++y) {
        const auto by = y * tile_blocks;
        const auto height = std::min(tile_blocks, component.block_height - by);
        for (std::size_t x = 0; x < nx; ++x) {
            const auto bx = x * tile_blocks;
            const auto width = std::min(tile_blocks, component.block_width - bx);
            if (result.aligned_primary_quality) {
                result.aligned_log_gain.values[y * nx + x] = static_cast<float>(aligned_gain(
                    histogram(component, bx, by, width, height), component, *result.aligned_primary_quality));
            }
            if (!shifted.quality) continue;
            Lattice evidence;
            for (std::size_t local_y = 0; local_y < height; ++local_y)
                for (std::size_t local_x = 0; local_x < width; ++local_x) {
                    const auto ix = (bx + local_x) * 8 + shifted.x;
                    const auto iy = (by + local_y) * 8 + shifted.y;
                    if (ix + 8 > jpeg.width || iy + 8 > jpeg.height) continue;
                    add_lattice(evidence, low_modes(raster, jpeg.width, iy * jpeg.width + ix), shifted.quality);
                }
            if (evidence.count >= 12)
                result.shifted_grid_strength.values[y * nx + x] = static_cast<float>(evidence.average());
        }
    }
    return result;
}

std::shared_ptr<const Analyzer> make_double_jpeg_analyzer() { return std::make_shared<DoubleJpegAnalyzer>(); }

DctrFeatures extract_dctr(const JpegCoefficients& jpeg, std::optional<double> step) {
    const auto& component = luma(jpeg);
    if (jpeg.width < 16 || jpeg.height < 16) throw Error(ErrorCode::unsupported, "DCTR requires at least 16x16 pixels.");
    if (jpeg.width * jpeg.height > 4 * 1024 * 1024) throw Error(ErrorCode::limit, "DCTR pixel limit exceeded.");
    if (!step) {
        const auto quality = ijg_quality(component);
        if (!quality || *quality < 50 || *quality > 99)
            throw Error(ErrorCode::unsupported, "Supply a DCTR step calibrated for this JPEG quantization table.");
        step = 8.0 * (2.0 - static_cast<double>(*quality) / 50.0);
    }
    if (!std::isfinite(*step) || *step < 0.1 || *step > 32) throw Error(ErrorCode::invalid_argument, "Invalid DCTR step.");

    const auto raster = reconstruct(jpeg, component);
    const auto& matrix = basis();
    const auto valid_x = jpeg.width - 7;
    const auto valid_y = jpeg.height - 7;
    DctrFeatures result{*step, valid_x * valid_y, std::vector<float>(dctr_feature_count)};
    std::vector<float> rows(valid_x * jpeg.height);
    for (std::size_t u = 0; u < 8; ++u) {
        for (std::size_t y = 0; y < jpeg.height; ++y)
            for (std::size_t x = 0; x < valid_x; ++x) {
                float value = 0;
                for (std::size_t k = 0; k < 8; ++k) value += matrix[u][k] * raster[y * jpeg.width + x + k];
                rows[y * valid_x + x] = value;
            }
        for (std::size_t v = 0; v < 8; ++v) {
            std::array<std::array<std::size_t, 5>, 64> raw{};
            for (std::size_t y = 0; y < valid_y; ++y)
                for (std::size_t x = 0; x < valid_x; ++x) {
                    float value = 0;
                    for (std::size_t k = 0; k < 8; ++k) value += matrix[v][k] * rows[(y + k) * valid_x + x];
                    const auto bin = static_cast<std::size_t>(std::min(4.0, std::floor(std::abs(value) / *step + 0.5)));
                    ++raw[(y % 8) * 8 + (x % 8)][bin];
                }
            std::array<unsigned, 25> folded_counts{};
            const auto base = (v * 8 + u) * 125;
            for (std::size_t y = 0; y < 8; ++y)
                for (std::size_t x = 0; x < 8; ++x) {
                    const auto& phase = raw[y * 8 + x];
                    const auto sum = std::accumulate(phase.begin(), phase.end(), std::size_t{0});
                    if (!sum) continue;
                    const auto index = std::min(y, 8 - y) * 5 + std::min(x, 8 - x);
                    ++folded_counts[index];
                    for (std::size_t bin = 0; bin < 5; ++bin)
                        result.values[base + 5 * index + bin] += static_cast<float>(phase[bin]) / static_cast<float>(sum);
                }
            for (std::size_t i = 0; i < 25; ++i)
                for (std::size_t bin = 0; bin < 5; ++bin)
                    result.values[base + i * 5 + bin] /= static_cast<float>(folded_counts[i]);
        }
    }
    return result;
}

DctrDetector fit_dctr_detector(std::span<const DctrFeatures> cover, std::span<const DctrFeatures> stego,
                               std::string corpus, double variance_floor) {
    if (cover.size() < 2 || stego.size() < 2 || !std::isfinite(variance_floor) || variance_floor <= 0) {
        throw Error(ErrorCode::invalid_argument, "Training requires at least two features per class and positive regularization.");
    }
    DctrDetector detector{std::move(corpus), cover.front().quantization_step, 0.0, std::vector<double>(dctr_feature_count)};
    validate_detector(detector);
    const auto moments = [&](std::span<const DctrFeatures> samples) {
        std::vector<double> mean(dctr_feature_count), squared(dctr_feature_count);
        for (const auto& feature : samples) {
            validate_features(feature, detector.quantization_step);
            for (std::size_t i = 0; i < mean.size(); ++i) {
                const auto v = static_cast<double>(feature.values[i]);
                mean[i] += v;
                squared[i] += v * v;
            }
        }
        for (std::size_t i = 0; i < mean.size(); ++i) {
            mean[i] /= static_cast<double>(samples.size());
            squared[i] = std::max(0.0, squared[i] / static_cast<double>(samples.size()) - mean[i] * mean[i]);
        }
        return std::pair(std::move(mean), std::move(squared));
    };
    const auto [cover_mean, cover_var] = moments(cover);
    const auto [stego_mean, stego_var] = moments(stego);
    for (std::size_t i = 0; i < detector.weights.size(); ++i) {
        const auto variance = std::max(variance_floor, (cover_var[i] + stego_var[i]) * 0.5);
        detector.weights[i] = (stego_mean[i] - cover_mean[i]) / variance;
        detector.bias -= detector.weights[i] * (stego_mean[i] + cover_mean[i]) * 0.5;
    }
    validate_detector(detector);
    return detector;
}

double score_dctr(const DctrFeatures& features, const DctrDetector& detector) {
    validate_detector(detector);
    validate_features(features, detector.quantization_step);
    const auto score = std::inner_product(features.values.begin(), features.values.end(), detector.weights.begin(), detector.bias);
    if (!std::isfinite(score)) throw Error(ErrorCode::invalid_argument, "DCTR score overflow.");
    return score;
}

std::string dctr_detector_json(const DctrDetector& detector) {
    validate_detector(detector);
    return nlohmann::json{{"schema_version", 1}, {"method", "dctr-diagonal-lda"}, {"corpus", detector.corpus},
                          {"step", detector.quantization_step}, {"bias", detector.bias}, {"weights", detector.weights}}.dump();
}

DctrDetector load_dctr_detector(const std::filesystem::path& path) {
    Limits limits;
    limits.max_file_bytes = 1024 * 1024;
    const auto file = Image::open(path, limits);
    try {
        const auto json = nlohmann::json::parse(file.bytes());
        if (json.at("schema_version") != 1 || json.at("method") != "dctr-diagonal-lda") {
            throw Error(ErrorCode::malformed, "Unsupported DCTR detector schema.");
        }
        DctrDetector detector{json.at("corpus").get<std::string>(), json.at("step").get<double>(),
                              json.at("bias").get<double>(), json.at("weights").get<std::vector<double>>()};
        validate_detector(detector);
        return detector;
    } catch (const nlohmann::json::exception& error) {
        throw Error(ErrorCode::malformed, std::string("Invalid DCTR detector file. ") + error.what());
    }
}

std::shared_ptr<const Analyzer> make_jpeg_steganalysis_analyzer(DctrDetector detector) {
    validate_detector(detector);
    return std::make_shared<StegAnalyzer>(std::move(detector));
}

} // namespace cyimagelab
