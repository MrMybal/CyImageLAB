#include <cyimagelab/gpu.hpp>
#include <cyimagelab/plugins.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>

namespace {

using namespace cyimagelab;

void require(bool passes, std::string_view message) {
    if (!passes) throw std::runtime_error(std::string(message));
}

template<class T>
void expects(ErrorCode code, T run) {
    try {
        run();
    } catch (const Error& error) {
        if (error.code() == code) return;
        throw;
    }
    throw std::runtime_error("Expected CyImageLab error.");
}

Image pnm(std::size_t width, std::size_t height, std::span<const std::uint8_t> values) {
    const auto header = "P5\n" + std::to_string(width) + " " + std::to_string(height) + "\n255\n";
    std::vector<std::uint8_t> data(header.begin(), header.end());
    data.insert(data.end(), values.begin(), values.end());
    return Image(std::move(data), "fixture.pgm");
}

void test_plugin(const std::filesystem::path& path) {
    const auto files = discover_plugins(std::filesystem::absolute(path).parent_path());
    require(std::ranges::any_of(files, [&](const auto& selected) { return selected.filename() == path.filename(); }),
            "Plugin discovery.");
    const auto img = pnm(2, 2, std::array<std::uint8_t, 4>{1, 2, 3, 4});
    const auto ref = pnm(2, 2, std::array<std::uint8_t, 4>{0, 4, 3, 1});
    Engine engine;
    register_plugin(engine, load_plugin(path));
    const AnalysisOptions options{.tasks = {Task::forensic}, .reference = &ref};
    const auto report = engine.analyze(img, options);
    const auto valid = std::ranges::find(report.results, "fixture-difference", &AnalysisResult::analyzer);
    require(valid != report.results.end() && valid->status == Status::completed &&
            valid->maps.size() == 1 && valid->maps[0].values == std::vector<float>{1, -2, 0, 3} &&
            valid->fields[0].bytes && valid->findings[0].region,
            "Plugin analyzer output and module lifetime.");
    const auto invalid = std::ranges::find(report.results, "fixture-invalid", &AnalysisResult::analyzer);
    require(invalid != report.results.end() && invalid->status == Status::failed &&
            invalid->diagnostic.find("Invalid plugin map") != std::string::npos, "Invalid plugin output rejected.");

    const auto loaded = load_plugin(path);
    Engine collision;
    collision.add_analyzer(loaded.analyzers[1]);
    expects(ErrorCode::invalid_argument, [&] { register_plugin(collision, loaded); });
    const auto after = collision.analyze(img, options);
    require(std::ranges::find(after.results, "fixture-difference", &AnalysisResult::analyzer) == after.results.end(),
            "Plugin registration is atomic.");
}

void compare(const Map& actual, const Map& expected, float tolerance = 0.000003f) {
    require(actual.width == expected.width && actual.height == expected.height &&
            actual.values.size() == expected.values.size(), "GPU map dimensions.");
    for (std::size_t i = 0; i < actual.values.size(); ++i) {
        if (std::abs(actual.values[i] - expected.values[i]) > tolerance) {
            throw std::runtime_error(actual.name + " differs at cell " + std::to_string(i) + " (" +
                std::to_string(actual.values[i]) + " vs " + std::to_string(expected.values[i]) + ").");
        }
    }
}

void stats_parity(const Pixels& pixels, const GpuTileStatistics& actual) {
    const auto& gray = std::get<std::vector<std::uint8_t>>(pixels.samples);
    const auto side = actual.tile_side;
    const auto width = (pixels.width + side - 1) / side, height = (pixels.height + side - 1) / side;
    auto mean = Map{"mean", width, height, std::vector<float>(width * height)};
    auto variance = mean, minimum = mean, maximum = mean;
    for (std::size_t ty = 0; ty < height; ++ty) {
        for (std::size_t tx = 0; tx < width; ++tx) {
            double sum = 0, square = 0;
            float low = 1, high = 0;
            std::size_t count = 0;
            for (auto y = ty * side; y < std::min((ty + 1) * side, pixels.height); ++y) {
                for (auto x = tx * side; x < std::min((tx + 1) * side, pixels.width); ++x) {
                    const auto value = gray[y * pixels.width + x] / 255.0f;
                    sum += value;
                    square += static_cast<double>(value) * value;
                    low = std::min(low, value);
                    high = std::max(high, value);
                    ++count;
                }
            }
            const auto i = ty * width + tx;
            mean.values[i] = static_cast<float>(sum / count);
            variance.values[i] = static_cast<float>(square / count - (sum / count) * (sum / count));
            minimum.values[i] = low;
            maximum.values[i] = high;
        }
    }
    compare(actual.mean, mean);
    compare(actual.variance, variance);
    compare(actual.minimum, minimum);
    compare(actual.maximum, maximum);
}

void test_gpu(const std::filesystem::path& executable) {
    const ShaderCompiler compiler{executable, native_process_runner()};
    const auto device = make_vulkan_gpu();
    std::cout << "Device " << device->name() << '\n';
    const auto glsl = R"(
#version 450
layout(local_size_x = 1) in;
layout(set = 0, binding = 0, std430) readonly buffer A { float a[]; };
layout(set = 0, binding = 1, std430) readonly buffer B { float b[]; };
layout(set = 0, binding = 2, std430) writeonly buffer Out { float r[]; };
layout(push_constant) uniform Params { uvec4 p; uvec4 q; } args;
void main() { uint i = gl_GlobalInvocationID.x; r[i] = a[i] + float(args.q.w) * b[i]; }
)";
    const auto hlsl = R"(
struct Params { uint4 p; uint4 q; };
[[vk::push_constant]] ConstantBuffer<Params> args;
[[vk::binding(0,0)]] StructuredBuffer<float> a;
[[vk::binding(1,0)]] StructuredBuffer<float> b;
[[vk::binding(2,0)]] RWStructuredBuffer<float> r;
[numthreads(1,1,1)]
void main(uint3 threadId : SV_DispatchThreadID) { uint i = threadId.x; r[i] = a[i] + float(args.q.w) * b[i]; }
)";

    std::vector<std::uint8_t> gray(19 * 15);
    for (std::size_t i = 0; i < gray.size(); ++i) gray[i] = static_cast<std::uint8_t>((i * i + 7 * i) % 255);
    auto input = pnm(19, 15, gray);
    auto reference = pnm(19, 15, std::vector<std::uint8_t>(gray.size(), 70));
    Engine engine;
    const auto pixels = engine.decode(input);
    const auto other = engine.decode(reference);
    for (const auto lang : {ShaderLanguage::glsl, ShaderLanguage::hlsl}) {
        auto gpu = std::make_shared<GpuForensics>(device, compiler, lang);
        compare(gpu->noise(pixels), noise_residual(pixels));
        compare(gpu->difference(pixels, other), difference(pixels, other));
        compare(gpu->jpeg_error_levels(pixels, 79), jpeg_error_levels(pixels, 79));
        stats_parity(pixels, gpu->tile_statistics(pixels, 8));

        Pixels rgb;
        rgb.width = pixels.width;
        rgb.height = pixels.height;
        rgb.channels = 3;
        rgb.channel_names = {"R", "G", "B"};
        std::vector<float> rgb_samples(gray.size() * 3);
        for (std::size_t i = 0; i < rgb_samples.size(); ++i) rgb_samples[i] = std::sin(i * 0.35f) * 0.5f + 0.5f;
        rgb.samples = rgb_samples;
        auto rgb_ref = rgb;
        rgb_ref.samples = std::vector<std::uint16_t>(rgb_samples.size(), 12345);
        compare(gpu->noise(rgb), noise_residual(rgb));
        compare(gpu->difference(rgb, rgb_ref), difference(rgb, rgb_ref));
        compare(gpu->jpeg_error_levels(rgb, 90), jpeg_error_levels(rgb, 90));

        const auto spirv = compile_compute_shader(lang == ShaderLanguage::glsl ? glsl : hlsl, lang, compiler);
        const auto program = device->create_program(spirv);
        const std::array a{1.0f, 3.0f, 7.0f}, b{2.0f, 5.0f, 6.0f};
        require(program->dispatch({a, b, 3, {3, 1, 1}, {0, 0, 0, 0, 0, 0, 0, 2}}) ==
                    std::vector<float>{5, 13, 19}, "Custom compute shader dispatch.");
        expects(ErrorCode::limit, [&] { (void)program->dispatch({a, b, 3, {0, 1, 1}, {}}); });

        Engine reporting;
        reporting.add_analyzer(make_gpu_forensic_analyzer(std::move(gpu), {.tile_side = 8, .jpeg_quality = 79}));
        const auto report = reporting.analyze(input, {.tasks = {Task::manipulation}, .reference = &reference});
        const auto entry = std::ranges::find(report.results, "gpu-pixel-forensics", &AnalysisResult::analyzer);
        require(entry != report.results.end() && entry->status == Status::completed && entry->maps.size() == 7,
                "GPU outputs in the Engine report.");
        std::cout << (lang == ShaderLanguage::hlsl ? "HLSL" : "GLSL") << " parity and custom compute passed\n";
    }
    expects(ErrorCode::invalid_argument, [&] { (void)compile_compute_shader("#invalid", ShaderLanguage::glsl, compiler); });
    expects(ErrorCode::malformed, [&] { (void)device->create_program(std::array<std::uint32_t, 5>{}); });
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) return 2;
        if (std::string_view(argv[1]) == "plugin") test_plugin(argv[2]);
        else if (std::string_view(argv[1]) == "gpu") test_gpu(argv[2]);
        else return 2;
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
