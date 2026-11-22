#include <cyimagelab/sensor.hpp>

#include "detail.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace cyimagelab {
namespace {

struct Grid {
    std::size_t width, height, tile_side;

    Map map(std::string name) const {
        return {std::move(name), width, height, std::vector<float>(width * height)};
    }
};

void validate_options(const SensorAnalysisOptions& options) {
    if (options.tile_side < 16 || options.tile_side > 512 || options.min_samples < 16 ||
        options.min_samples > options.tile_side * options.tile_side) {
        throw Error(ErrorCode::invalid_argument, "Invalid optical or Bayer tile options.");
    }
}

Grid grid_for(const Pixels& pixels, const SensorAnalysisOptions& options) {
    validate_options(options);
    detail::validate_pixels(pixels, {});
    if (pixels.channels < 3 || (!pixels.channel_names.empty() &&
        (pixels.channel_names[0] != "R" || pixels.channel_names[1] != "G" || pixels.channel_names[2] != "B"))) {
        throw Error(ErrorCode::unsupported, "This sensor analysis requires an RGB raster.");
    }
    if (pixels.width < 16 || pixels.height < 16) {
        throw Error(ErrorCode::unsupported, "The raster is too small for local sensor analysis.");
    }
    return {(pixels.width + options.tile_side - 1) / options.tile_side,
            (pixels.height + options.tile_side - 1) / options.tile_side, options.tile_side};
}

bool interior_intensity(float v) { return v > 0.02f && v < 0.98f; }

struct Gradient { float x, y; };

Gradient gradient(std::span<const float> values, std::size_t i, std::size_t stride) {
    return {values[i + 1] - values[i - 1], values[i + stride] - values[i - stride]};
}

struct Flow {
    double x = 0, y = 0;
    double strength = 0;
};

Flow channel_flow(std::span<const float> green, std::span<const float> color, std::size_t stride,
                  std::size_t x0, std::size_t y0, std::size_t x1, std::size_t y1, std::size_t min_samples) {
    constexpr int radius = 2;
    constexpr int diameter = 2 * radius + 1;
    struct Sample { std::size_t position; Gradient reference; };
    std::vector<Sample> samples;
    double gxx = 0, gxy = 0, gyy = 0;
    for (auto y = y0; y < y1; y += 2) {
        for (auto x = x0; x < x1; x += 2) {
            const auto i = y * stride + x;
            const auto g = gradient(green, i, stride);
            if (!interior_intensity(green[i]) || g.x * g.x + g.y * g.y < 0.0025f) continue;
            samples.push_back({i, g});
            gxx += g.x * g.x;
            gxy += g.x * g.y;
            gyy += g.y * g.y;
        }
    }
    const auto green_energy = gxx + gyy;
    if (samples.size() < min_samples || gxx * gyy - gxy * gxy < 0.05 * green_energy * green_energy) return {};
    std::array<double, diameter * diameter> scores{};
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            double dot = 0, norm = 0;
            const auto offset = dy * static_cast<std::ptrdiff_t>(stride) + dx;
            for (const auto& sample : samples) {
                const auto other = gradient(color, static_cast<std::size_t>(static_cast<std::ptrdiff_t>(sample.position) + offset), stride);
                dot += sample.reference.x * other.x + sample.reference.y * other.y;
                norm += other.x * other.x + other.y * other.y;
            }
            if (norm > 0) scores[(dy + radius) * diameter + dx + radius] = dot / std::sqrt(green_energy * norm);
        }
    }
    const auto peak = std::ranges::max_element(scores);
    if (*peak < 0.65) return {};
    const auto center = static_cast<int>(peak - scores.begin());
    const int ix = center % diameter, iy = center / diameter;
    const auto refine = [&](int pos, int step) {
        if (pos == 0 || pos == diameter - 1) return 0.0;
        const auto a = scores[center - step], b = scores[center + step];
        const auto denominator = 2.0 * (*peak + *peak - a - b);
        return denominator > 1e-6 ? std::clamp((b - a) / denominator, -0.5, 0.5) : 0.0;
    };
    return {ix - radius + refine(ix, 1), iy - radius + refine(iy, diameter), *peak};
}

struct TileFlow { double x, y; Flow red, blue; };

std::array<double, 3> radial_model(std::span<const TileFlow> tiles, Flow TileFlow::* channel) {
    std::array<double, 3> model{};
    for (int iteration = 0; iteration < 3; ++iteration) {
        double mass = 0, x = 0, y = 0, dx = 0, dy = 0, covariance = 0, variance = 0;
        for (const auto& tile : tiles) {
            const auto& flow = tile.*channel;
            auto weight = flow.strength;
            if (iteration) weight /= std::max(1.0, 4 * std::hypot(flow.x - model[0] * tile.x - model[1],
                                                                 flow.y - model[0] * tile.y - model[2]));
            mass += weight;
            x += weight * tile.x;
            y += weight * tile.y;
            dx += weight * flow.x;
            dy += weight * flow.y;
            covariance += weight * (tile.x * flow.x + tile.y * flow.y);
            variance += weight * (tile.x * tile.x + tile.y * tile.y);
        }
        if (mass == 0) break;
        const auto denominator = variance - (x * x + y * y) / mass;
        const auto scale = denominator > 1e-6 ? (covariance - (x * dx + y * dy) / mass) / denominator : 0.0;
        model = {scale, (dx - scale * x) / mass, (dy - scale * y) / mass};
    }
    return model;
}

class SensorAnalyzer final : public Analyzer {
public:
    explicit SensorAnalyzer(SensorAnalysisOptions options) : options_(options) {}
    std::string_view id() const noexcept override { return "sensor-and-lens-consistency"; }
    Task task() const noexcept override { return Task::forensic; }
    bool needs_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& ctx) const override {
        auto bayer = analyze_bayer_consistency(*ctx.pixels, options_);
        auto chromatic = analyze_chromatic_consistency(*ctx.pixels, options_);
        AnalysisResult out;
        out.fields.push_back({"sensor.tile_side", std::to_string(options_.tile_side), {}});
        out.fields.push_back({"cfa.overall_green_phase", std::to_string(bayer.overall_phase), {}});
        if (std::ranges::none_of(bayer.support.values, [](float value) { return value > 0; }) &&
            std::ranges::none_of(chromatic.support.values, [](float value) { return value > 0; })) {
            out.status = Status::inconclusive;
            out.diagnostic = "Insufficient image detail for Bayer or chromatic consistency.";
        }
        out.maps = {std::move(bayer.green_phase), std::move(bayer.support), std::move(chromatic.red_shift_x),
                    std::move(chromatic.red_shift_y), std::move(chromatic.blue_shift_x),
                    std::move(chromatic.blue_shift_y), std::move(chromatic.model_residual),
                    std::move(chromatic.support)};
        return out;
    }
private:
    SensorAnalysisOptions options_;
};

} // namespace

BayerConsistency analyze_bayer_consistency(const Pixels& pixels, SensorAnalysisOptions options) {
    const auto grid = grid_for(pixels, options);
    const auto green = detail::channel_samples(pixels, 1);
    const auto width = pixels.width;
    BayerConsistency result{grid.map("cfa-green-phase"), grid.map("cfa-sample-support"), 0};
    double signal = 0, weight = 0;
    for (std::size_t ty = 0; ty < grid.height; ++ty) {
        for (std::size_t tx = 0; tx < grid.width; ++tx) {
            const auto x0 = tx * grid.tile_side, y0 = ty * grid.tile_side;
            const auto x1 = std::min(x0 + grid.tile_side, width - 1);
            const auto y1 = std::min(y0 + grid.tile_side, pixels.height - 1);
            std::array<double, 2> errors{};
            std::array<std::size_t, 2> counts{};
            for (auto y = std::max<std::size_t>(1, y0); y < y1; ++y) {
                for (auto x = std::max<std::size_t>(1, x0); x < x1; ++x) {
                    const auto i = y * width + x;
                    const auto v = green[i], l = green[i - 1], r = green[i + 1];
                    const auto t = green[i - width], b = green[i + width];
                    if (!interior_intensity(v) || std::max({v, l, r, t, b}) - std::min({v, l, r, t, b}) < 0.025f) continue;
                    const auto horizontal = std::abs(v - (l + r) * 0.5f);
                    const auto vertical = std::abs(v - (t + b) * 0.5f);
                    const auto four = std::abs(v - (l + r + t + b) * 0.25f);
                    const auto phase = (x + y) % 2;
                    errors[phase] += std::min({horizontal, vertical, four});
                    ++counts[phase];
                }
            }
            if (std::min(counts[0], counts[1]) < options.min_samples / 2) continue;
            const auto a = errors[0] / counts[0], b = errors[1] / counts[1];
            if (a + b < 0.002) continue;
            const auto phase = (a - b) / (a + b);
            const auto index = ty * grid.width + tx;
            const auto count = static_cast<double>(counts[0] + counts[1]);
            result.green_phase.values[index] = static_cast<float>(phase);
            result.support.values[index] = static_cast<float>(count / ((x1 - x0) * (y1 - y0)));
            signal += phase * count;
            weight += count;
        }
    }
    if (weight > 0) result.overall_phase = signal / weight;
    return result;
}

ChromaticConsistency analyze_chromatic_consistency(const Pixels& pixels, SensorAnalysisOptions options) {
    const auto grid = grid_for(pixels, options);
    const auto red = detail::channel_samples(pixels, 0);
    const auto green = detail::channel_samples(pixels, 1);
    const auto blue = detail::channel_samples(pixels, 2);
    ChromaticConsistency result{grid.map("chromatic-red-shift-x"), grid.map("chromatic-red-shift-y"),
                                grid.map("chromatic-blue-shift-x"), grid.map("chromatic-blue-shift-y"),
                                grid.map("chromatic-model-residual"), grid.map("chromatic-support"), {}, {}};
    std::vector<TileFlow> tiles(grid.width * grid.height);
    for (std::size_t ty = 0; ty < grid.height; ++ty) {
        for (std::size_t tx = 0; tx < grid.width; ++tx) {
            const auto x0 = std::max<std::size_t>(3, tx * grid.tile_side);
            const auto y0 = std::max<std::size_t>(3, ty * grid.tile_side);
            const auto x1 = std::min((tx + 1) * grid.tile_side, pixels.width - 3);
            const auto y1 = std::min((ty + 1) * grid.tile_side, pixels.height - 3);
            const auto i = ty * grid.width + tx;
            const auto r = channel_flow(green, red, pixels.width, x0, y0, x1, y1, options.min_samples);
            const auto b = channel_flow(green, blue, pixels.width, x0, y0, x1, y1, options.min_samples);
            tiles[i] = {0.5 * static_cast<double>(x0 + x1), 0.5 * static_cast<double>(y0 + y1), r, b};
            result.red_shift_x.values[i] = static_cast<float>(r.x);
            result.red_shift_y.values[i] = static_cast<float>(r.y);
            result.blue_shift_x.values[i] = static_cast<float>(b.x);
            result.blue_shift_y.values[i] = static_cast<float>(b.y);
            result.support.values[i] = 0.5f * ((r.strength > 0) + (b.strength > 0));
        }
    }
    result.red_radial_model = radial_model(tiles, &TileFlow::red);
    result.blue_radial_model = radial_model(tiles, &TileFlow::blue);
    for (std::size_t i = 0; i < tiles.size(); ++i) {
        const auto& tile = tiles[i];
        const auto residual = [&](Flow flow, std::array<double, 3> model) {
            return flow.strength > 0 ? std::hypot(flow.x - model[0] * tile.x - model[1],
                                                  flow.y - model[0] * tile.y - model[2]) : 0.0;
        };
        result.model_residual.values[i] = static_cast<float>(std::max(residual(tile.red, result.red_radial_model),
                                                                    residual(tile.blue, result.blue_radial_model)));
    }
    return result;
}

std::shared_ptr<const Analyzer> make_sensor_consistency_analyzer(SensorAnalysisOptions options) {
    validate_options(options);
    return std::make_shared<SensorAnalyzer>(options);
}

} // namespace cyimagelab
