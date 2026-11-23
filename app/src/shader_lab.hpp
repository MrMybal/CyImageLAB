#pragma once

#include "filters.hpp"

#include <cyimagelab/gpu.hpp>

#include <memory>

namespace cyimagelab::app {

// A user compute shader. The code defines process(), which returns the RGBA color of one pixel:
//   GLSL: vec4 process(ivec2 p)      HLSL: float4 process(int2 p)
// Helpers: load(p) reads the source pixel (clamped at the borders), luma(c), image_width(), image_height().
// A comment line "// @param name minimum maximum default" declares a float slider named `name`.
struct ShaderParameter {
    std::string name;
    float minimum = 0, maximum = 1, initial = 0;
};

inline constexpr std::size_t max_shader_parameters = 16;
inline constexpr std::size_t max_shader_source = 256 * 1024;

struct ParsedShader {
    std::vector<ShaderParameter> parameters;
    std::string error; // Empty when every @param line is valid.
};
[[nodiscard]] ParsedShader parse_shader_parameters(std::string_view code);

// The complete compute shader around the user code. User line numbers are kept in diagnostics.
[[nodiscard]] std::string shader_program(std::string_view code, ShaderLanguage, std::span<const ShaderParameter>);

struct ShaderTemplate {
    const char* name;
    const char* help;
    const char* glsl;
    const char* hlsl;
};
[[nodiscard]] std::span<const ShaderTemplate> shader_templates();

struct CompiledShader {
    std::shared_ptr<const GpuDevice> device;
    std::shared_ptr<const GpuProgram> program;
    std::vector<ShaderParameter> parameters;
    ShaderLanguage language = ShaderLanguage::glsl;
    std::string code; // The user code as compiled.
};

// Throws Error with the compiler diagnostic when the code does not compile.
[[nodiscard]] CompiledShader compile_user_shader(std::shared_ptr<const GpuDevice>, const ShaderCompiler&,
                                                 std::string_view code, ShaderLanguage);

struct ShaderOutput {
    RgbaImage image;
    bool reduced = false; // The device could not hold the image at full size.
};
// Missing values take the parameter defaults. Non-finite results become 0.
[[nodiscard]] ShaderOutput run_user_shader(const CompiledShader&, const RgbaImage&, std::span<const float> values);

} // namespace cyimagelab::app
