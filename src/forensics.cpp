#include "detail.hpp"

#include <cyimagelab/forensic.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <utility>

namespace cyimagelab {
namespace {

bool equal_blocks(std::span<const std::uint8_t> gray, std::size_t stride, Region a, Region b) {
    for (std::size_t y = 0; y < a.height; ++y) {
        const auto first = gray.subspan((a.y + y) * stride + a.x, a.width);
        const auto second = gray.subspan((b.y + y) * stride + b.x, b.width);
        if (!std::ranges::equal(first, second)) return false;
    }
    return true;
}

float residual(std::span<const float> signal, std::size_t index, std::size_t width) {
    const auto surrounding = (signal[index - 1] + signal[index + 1] +
                              signal[index - width] + signal[index + width]) * 0.25f;
    return signal[index] - surrounding;
}

bool useful_intensity(float value) {
    return value >= 0.05f && value <= 0.95f;
}

void remove_row_and_column_means(std::span<float> data, std::size_t width, std::size_t height) {
    for (std::size_t row = 0; row < height; ++row) {
        double sum = 0.0;
        auto values = data.subspan(row * width, width);
        for (auto value : values) sum += value;
        for (auto& value : values) value -= static_cast<float>(sum / width);
    }
    for (std::size_t col = 0; col < width; ++col) {
        double sum = 0.0;
        for (auto index = col; index < data.size(); index += width) sum += data[index];
        for (auto index = col; index < data.size(); index += width) data[index] -= static_cast<float>(sum / height);
    }
}

class CameraAnalyzer final : public Analyzer {
public:
    explicit CameraAnalyzer(std::shared_ptr<const CameraFingerprint> fingerprint)
        : fingerprint_(std::move(fingerprint)) {}

    std::string_view id() const noexcept override { return "camera-correlation"; }
    Task task() const noexcept override { return Task::camera; }
    bool needs_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        AnalysisResult result;
        const auto score = camera_correlation(*context.pixels, *fingerprint_);
        result.fields.push_back({"camera.reference_count", std::to_string(fingerprint_->reference_count), {}});
        result.findings.push_back({"aligned-noise-correlation",
                                   "Experimental normalized correlation with the enrolled camera fingerprint.",
                                   {}, {}, score});
        return result;
    }

private:
    std::shared_ptr<const CameraFingerprint> fingerprint_;
};

struct NoisePatch {
    std::size_t side;
    std::vector<float> residuals;
    std::vector<float> intensity;
    double energy;
};

float bilinear(std::span<const float> samples, std::size_t width, std::size_t height, double x, double y) {
    const auto left = static_cast<std::size_t>(x);
    const auto top = static_cast<std::size_t>(y);
    const auto right = std::min(left + 1, width - 1);
    const auto bottom = std::min(top + 1, height - 1);
    const auto fx = static_cast<float>(x - static_cast<double>(left));
    const auto fy = static_cast<float>(y - static_cast<double>(top));
    return std::lerp(std::lerp(samples[top * width + left], samples[top * width + right], fx),
                     std::lerp(samples[bottom * width + left], samples[bottom * width + right], fx), fy);
}

NoisePatch scale_patch(std::span<const float> gray, std::span<const float> noise, std::size_t image_width,
                       std::size_t image_height, Region region, double scale) {
    const auto side = static_cast<std::size_t>(std::lround(static_cast<double>(region.width) * scale));
    NoisePatch patch{side, std::vector<float>(side * side), std::vector<float>(side * side), 0.0};
    for (std::size_t y = 0; y < side; ++y) {
        const auto sy = static_cast<double>(region.y) +
            std::clamp((static_cast<double>(y) + 0.5) / scale - 0.5, 0.0, static_cast<double>(region.height - 1));
        for (std::size_t x = 0; x < side; ++x) {
            const auto sx = static_cast<double>(region.x) +
                std::clamp((static_cast<double>(x) + 0.5) / scale - 0.5, 0.0, static_cast<double>(region.width - 1));
            const auto i = y * side + x;
            const auto value = bilinear(gray, image_width, image_height, sx, sy);
            if (useful_intensity(value)) {
                patch.intensity[i] = value;
                patch.residuals[i] = bilinear(noise, image_width, image_height, sx, sy);
                patch.energy += static_cast<double>(patch.residuals[i]) * patch.residuals[i];
            }
        }
    }
    return patch;
}

double correlation_at(const NoisePatch& patch, const CameraFingerprint& fingerprint, std::size_t x, std::size_t y) {
    double dot = 0, norm = 0;
    for (std::size_t row = 0; row < patch.side; ++row) {
        const auto reference = (y + row) * fingerprint.width + x;
        const auto sample = row * patch.side;
        for (std::size_t col = 0; col < patch.side; ++col) {
            const auto expected = static_cast<double>(patch.intensity[sample + col]) * fingerprint.values[reference + col];
            dot += expected * patch.residuals[sample + col];
            norm += expected * expected;
        }
    }
    return norm > 0 ? std::clamp(dot / std::sqrt(norm * patch.energy), -1.0, 1.0) : 0;
}

void validate_pce(const PceOptions& options) {
    if (options.patch_side < 24 || options.patch_side > 384 || options.max_shift < 8 || options.max_shift > 96 ||
        options.exclusion_radius < 1 || options.exclusion_radius > 8 ||
        options.query_to_reference_scales.empty() || options.query_to_reference_scales.size() > 9 ||
        std::ranges::any_of(options.query_to_reference_scales, [](double scale) {
            return !std::isfinite(scale) || scale < 0.4 || scale > 2.5;
        })) {
        throw Error(ErrorCode::invalid_argument, "Invalid PRNU alignment search settings.");
    }
}

class PceCameraAnalyzer final : public Analyzer {
public:
    PceCameraAnalyzer(std::shared_ptr<const CameraFingerprint> fingerprint, PceOptions options)
        : fingerprint_(std::move(fingerprint)), options_(std::move(options)) {}

    std::string_view id() const noexcept override { return "camera-pce"; }
    Task task() const noexcept override { return Task::camera; }
    bool needs_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        const auto match = match_camera_pce(*context.pixels, *fingerprint_, options_);
        AnalysisResult result;
        result.fields.push_back({"pce.reference_count", std::to_string(fingerprint_->reference_count), {}});
        result.fields.push_back({"pce.correlation", std::to_string(match.correlation), {}});
        result.fields.push_back({"pce.scale", std::to_string(match.scale), {}});
        result.fields.push_back({"pce.shift_x", std::to_string(match.shift_x), {}});
        result.fields.push_back({"pce.shift_y", std::to_string(match.shift_y), {}});
        result.fields.push_back({"pce.positions_tested", std::to_string(match.positions_tested), {}});
        result.fields.push_back({"pce.scales_tested", std::to_string(match.scales_tested), {}});
        result.findings.push_back({"pce.peak", "Peak-to-correlation energy for the enrolled fingerprint.",
                                   match.query_region, {}, match.pce});
        return result;
    }

private:
    std::shared_ptr<const CameraFingerprint> fingerprint_;
    PceOptions options_;
};

} // namespace

std::vector<RepeatedBlock> repeated_blocks(const Pixels& pixels, std::size_t block_size, std::size_t max_matches) {
    if (block_size < 8 || block_size > 64) throw Error(ErrorCode::invalid_argument, "Block size must be 8 to 64.");
    const auto gray = detail::grayscale8(pixels);
    std::vector<RepeatedBlock> matches;
    if (max_matches == 0 || block_size > pixels.width || block_size > pixels.height) return matches;

    std::unordered_map<std::uint64_t, Region> seen;
    for (std::size_t y = 0; y <= pixels.height - block_size; y += block_size) {
        for (std::size_t x = 0; x <= pixels.width - block_size; x += block_size) {
            std::uint64_t hash = 14695981039346656037ull;
            std::uint8_t low = 255, high = 0;
            for (std::size_t row = 0; row < block_size; ++row) {
                for (std::size_t col = 0; col < block_size; ++col) {
                    const auto value = gray[(y + row) * pixels.width + x + col];
                    hash = (hash ^ value) * 1099511628211ull;
                    low = std::min(low, value);
                    high = std::max(high, value);
                }
            }
            if (high - low < 16) continue;
            const Region block{x, y, block_size, block_size};
            const auto [entry, inserted] = seen.try_emplace(hash, block);
            if (!inserted && equal_blocks(gray, pixels.width, entry->second, block)) {
                matches.push_back({entry->second, block});
                if (matches.size() >= max_matches) return matches;
            }
        }
    }
    return matches;
}

CameraFingerprint estimate_camera_fingerprint(std::span<const Pixels> references) {
    if (references.size() < 2) throw Error(ErrorCode::invalid_argument, "At least two reference images are required.");
    const auto width = references.front().width;
    const auto height = references.front().height;
    const auto count = detail::sample_count(width, height, 1, {});
    if (width < 3 || height < 3) throw Error(ErrorCode::invalid_argument, "Camera references are too small.");

    CameraFingerprint fingerprint{width, height, references.size(), std::vector<float>(count)};
    std::vector<float> weight(count);
    for (const auto& reference : references) {
        if (reference.width != width || reference.height != height) {
            throw Error(ErrorCode::invalid_argument, "Camera references must have matching dimensions and alignment.");
        }
        const auto gray = detail::luminance(reference);
        for (std::size_t y = 1; y < height - 1; ++y) {
            for (std::size_t x = 1; x < width - 1; ++x) {
                const auto i = y * width + x;
                if (!useful_intensity(gray[i])) continue;
                fingerprint.values[i] += gray[i] * residual(gray, i, width);
                weight[i] += gray[i] * gray[i];
            }
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (weight[i] > 0.0f) fingerprint.values[i] /= weight[i];
    }
    remove_row_and_column_means(fingerprint.values, width, height);
    return fingerprint;
}

double camera_correlation(const Pixels& pixels, const CameraFingerprint& fingerprint) {
    if (pixels.width != fingerprint.width || pixels.height != fingerprint.height) {
        throw Error(ErrorCode::unsupported, "The fingerprint requires an aligned image with the enrolled dimensions.");
    }
    const auto gray = detail::luminance(pixels);
    if (fingerprint.values.size() != gray.size() || pixels.width < 3 || pixels.height < 3) {
        throw Error(ErrorCode::invalid_argument, "Invalid camera fingerprint.");
    }
    auto signal = std::vector<float>(gray.size());
    for (std::size_t y = 1; y < pixels.height - 1; ++y) {
        for (std::size_t x = 1; x < pixels.width - 1; ++x) {
            const auto i = y * pixels.width + x;
            if (useful_intensity(gray[i])) signal[i] = residual(gray, i, pixels.width);
        }
    }
    remove_row_and_column_means(signal, pixels.width, pixels.height);
    double dot = 0.0, reference_energy = 0.0, signal_energy = 0.0;
    for (std::size_t i = 0; i < signal.size(); ++i) {
        if (!useful_intensity(gray[i])) continue;
        const auto expected = static_cast<double>(gray[i]) * fingerprint.values[i];
        const auto actual = static_cast<double>(signal[i]);
        dot += expected * actual;
        reference_energy += expected * expected;
        signal_energy += actual * actual;
    }
    if (!std::isfinite(reference_energy) || reference_energy <= 0.0 || signal_energy <= 0.0) {
        throw Error(ErrorCode::unavailable, "Insufficient usable camera noise.");
    }
    return std::clamp(dot / std::sqrt(reference_energy * signal_energy), -1.0, 1.0);
}

std::shared_ptr<const Analyzer> make_camera_analyzer(std::shared_ptr<const CameraFingerprint> fingerprint) {
    if (!fingerprint) throw Error(ErrorCode::invalid_argument, "A camera fingerprint is required.");
    return std::make_shared<CameraAnalyzer>(std::move(fingerprint));
}

CameraMatch match_camera_pce(const Pixels& query, const CameraFingerprint& fingerprint, const PceOptions& options) {
    validate_pce(options);
    const auto count = detail::sample_count(fingerprint.width, fingerprint.height, 1, {});
    if (fingerprint.values.size() != count ||
        std::ranges::any_of(fingerprint.values, [](float value) { return !std::isfinite(value); })) {
        throw Error(ErrorCode::invalid_argument, "Invalid PRNU fingerprint buffer.");
    }
    const auto gray = detail::luminance(query);
    if (query.width < 26 || query.height < 26) throw Error(ErrorCode::unsupported, "Query is too small for PRNU matching.");
    const auto side = std::min({options.patch_side, query.width - 2, query.height - 2,
                                fingerprint.width * 2 / 3, fingerprint.height * 2 / 3});
    if (side < 24) throw Error(ErrorCode::unsupported, "PRNU fingerprint is too small for alignment search.");
    const Region region{(query.width - side) / 2, (query.height - side) / 2, side, side};
    std::vector<float> noise(gray.size());
    for (std::size_t y = 1; y + 1 < query.height; ++y)
        for (std::size_t x = 1; x + 1 < query.width; ++x) {
            const auto i = y * query.width + x;
            if (useful_intensity(gray[i])) noise[i] = residual(gray, i, query.width);
        }
    remove_row_and_column_means(noise, query.width, query.height);

    CameraMatch best{0, 0, 0, 0, 0, 0, 0, region};
    std::size_t total_positions = 0, total_scales = 0, work = 0;
    constexpr std::size_t work_limit = 750000000;
    for (const auto scale : options.query_to_reference_scales) {
        const auto patch = scale_patch(gray, noise, query.width, query.height, region, scale);
        if (patch.energy <= 1e-12 || patch.side >= fingerprint.width || patch.side >= fingerprint.height) continue;
        const auto max_x = fingerprint.width - patch.side;
        const auto max_y = fingerprint.height - patch.side;
        const auto center_x = max_x / 2;
        const auto center_y = max_y / 2;
        const auto left = center_x > options.max_shift ? center_x - options.max_shift : 0;
        const auto top = center_y > options.max_shift ? center_y - options.max_shift : 0;
        const auto width = std::min(max_x, center_x + options.max_shift) - left + 1;
        const auto height = std::min(max_y, center_y + options.max_shift) - top + 1;
        if (width * height > (work_limit - work) / (patch.side * patch.side)) {
            throw Error(ErrorCode::limit, "PRNU alignment exceeds its work limit. Narrow the scale or shift search.");
        }
        work += width * height * patch.side * patch.side;
        std::vector<double> correlations(width * height);
        for (std::size_t y = 0; y < height; ++y)
            for (std::size_t x = 0; x < width; ++x)
                correlations[y * width + x] = correlation_at(patch, fingerprint, left + x, top + y);
        const auto peak = std::ranges::max_element(correlations, {}, [](double v) { return std::abs(v); });
        const auto index = static_cast<std::size_t>(peak - correlations.begin());
        const auto px = index % width;
        const auto py = index / width;
        double noise_energy = 0;
        std::size_t samples = 0;
        for (std::size_t y = 0; y < height; ++y) {
            for (std::size_t x = 0; x < width; ++x) {
                const auto dx = x > px ? x - px : px - x;
                const auto dy = y > py ? y - py : py - y;
                if (dx <= options.exclusion_radius && dy <= options.exclusion_radius) continue;
                const auto value = correlations[y * width + x];
                noise_energy += value * value;
                ++samples;
            }
        }
        if (samples < 20 || noise_energy <= 1e-15) continue;
        ++total_scales;
        total_positions += correlations.size();
        const auto pce = std::copysign(*peak * *peak * static_cast<double>(samples) / noise_energy, *peak);
        if (!best.scales_tested || std::abs(pce) > std::abs(best.pce)) {
            best = {pce, *peak, scale, static_cast<std::ptrdiff_t>(left + px) - static_cast<std::ptrdiff_t>(center_x),
                    static_cast<std::ptrdiff_t>(top + py) - static_cast<std::ptrdiff_t>(center_y), 0, 1, region};
        }
    }
    if (!total_scales) throw Error(ErrorCode::unavailable, "Insufficient usable PRNU signal or correlation background.");
    best.positions_tested = total_positions;
    best.scales_tested = total_scales;
    return best;
}

std::shared_ptr<const Analyzer> make_pce_camera_analyzer(std::shared_ptr<const CameraFingerprint> fingerprint,
                                                         PceOptions options) {
    if (!fingerprint) throw Error(ErrorCode::invalid_argument, "A camera fingerprint is required.");
    validate_pce(options);
    return std::make_shared<PceCameraAnalyzer>(std::move(fingerprint), std::move(options));
}

} // namespace cyimagelab
