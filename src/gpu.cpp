#include <cyimagelab/gpu.hpp>

#include "detail.hpp"
#include "gpu_shaders.hpp"
#include "temp.hpp"

#include <algorithm>
#include <cmath>

namespace cyimagelab {
namespace {

constexpr auto shader_limit = 4u * 1024u * 1024u;

bool use_hlsl(ShaderLanguage language) {
    if (language == ShaderLanguage::hlsl) return true;
    if (language == ShaderLanguage::glsl) return false;
    throw Error(ErrorCode::invalid_argument, "Unknown shader source language.");
}

std::string diagnostic(const ProcessResult& result) {
    std::string message = result.diagnostic;
    if (!result.output.empty()) {
        if (!message.empty()) message += '\n';
        message.append(result.output.begin(), result.output.end());
    }
    if (message.size() > 65536) message.resize(65536);
    return message;
}

void validate_tile(std::size_t side) {
    if (side < 8 || side > 256) throw Error(ErrorCode::invalid_argument, "GPU tile size must be 8 to 256 pixels.");
}

std::uint32_t blocks(std::size_t length, std::size_t size) {
    return static_cast<std::uint32_t>(length / size + (length % size != 0));
}

enum class Operation : std::uint32_t { noise, difference, tile_statistics };

GpuDispatch image_dispatch(const Pixels& pixels, Operation operation, std::size_t channels,
                           std::span<const float> first, std::span<const float> second) {
    return {first, second, pixels.width * pixels.height, {blocks(pixels.width, 8), blocks(pixels.height, 8), 1},
            {static_cast<std::uint32_t>(pixels.width), static_cast<std::uint32_t>(pixels.height),
             static_cast<std::uint32_t>(channels), static_cast<std::uint32_t>(operation)}};
}

std::vector<float> forensic_dispatch(const GpuProgram& program, const GpuDispatch& request) {
    auto values = program.dispatch(request);
    if (values.size() != request.output_floats ||
        std::ranges::any_of(values, [](float value) { return !std::isfinite(value); })) {
        throw Error(ErrorCode::malformed, "GPU forensic shader returned invalid numeric output.");
    }
    return values;
}

class GpuAnalyzer final : public Analyzer {
public:
    GpuAnalyzer(std::shared_ptr<const GpuForensics> gpu, GpuForensicOptions options) :
        gpu_(std::move(gpu)), options_(options) {}

    std::string_view id() const noexcept override { return "gpu-pixel-forensics"; }
    Task task() const noexcept override { return Task::manipulation; }
    bool needs_pixels() const noexcept override { return true; }
    bool needs_reference_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& ctx) const override {
        const auto& image = *ctx.pixels;
        AnalysisResult result;
        result.fields.push_back({"gpu.device", std::string(gpu_->device_name()), {}});
        result.fields.push_back({"gpu.shader", use_hlsl(gpu_->language()) ? "HLSL" : "GLSL", {}});
        result.fields.push_back({"gpu.tile_side", std::to_string(options_.tile_side), {}});
        result.fields.push_back({"gpu.ela_quality", std::to_string(options_.jpeg_quality), {}});
        result.maps.push_back(gpu_->noise(image));
        auto tiles = gpu_->tile_statistics(image, options_.tile_side);
        result.maps.push_back(std::move(tiles.mean));
        result.maps.push_back(std::move(tiles.variance));
        result.maps.push_back(std::move(tiles.minimum));
        result.maps.push_back(std::move(tiles.maximum));
        try {
            result.maps.push_back(gpu_->jpeg_error_levels(image, options_.jpeg_quality));
        } catch (const Error& error) {
            result.findings.push_back({"gpu.ela-unavailable", error.what(), {}, {}, {}});
        }
        if (ctx.reference_pixels) {
            try { result.maps.push_back(gpu_->difference(image, *ctx.reference_pixels)); }
            catch (const Error& error) {
                result.findings.push_back({"gpu.reference-comparison-unavailable", error.what(), {}, {}, {}});
            }
        } else if (ctx.reference) {
            result.findings.push_back({"gpu.reference-decode-unavailable",
                "The reference could not be decoded with the requested options.", {}, {}, {}});
        }
        return result;
    }

private:
    std::shared_ptr<const GpuForensics> gpu_;
    GpuForensicOptions options_;
};

} // namespace

std::vector<std::uint32_t> compile_compute_shader(std::string_view source, ShaderLanguage language,
                                                  const ShaderCompiler& compiler) {
    if (compiler.glslang.empty() || !compiler.runner || compiler.timeout <= std::chrono::milliseconds::zero() ||
        source.empty() || source.find('\0') != std::string_view::npos) {
        throw Error(ErrorCode::invalid_argument, "Shader source and a compiler process runner are required.");
    }
    if (source.size() > shader_limit) throw Error(ErrorCode::limit, "Shader source exceeds its byte limit.");
    const auto hlsl = use_hlsl(language);
    detail::TempDirectory scratch;
    const auto input = scratch.path(hlsl ? "source.comp.hlsl" : "source.comp");
    const auto output = scratch.path("kernel.spv");
    detail::write_file(input, {reinterpret_cast<const std::uint8_t*>(source.data()), source.size()});
    ProcessRequest request{std::filesystem::absolute(compiler.glslang),
        {"-V", "--target-env", "vulkan1.0", "-S", "comp", "-e", "main", "-o", output, input}, {},
        compiler.timeout, 128 * 1024};
    if (hlsl) request.arguments.insert(request.arguments.begin(), "-D");
    const auto compiled = compiler.runner(request);
    if (compiled.exit_code != 0) {
        throw Error(ErrorCode::invalid_argument, "Could not compile compute shader. " + diagnostic(compiled));
    }
    const auto artifact = Image::open(output, Limits{.max_file_bytes = shader_limit});
    const auto bytes = artifact.bytes();
    if (bytes.size() < 20 || bytes.size() % 4) throw Error(ErrorCode::malformed, "Invalid compiler SPIR-V output.");
    std::vector<std::uint32_t> words(bytes.size() / 4);
    for (std::size_t i = 0; i < words.size(); ++i) {
        for (std::size_t j = 0; j < 4; ++j) words[i] |= static_cast<std::uint32_t>(bytes[i * 4 + j]) << (j * 8);
    }
    if (words.front() != 0x07230203u) throw Error(ErrorCode::malformed, "Invalid compiler SPIR-V magic.");
    return words;
}

GpuForensics::GpuForensics(std::shared_ptr<const GpuDevice> device, const ShaderCompiler& compiler, ShaderLanguage language)
    : device_(std::move(device)), language_(language) {
    if (!device_) throw Error(ErrorCode::invalid_argument, "A GPU device is required.");
    const auto hlsl = use_hlsl(language_);
    std::string source(hlsl ? detail::hlsl_compute : detail::glsl_compute);
    source += detail::image_compute;
    source += hlsl ? detail::hlsl_entry : detail::glsl_entry;
    program_ = device_->create_program(compile_compute_shader(source, language_, compiler));
    if (!program_) throw Error(ErrorCode::unavailable, "Could not create the GPU forensic program.");
}

std::string_view GpuForensics::device_name() const noexcept { return device_->name(); }
ShaderLanguage GpuForensics::language() const noexcept { return language_; }

Map GpuForensics::noise(const Pixels& pixels) const {
    const auto raster = detail::luminance(pixels);
    const auto request = image_dispatch(pixels, Operation::noise, 1, raster, {});
    return {"gpu-noise-residual", pixels.width, pixels.height, forensic_dispatch(*program_, request)};
}

Map GpuForensics::difference(const Pixels& pixels, const Pixels& reference) const {
    detail::require_matching_rasters(pixels, reference);
    const auto first = detail::normalized_samples(pixels);
    const auto second = detail::normalized_samples(reference);
    const auto request = image_dispatch(pixels, Operation::difference, pixels.channels, first, second);
    return {"gpu-reference-difference", pixels.width, pixels.height, forensic_dispatch(*program_, request)};
}

Map GpuForensics::jpeg_error_levels(const Pixels& pixels, int quality) const {
    const auto input = detail::recompress_jpeg(pixels, quality);
    const auto to_float = [](std::span<const std::uint8_t> source) {
        std::vector<float> values(source.size());
        std::ranges::transform(source, values.begin(), [](auto value) { return static_cast<float>(value) / 255.0f; });
        return values;
    };
    const auto first = to_float(input.input);
    const auto second = to_float({input.recompressed.get(), input.input.size()});
    const auto request = image_dispatch(pixels, Operation::difference, input.channels, first, second);
    return {"gpu-jpeg-error-levels", pixels.width, pixels.height, forensic_dispatch(*program_, request)};
}

GpuTileStatistics GpuForensics::tile_statistics(const Pixels& pixels, std::size_t side) const {
    validate_tile(side);
    const auto raster = detail::luminance(pixels);
    auto request = image_dispatch(pixels, Operation::tile_statistics, 1, raster, {});
    const auto width = blocks(pixels.width, side);
    const auto height = blocks(pixels.height, side);
    const auto cells = static_cast<std::size_t>(width) * height;
    request.output_floats = cells * 4;
    request.workgroups = {width, height, 1};
    request.constants[4] = static_cast<std::uint32_t>(side);
    request.constants[5] = width;
    const auto raw = forensic_dispatch(*program_, request);
    const auto map = [&](std::string name, std::size_t channel) {
        Map result{std::move(name), width, height, std::vector<float>(cells)};
        for (std::size_t i = 0; i < cells; ++i) result.values[i] = raw[i * 4 + channel];
        return result;
    };
    return {side, map("gpu-tile-luminance-mean", 0), map("gpu-tile-luminance-variance", 1),
                  map("gpu-tile-luminance-minimum", 2), map("gpu-tile-luminance-maximum", 3)};
}

std::shared_ptr<const Analyzer> make_gpu_forensic_analyzer(std::shared_ptr<const GpuForensics> gpu,
                                                          GpuForensicOptions options) {
    validate_tile(options.tile_side);
    if (!gpu || options.jpeg_quality < 1 || options.jpeg_quality > 100) {
        throw Error(ErrorCode::invalid_argument, "A GPU analysis engine and JPEG quality from 1 to 100 are required.");
    }
    return std::make_shared<GpuAnalyzer>(std::move(gpu), options);
}

} // namespace cyimagelab
