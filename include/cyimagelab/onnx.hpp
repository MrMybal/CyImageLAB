#pragma once

#include <cyimagelab/cyimagelab.hpp>

#include <array>

namespace cyimagelab {

struct FloatTensor {
    std::string name;
    std::vector<std::int64_t> shape;
    std::vector<float> values;
};

enum class TensorLayout { nchw, nhwc };

struct ImageTensorOptions {
    std::size_t width = 224;
    std::size_t height = 224;
    TensorLayout layout = TensorLayout::nchw;
    std::array<float, 3> mean{};
    std::array<float, 3> standard_deviation{1.0f, 1.0f, 1.0f};
    std::string input_name;
};

[[nodiscard]] FloatTensor prepare_image_tensor(const Pixels&, const ImageTensorOptions&);

// Requires CYIMAGELAB_WITH_ONNX. The CPU runtime shared library is installed separately.
[[nodiscard]] std::vector<FloatTensor> run_onnx(
    const std::filesystem::path& runtime_library, const std::filesystem::path& model,
    std::span<const FloatTensor> inputs, std::span<const std::string> output_names = {},
    std::size_t max_output_elements = 16 * 1024 * 1024);

struct OnnxImageAnalyzerOptions {
    std::string id;
    Task task = Task::synthetic;
    ModelArtifact model;
    std::filesystem::path runtime_library;
    ImageTensorOptions input;
    std::string output_name;
    std::size_t output_index = 0;
    bool output_is_mask = false; // Last two dimensions are height and width.
};

[[nodiscard]] std::shared_ptr<const Analyzer> make_onnx_image_analyzer(OnnxImageAnalyzerOptions);

} // namespace cyimagelab
