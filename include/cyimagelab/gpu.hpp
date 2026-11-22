#pragma once

#include <cyimagelab/tools.hpp>

#include <array>

namespace cyimagelab {

enum class ShaderLanguage { hlsl, glsl };

struct ShaderCompiler {
    std::filesystem::path glslang; // glslang or glslangValidator, built with HLSL support.
    ProcessRunner runner;
    std::chrono::milliseconds timeout = std::chrono::seconds(30);
};

[[nodiscard]] std::vector<std::uint32_t> compile_compute_shader(
    std::string_view source, ShaderLanguage, const ShaderCompiler&);

// Set 0 bindings 0/1 are read-only float arrays. Binding 2 is a writable float array.
// The shader entry point is main. The 32-byte push constant layout is two uint4/uvec4 values.
struct GpuDispatch {
    std::span<const float> input0;
    std::span<const float> input1;
    std::size_t output_floats;
    std::array<std::uint32_t, 3> workgroups;
    std::array<std::uint32_t, 8> constants{};
};

class GpuProgram {
public:
    virtual ~GpuProgram() = default;
    [[nodiscard]] virtual std::vector<float> dispatch(const GpuDispatch&) const = 0;
};

class GpuDevice {
public:
    virtual ~GpuDevice() = default;
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    [[nodiscard]] virtual std::shared_ptr<const GpuProgram> create_program(std::span<const std::uint32_t> spirv) const = 0;
};

struct VulkanGpuOptions {
    std::optional<std::size_t> device_index; // Enumerated physical device index; defaults to a compute-capable GPU.
    std::size_t max_dispatch_bytes = 256 * 1024 * 1024;
};

[[nodiscard]] std::shared_ptr<const GpuDevice> make_vulkan_gpu(VulkanGpuOptions = {});

struct GpuTileStatistics {
    std::size_t tile_side;
    Map mean, variance, minimum, maximum;
};

class GpuForensics {
public:
    GpuForensics(std::shared_ptr<const GpuDevice>, const ShaderCompiler&, ShaderLanguage = ShaderLanguage::glsl);
    [[nodiscard]] std::string_view device_name() const noexcept;
    [[nodiscard]] ShaderLanguage language() const noexcept;
    [[nodiscard]] Map noise(const Pixels&) const;
    [[nodiscard]] Map difference(const Pixels&, const Pixels& reference) const;
    [[nodiscard]] Map jpeg_error_levels(const Pixels&, int quality = 90) const;
    [[nodiscard]] GpuTileStatistics tile_statistics(const Pixels&, std::size_t tile_side = 64) const;

private:
    std::shared_ptr<const GpuDevice> device_;
    std::shared_ptr<const GpuProgram> program_;
    ShaderLanguage language_;
};

struct GpuForensicOptions {
    std::size_t tile_side = 64;
    int jpeg_quality = 90;
};

[[nodiscard]] std::shared_ptr<const Analyzer> make_gpu_forensic_analyzer(
    std::shared_ptr<const GpuForensics>, GpuForensicOptions = {});

} // namespace cyimagelab
