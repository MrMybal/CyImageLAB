#include <cyimagelab/onnx.hpp>

#include "detail.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace cyimagelab {
namespace {

template<class T>
float pixel_sample(T value) {
    if constexpr (std::numeric_limits<T>::is_integer) {
        return static_cast<float>(value) / static_cast<float>(std::numeric_limits<T>::max());
    } else {
        return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
    }
}

std::array<std::size_t, 3> color_channels(const Pixels& pixels) {
    if (pixels.channels <= 2) return {0, 0, 0};
    if (pixels.channel_names.empty()) return {0, 1, 2};
    std::array<std::size_t, 3> indices{};
    constexpr std::array names{"R", "G", "B"};
    for (std::size_t channel = 0; channel < names.size(); ++channel) {
        const auto selected = std::ranges::find(pixels.channel_names, names[channel]);
        if (selected == pixels.channel_names.end()) {
            throw Error(ErrorCode::unsupported, "The model requires RGB or grayscale pixels.");
        }
        indices[channel] = static_cast<std::size_t>(selected - pixels.channel_names.begin());
    }
    return indices;
}

std::pair<std::size_t, float> image_coordinate(std::size_t target, std::size_t from, std::size_t to) {
    const auto coordinate = std::clamp((static_cast<double>(target) + 0.5) * from / to - 0.5,
                                       0.0, static_cast<double>(from - 1));
    const auto base = static_cast<std::size_t>(coordinate);
    return {base, static_cast<float>(coordinate - base)};
}

} // namespace

FloatTensor prepare_image_tensor(const Pixels& pixels, const ImageTensorOptions& options) {
    detail::validate_pixels(pixels, {});
    const auto count = detail::sample_count(options.width, options.height, 3, {});
    const auto channels = color_channels(pixels);
    for (std::size_t i = 0; i < 3; ++i) {
        if (!std::isfinite(options.mean[i]) || !std::isfinite(options.standard_deviation[i]) ||
            options.standard_deviation[i] <= 0.0f) {
            throw Error(ErrorCode::invalid_argument, "Invalid model input normalization.");
        }
    }
    const auto width = static_cast<std::int64_t>(options.width);
    const auto height = static_cast<std::int64_t>(options.height);
    const auto planar = options.layout == TensorLayout::nchw;
    FloatTensor tensor{options.input_name, planar ? std::vector<std::int64_t>{1, 3, height, width} :
                                                   std::vector<std::int64_t>{1, height, width, 3},
                       std::vector<float>(count)};
    std::visit([&](const auto& samples) {
        for (std::size_t y = 0; y < options.height; ++y) {
            const auto [top, y_fraction] = image_coordinate(y, pixels.height, options.height);
            const auto bottom = std::min(top + 1, pixels.height - 1);
            for (std::size_t x = 0; x < options.width; ++x) {
                const auto [left, x_fraction] = image_coordinate(x, pixels.width, options.width);
                const auto right = std::min(left + 1, pixels.width - 1);
                const auto dst = y * options.width + x;
                for (std::size_t channel = 0; channel < 3; ++channel) {
                    const auto src = [&](std::size_t row, std::size_t col) {
                        return pixel_sample(samples[(row * pixels.width + col) * pixels.channels + channels[channel]]);
                    };
                    const auto upper = std::lerp(src(top, left), src(top, right), x_fraction);
                    const auto lower = std::lerp(src(bottom, left), src(bottom, right), x_fraction);
                    const auto normalized = (std::lerp(upper, lower, y_fraction) - options.mean[channel]) /
                                            options.standard_deviation[channel];
                    tensor.values[planar ? channel * (count / 3) + dst : dst * 3 + channel] = normalized;
                }
            }
        }
    }, pixels.samples);
    return tensor;
}

std::shared_ptr<const Analyzer> make_onnx_image_analyzer(OnnxImageAnalyzerOptions options) {
    const auto id = options.id;
    const auto task = options.task;
    auto model = options.model;
    if (options.runtime_library.empty()) throw Error(ErrorCode::invalid_argument, "An ONNX Runtime library is required.");
    return make_model_analyzer(id, task, {std::move(model)},
        [options = std::move(options)](const AnalysisContext& context, std::span<const std::filesystem::path> artifacts) {
            const auto input = prepare_image_tensor(*context.pixels, options.input);
            const auto names = options.output_name.empty() ? std::span<const std::string>{} :
                               std::span<const std::string>{&options.output_name, 1};
            auto outputs = run_onnx(options.runtime_library, artifacts.front(), std::span{&input, 1}, names);
            if (outputs.empty()) throw Error(ErrorCode::malformed, "The model returned no outputs.");
            const auto& output = outputs.front();
            AnalysisResult result;
            result.fields.push_back({"model.id", options.model.id, {}});
            result.fields.push_back({"model.version", options.model.version, {}});
            result.fields.push_back({"model.sha256", options.model.sha256, {}});
            result.fields.push_back({"model.output", output.name, {}});
            if (!options.output_is_mask) {
                if (options.output_index >= output.values.size() || !std::isfinite(output.values[options.output_index])) {
                    throw Error(ErrorCode::malformed, "The configured model score is missing or invalid.");
                }
                result.findings.push_back({"model-score", "Raw model output.", {}, {}, output.values[options.output_index]});
                return result;
            }
            if (output.shape.size() < 2 || output.shape.back() <= 0 || output.shape[output.shape.size() - 2] <= 0) {
                throw Error(ErrorCode::malformed, "The configured model output does not contain a spatial mask.");
            }
            const auto width = static_cast<std::size_t>(output.shape.back());
            const auto height = static_cast<std::size_t>(output.shape[output.shape.size() - 2]);
            const auto plane_size = detail::sample_count(width, height, 1, {});
            if (options.output_index >= output.values.size() / plane_size) {
                throw Error(ErrorCode::malformed, "The configured mask plane is missing.");
            }
            const auto start = output.values.begin() + options.output_index * plane_size;
            result.maps.push_back({"model-mask", width, height, {start, start + plane_size}});
            return result;
        });
}

} // namespace cyimagelab
