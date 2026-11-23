#include "shader_lab.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>

namespace cyimagelab::app {
namespace {

constexpr std::string_view glsl_prelude = R"(#version 450
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
layout(set = 0, binding = 0, std430) readonly buffer CySource { float cy_source[]; };
layout(set = 0, binding = 1, std430) readonly buffer CySettings { float cy_settings[]; };
layout(set = 0, binding = 2, std430) writeonly buffer CyTarget { float cy_target[]; };
layout(push_constant) uniform CyFrame { uvec4 image; uvec4 extra; } cy_frame;
uint image_width() { return cy_frame.image.x; }
uint image_height() { return cy_frame.image.y; }
vec4 load(ivec2 p) {
    ivec2 q = clamp(p, ivec2(0), ivec2(int(cy_frame.image.x) - 1, int(cy_frame.image.y) - 1));
    uint i = (uint(q.y) * cy_frame.image.x + uint(q.x)) * 4u;
    return vec4(cy_source[i], cy_source[i + 1u], cy_source[i + 2u], cy_source[i + 3u]);
}
float luma(vec4 c) { return dot(c.rgb, vec3(0.299, 0.587, 0.114)); }
)";

constexpr std::string_view glsl_main = R"(
void main() {
    uvec2 cy_p = gl_GlobalInvocationID.xy;
    if (cy_p.x >= cy_frame.image.x || cy_p.y >= cy_frame.image.y) return;
    vec4 cy_c = process(ivec2(cy_p));
    uint cy_i = (cy_p.y * cy_frame.image.x + cy_p.x) * 4u;
    cy_target[cy_i] = cy_c.r;
    cy_target[cy_i + 1u] = cy_c.g;
    cy_target[cy_i + 2u] = cy_c.b;
    cy_target[cy_i + 3u] = cy_c.a;
}
)";

constexpr std::string_view hlsl_prelude = R"(struct CyFrame { uint4 image; uint4 extra; };
[[vk::push_constant]] ConstantBuffer<CyFrame> cy_frame;
[[vk::binding(0, 0)]] StructuredBuffer<float> cy_source;
[[vk::binding(1, 0)]] StructuredBuffer<float> cy_settings;
[[vk::binding(2, 0)]] RWStructuredBuffer<float> cy_target;
uint image_width() { return cy_frame.image.x; }
uint image_height() { return cy_frame.image.y; }
float4 load(int2 p) {
    int2 q = clamp(p, int2(0, 0), int2(int(cy_frame.image.x) - 1, int(cy_frame.image.y) - 1));
    uint i = (uint(q.y) * cy_frame.image.x + uint(q.x)) * 4u;
    return float4(cy_source[i], cy_source[i + 1u], cy_source[i + 2u], cy_source[i + 3u]);
}
float luma(float4 c) { return dot(c.rgb, float3(0.299, 0.587, 0.114)); }
)";

constexpr std::string_view hlsl_main = R"(
[numthreads(8, 8, 1)]
void main(uint3 cy_id : SV_DispatchThreadID) {
    if (cy_id.x >= cy_frame.image.x || cy_id.y >= cy_frame.image.y) return;
    float4 cy_c = process(int2(cy_id.xy));
    uint cy_i = (cy_id.y * cy_frame.image.x + cy_id.x) * 4u;
    cy_target[cy_i] = cy_c.r;
    cy_target[cy_i + 1u] = cy_c.g;
    cy_target[cy_i + 2u] = cy_c.b;
    cy_target[cy_i + 3u] = cy_c.a;
}
)";

constexpr std::array templates{
    ShaderTemplate{"Sobel edges", "Edge strength of the luminance.",
R"(// Edge strength of the luminance (Sobel operator).
// @param gain 0.5 20 4

vec4 process(ivec2 p) {
    float tl = luma(load(p + ivec2(-1, -1))), t = luma(load(p + ivec2(0, -1))), tr = luma(load(p + ivec2(1, -1)));
    float l = luma(load(p + ivec2(-1, 0))), r = luma(load(p + ivec2(1, 0)));
    float bl = luma(load(p + ivec2(-1, 1))), b = luma(load(p + ivec2(0, 1))), br = luma(load(p + ivec2(1, 1)));
    float gx = (tr + 2.0 * r + br) - (tl + 2.0 * l + bl);
    float gy = (bl + 2.0 * b + br) - (tl + 2.0 * t + tr);
    float edge = length(vec2(gx, gy)) / 8.0 * gain;
    return vec4(vec3(edge), 1.0);
}
)",
R"(// Edge strength of the luminance (Sobel operator).
// @param gain 0.5 20 4

float4 process(int2 p) {
    float tl = luma(load(p + int2(-1, -1))), t = luma(load(p + int2(0, -1))), tr = luma(load(p + int2(1, -1)));
    float l = luma(load(p + int2(-1, 0))), r = luma(load(p + int2(1, 0)));
    float bl = luma(load(p + int2(-1, 1))), b = luma(load(p + int2(0, 1))), br = luma(load(p + int2(1, 1)));
    float gx = (tr + 2.0 * r + br) - (tl + 2.0 * l + bl);
    float gy = (bl + 2.0 * b + br) - (tl + 2.0 * t + tr);
    float edge = length(float2(gx, gy)) / 8.0 * gain;
    return float4(edge, edge, edge, 1.0);
}
)"},
    ShaderTemplate{"Levels", "Black point, white point and gamma.",
R"(// Black point, white point and gamma.
// @param black 0 1 0
// @param white 0 1 1
// @param gamma 0.1 5 1

vec4 process(ivec2 p) {
    vec4 c = load(p);
    vec3 v = clamp((c.rgb - black) / max(white - black, 0.001), 0.0, 1.0);
    return vec4(pow(v, vec3(1.0 / gamma)), c.a);
}
)",
R"(// Black point, white point and gamma.
// @param black 0 1 0
// @param white 0 1 1
// @param gamma 0.1 5 1

float4 process(int2 p) {
    float4 c = load(p);
    float3 v = saturate((c.rgb - black) / max(white - black, 0.001));
    return float4(pow(v, 1.0 / gamma), c.a);
}
)"},
    ShaderTemplate{"Noise residual", "Difference between each pixel and the mean of its neighborhood.",
R"(// Difference between each pixel and the mean of its neighborhood, amplified.
// @param radius 1 4 1
// @param gain 1 50 10

vec4 process(ivec2 p) {
    int r = int(radius);
    vec3 sum = vec3(0.0);
    for (int y = -r; y <= r; ++y)
        for (int x = -r; x <= r; ++x) sum += load(p + ivec2(x, y)).rgb;
    float count = float((2 * r + 1) * (2 * r + 1));
    vec3 residual = abs(load(p).rgb - sum / count) * gain;
    return vec4(residual, 1.0);
}
)",
R"(// Difference between each pixel and the mean of its neighborhood, amplified.
// @param radius 1 4 1
// @param gain 1 50 10

float4 process(int2 p) {
    int r = int(radius);
    float3 sum = 0.0;
    for (int y = -r; y <= r; ++y)
        for (int x = -r; x <= r; ++x) sum += load(p + int2(x, y)).rgb;
    float count = float((2 * r + 1) * (2 * r + 1));
    float3 residual = abs(load(p).rgb - sum / count) * gain;
    return float4(residual, 1.0);
}
)"},
    ShaderTemplate{"Color amplification", "Amplify the distance of each color from its gray level.",
R"(// Amplify the distance of each color from its gray level.
// @param gain 1 20 6

vec4 process(ivec2 p) {
    vec4 c = load(p);
    float y = luma(c);
    return vec4(vec3(0.5) + (c.rgb - vec3(y)) * gain, c.a);
}
)",
R"(// Amplify the distance of each color from its gray level.
// @param gain 1 20 6

float4 process(int2 p) {
    float4 c = load(p);
    float y = luma(c);
    return float4(0.5 + (c.rgb - y) * gain, c.a);
}
)"},
    ShaderTemplate{"JPEG 8x8 grid", "Draw the JPEG block grid over the image to check its alignment.",
R"(// Draw the JPEG block grid over the image to check its alignment.
// @param offset_x 0 7 0
// @param offset_y 0 7 0
// @param opacity 0 1 0.6

vec4 process(ivec2 p) {
    vec4 c = load(p);
    bool line = (p.x - int(offset_x)) % 8 == 0 || (p.y - int(offset_y)) % 8 == 0;
    return line ? vec4(mix(c.rgb, vec3(1.0, 0.2, 0.2), opacity), 1.0) : c;
}
)",
R"(// Draw the JPEG block grid over the image to check its alignment.
// @param offset_x 0 7 0
// @param offset_y 0 7 0
// @param opacity 0 1 0.6

float4 process(int2 p) {
    float4 c = load(p);
    bool grid = (p.x - int(offset_x)) % 8 == 0 || (p.y - int(offset_y)) % 8 == 0;
    return grid ? float4(lerp(c.rgb, float3(1.0, 0.2, 0.2), opacity), 1.0) : c;
}
)"},
    ShaderTemplate{"Invert", "Minimal example: the complement of each color.",
R"(// Minimal example: return the color of pixel p.
vec4 process(ivec2 p) {
    vec4 c = load(p);
    return vec4(1.0 - c.rgb, c.a);
}
)",
R"(// Minimal example: return the color of pixel p.
float4 process(int2 p) {
    float4 c = load(p);
    return float4(1.0 - c.rgb, c.a);
}
)"},
};

bool identifier(std::string_view name) {
    if (name.empty() || name.size() > 32 || !(std::isalpha(static_cast<unsigned char>(name[0])) || name[0] == '_')) return false;
    return std::ranges::all_of(name, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; });
}

bool reserved(std::string_view name) {
    constexpr std::array names{"load", "luma", "image_width", "image_height", "process", "main", "p", "c"};
    return name.starts_with("cy_") || name.starts_with("gl_") ||
           std::ranges::find(names, name) != names.end();
}

std::optional<float> number(std::string_view token) {
    float value = 0;
    const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size() || !std::isfinite(value)) return {};
    return value;
}

// glslang reports "<temporary path>/source.comp:12: message"; keep "line 12: message".
std::string clean_diagnostic(std::string message) {
    for (const std::string_view marker : {"source.comp.hlsl:", "source.comp:"}) {
        for (auto at = message.find(marker); at != std::string::npos; at = message.find(marker)) {
            auto begin = at;
            while (begin > 0 && message[begin - 1] != ' ' && message[begin - 1] != '\n') --begin;
            message.replace(begin, at + marker.size() - begin, "line ");
        }
    }
    std::string kept;
    std::size_t start = 0;
    while (start < message.size()) {
        const auto end = std::min(message.find('\n', start), message.size());
        const auto line = std::string_view(message).substr(start, end - start);
        const bool path_only = line.ends_with("source.comp") || line.ends_with("source.comp.hlsl") || line.ends_with("source.comp\r") ||
                               line.ends_with("source.comp.hlsl\r");
        if (!path_only && !line.empty() && line != "\r") (kept += line) += '\n';
        start = end + 1;
    }
    constexpr std::string_view prefix = "Could not compile compute shader. ";
    if (kept.starts_with(prefix)) kept.erase(0, prefix.size());
    while (!kept.empty() && (kept.back() == '\n' || kept.back() == '\r')) kept.pop_back();
    return kept;
}

} // namespace

ParsedShader parse_shader_parameters(std::string_view code) {
    ParsedShader result;
    std::size_t line_number = 0, start = 0;
    while (start <= code.size()) {
        const auto end = std::min(code.find('\n', start), code.size());
        auto line = code.substr(start, end - start);
        ++line_number;
        start = end + 1;
        const auto at = line.find("@param");
        if (at == std::string_view::npos || line.substr(0, at).find("//") == std::string_view::npos) {
            if (end == code.size()) break;
            continue;
        }
        line.remove_prefix(at + 6);
        std::vector<std::string_view> tokens;
        while (!line.empty()) {
            const auto begin = line.find_first_not_of(" \t\r");
            if (begin == std::string_view::npos) break;
            line.remove_prefix(begin);
            const auto stop = std::min(line.find_first_of(" \t\r"), line.size());
            tokens.push_back(line.substr(0, stop));
            line.remove_prefix(stop);
        }
        const auto fail = [&](const char* why) {
            if (result.error.empty()) result.error = "line " + std::to_string(line_number) + ": " + why;
        };
        if (tokens.size() < 3 || tokens.size() > 4) { fail("expected @param name minimum maximum [default]"); continue; }
        ShaderParameter parameter;
        parameter.name = tokens[0];
        if (!identifier(parameter.name)) { fail("invalid parameter name"); continue; }
        if (reserved(parameter.name)) { fail("this parameter name is reserved"); continue; }
        if (std::ranges::find(result.parameters, parameter.name, &ShaderParameter::name) != result.parameters.end()) {
            fail("duplicate parameter name");
            continue;
        }
        const auto low = number(tokens[1]), high = number(tokens[2]);
        const auto initial = tokens.size() == 4 ? number(tokens[3]) : low;
        if (!low || !high || !initial || !(*high > *low)) { fail("expected numbers with minimum < maximum"); continue; }
        parameter.minimum = *low;
        parameter.maximum = *high;
        parameter.initial = std::clamp(*initial, *low, *high);
        if (result.parameters.size() == max_shader_parameters) { fail("at most 16 parameters"); continue; }
        result.parameters.push_back(std::move(parameter));
        if (end == code.size()) break;
    }
    return result;
}

std::string shader_program(std::string_view code, ShaderLanguage language, std::span<const ShaderParameter> parameters) {
    const bool hlsl = language == ShaderLanguage::hlsl;
    std::string source(hlsl ? hlsl_prelude : glsl_prelude);
    for (std::size_t i = 0; i < parameters.size(); ++i)
        source += "#define " + parameters[i].name + " (cy_settings[" + std::to_string(i) + "])\n";
    source += "#line 1\n";
    source += code;
    source += hlsl ? hlsl_main : glsl_main;
    return source;
}

std::span<const ShaderTemplate> shader_templates() { return templates; }

CompiledShader compile_user_shader(std::shared_ptr<const GpuDevice> device, const ShaderCompiler& compiler,
                                   std::string_view code, ShaderLanguage language) {
    if (!device) throw Error(ErrorCode::unavailable, "Vulkan compute is not configured.");
    if (code.size() > max_shader_source) throw Error(ErrorCode::limit, "The shader exceeds 256 KB.");
    if (code.find("process") == std::string_view::npos)
        throw Error(ErrorCode::invalid_argument, language == ShaderLanguage::hlsl ? "Define float4 process(int2 p)." :
                                                                                    "Define vec4 process(ivec2 p).");
    auto parsed = parse_shader_parameters(code);
    if (!parsed.error.empty()) throw Error(ErrorCode::invalid_argument, "@param " + parsed.error);
    CompiledShader result;
    try {
        result.program = device->create_program(compile_compute_shader(shader_program(code, language, parsed.parameters),
                                                                       language, compiler));
    } catch (const Error& error) {
        throw Error(error.code(), clean_diagnostic(error.what()));
    }
    if (!result.program) throw Error(ErrorCode::unavailable, "Could not create the GPU program.");
    result.device = std::move(device);
    result.parameters = std::move(parsed.parameters);
    result.language = language;
    result.code = code;
    return result;
}

ShaderOutput run_user_shader(const CompiledShader& shader, const RgbaImage& input, std::span<const float> values) {
    if (!shader.program) throw Error(ErrorCode::invalid_argument, "Compile the shader first.");
    std::array<float, max_shader_parameters> settings{};
    for (std::size_t i = 0; i < shader.parameters.size(); ++i)
        settings[i] = i < values.size() ? values[i] : shader.parameters[i].initial;
    ShaderOutput output;
    const RgbaImage* source = &input;
    RgbaImage reduced;
    for (int attempt = 0;; ++attempt) {
        const auto w = source->width, h = source->height;
        if (w > 1u << 20 || h > 1u << 20) throw Error(ErrorCode::limit, "Image too large for the GPU.");
        try {
            const GpuDispatch request{source->rgba, settings, w * h * 4,
                {static_cast<std::uint32_t>((w + 7) / 8), static_cast<std::uint32_t>((h + 7) / 8), 1},
                {static_cast<std::uint32_t>(w), static_cast<std::uint32_t>(h), 4, 0, 0, 0, 0, 0}};
            output.image = {w, h, shader.program->dispatch(request)};
            break;
        } catch (const Error& error) {
            if (error.code() != ErrorCode::limit || attempt == 4 || w * h < 4096) throw;
            reduced = shrink_to(*source, w * h / 2);
            source = &reduced;
            output.reduced = true;
        }
    }
    if (output.image.rgba.size() != output.image.width * output.image.height * 4)
        throw Error(ErrorCode::malformed, "The GPU returned an incomplete image.");
    for (auto& value : output.image.rgba) if (!std::isfinite(value)) value = 0;
    return output;
}

} // namespace cyimagelab::app
