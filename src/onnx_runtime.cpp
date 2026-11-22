#include <cyimagelab/onnx.hpp>

#ifdef CYIMAGELAB_WITH_ONNX
#include <onnxruntime_c_api.h>

#include "shared_library.hpp"

#include <algorithm>
#include <limits>

namespace cyimagelab {
namespace {

void check(const OrtApi& api, OrtStatus* status) {
    if (!status) return;
    const std::unique_ptr<OrtStatus, decltype(api.ReleaseStatus)> owner(status, api.ReleaseStatus);
    throw Error(ErrorCode::malformed, std::string("ONNX Runtime: ") + api.GetErrorMessage(status));
}

std::string name_for(const OrtApi& api, OrtSession* session, OrtAllocator* allocator, std::size_t index, bool input) {
    char* raw = nullptr;
    check(api, input ? api.SessionGetInputName(session, index, allocator, &raw) :
                       api.SessionGetOutputName(session, index, allocator, &raw));
    const auto release = [allocator](void* pointer) { allocator->Free(allocator, pointer); };
    const std::unique_ptr<char, decltype(release)> owner(raw, release);
    return std::string(owner.get());
}

std::size_t tensor_elements(const FloatTensor& tensor) {
    auto count = std::size_t{1};
    for (const auto dimension : tensor.shape) {
        if (dimension <= 0 || static_cast<std::uint64_t>(dimension) > std::numeric_limits<std::size_t>::max() / count) {
            throw Error(ErrorCode::invalid_argument, "Invalid ONNX input tensor dimensions.");
        }
        count *= static_cast<std::size_t>(dimension);
    }
    if (count != tensor.values.size()) throw Error(ErrorCode::invalid_argument, "Invalid ONNX input tensor length.");
    return count;
}

} // namespace

std::vector<FloatTensor> run_onnx(const std::filesystem::path& runtime_library, const std::filesystem::path& model,
                                  std::span<const FloatTensor> inputs, std::span<const std::string> output_names,
                                  std::size_t max_output_elements) {
    if (inputs.empty() || model.empty()) throw Error(ErrorCode::invalid_argument, "An ONNX model and inputs are required.");
    const detail::SharedLibrary library(runtime_library);
    const auto* base = library.symbol<decltype(&OrtGetApiBase)>("OrtGetApiBase")();
    const auto* runtime = base ? base->GetApi(ORT_API_VERSION) : nullptr;
    if (!runtime) throw Error(ErrorCode::unavailable, "ONNX Runtime does not support the compiled API version.");
    const auto& api = *runtime;
    OrtEnv* raw_env = nullptr;
    check(api, api.CreateEnv(ORT_LOGGING_LEVEL_WARNING, "cyimagelab", &raw_env));
    const std::unique_ptr<OrtEnv, decltype(api.ReleaseEnv)> env(raw_env, api.ReleaseEnv);
    OrtSessionOptions* raw_options = nullptr;
    check(api, api.CreateSessionOptions(&raw_options));
    const std::unique_ptr<OrtSessionOptions, decltype(api.ReleaseSessionOptions)> options(raw_options, api.ReleaseSessionOptions);
    check(api, api.SetIntraOpNumThreads(options.get(), 1));
    OrtSession* raw_session = nullptr;
    check(api, api.CreateSession(env.get(), std::filesystem::absolute(model).c_str(), options.get(), &raw_session));
    const std::unique_ptr<OrtSession, decltype(api.ReleaseSession)> session(raw_session, api.ReleaseSession);
    OrtAllocator* allocator = nullptr;
    check(api, api.GetAllocatorWithDefaultOptions(&allocator));
    std::size_t input_count = 0;
    check(api, api.SessionGetInputCount(session.get(), &input_count));
    if (inputs.size() != input_count) throw Error(ErrorCode::invalid_argument, "The input count differs from the ONNX model.");

    using Value = std::unique_ptr<OrtValue, decltype(api.ReleaseValue)>;
    std::vector<Value> input_values;
    std::vector<std::string> input_labels;
    for (const auto& tensor : inputs) {
        const auto count = tensor_elements(tensor);
        OrtValue* raw = nullptr;
        check(api, api.CreateTensorAsOrtValue(allocator, tensor.shape.data(), tensor.shape.size(),
                                             ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &raw));
        input_values.emplace_back(raw, api.ReleaseValue);
        void* data = nullptr;
        check(api, api.GetTensorMutableData(raw, &data));
        std::copy_n(tensor.values.data(), count, static_cast<float*>(data));
        input_labels.push_back(tensor.name.empty() ? name_for(api, session.get(), allocator, input_labels.size(), true) :
                                                   tensor.name);
    }
    std::vector<std::string> output_labels(output_names.begin(), output_names.end());
    if (output_labels.empty()) {
        std::size_t count = 0;
        check(api, api.SessionGetOutputCount(session.get(), &count));
        for (std::size_t i = 0; i < count; ++i) output_labels.push_back(name_for(api, session.get(), allocator, i, false));
    }
    std::vector<const char*> input_keys, output_keys;
    std::vector<const OrtValue*> raw_inputs;
    for (const auto& label : input_labels) input_keys.push_back(label.c_str());
    for (const auto& label : output_labels) output_keys.push_back(label.c_str());
    for (const auto& value : input_values) raw_inputs.push_back(value.get());
    std::vector<OrtValue*> raw_outputs(output_keys.size(), nullptr);
    std::vector<Value> outputs;
    outputs.reserve(output_keys.size());
    auto* status = api.Run(session.get(), nullptr, input_keys.data(), raw_inputs.data(), raw_inputs.size(),
                           output_keys.data(), output_keys.size(), raw_outputs.data());
    for (auto* value : raw_outputs) outputs.emplace_back(value, api.ReleaseValue);
    check(api, status);

    std::vector<FloatTensor> results;
    auto remaining = max_output_elements;
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        OrtTensorTypeAndShapeInfo* raw_shape = nullptr;
        check(api, api.GetTensorTypeAndShape(outputs[i].get(), &raw_shape));
        const std::unique_ptr<OrtTensorTypeAndShapeInfo, decltype(api.ReleaseTensorTypeAndShapeInfo)>
            shape(raw_shape, api.ReleaseTensorTypeAndShapeInfo);
        ONNXTensorElementDataType type{};
        check(api, api.GetTensorElementType(shape.get(), &type));
        if (type != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT) {
            throw Error(ErrorCode::unsupported, "The ONNX adapter requires float outputs.");
        }
        std::size_t dimensions = 0, elements = 0;
        check(api, api.GetDimensionsCount(shape.get(), &dimensions));
        check(api, api.GetTensorShapeElementCount(shape.get(), &elements));
        if (elements > remaining) throw Error(ErrorCode::limit, "The ONNX output exceeds the element limit.");
        remaining -= elements;
        FloatTensor tensor{output_labels[i], std::vector<std::int64_t>(dimensions), {}};
        if (dimensions) check(api, api.GetDimensions(shape.get(), tensor.shape.data(), dimensions));
        if (elements) {
            void* raw = nullptr;
            check(api, api.GetTensorMutableData(outputs[i].get(), &raw));
            const auto* data = static_cast<const float*>(raw);
            tensor.values.assign(data, data + elements);
        }
        results.push_back(std::move(tensor));
    }
    return results;
}

} // namespace cyimagelab
#else
namespace cyimagelab {

std::vector<FloatTensor> run_onnx(const std::filesystem::path&, const std::filesystem::path&,
                                  std::span<const FloatTensor>, std::span<const std::string>, std::size_t) {
    throw Error(ErrorCode::unavailable, "Build CyImageLab with CYIMAGELAB_WITH_ONNX to run ONNX models.");
}

} // namespace cyimagelab
#endif
