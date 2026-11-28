#pragma once

#include "model_hub.hpp"

#include <cyimagelab/cyimagelab.hpp>
#include <cyimagelab/gpu.hpp>
#include <cyimagelab/vision.hpp>
#include <json.hpp>

namespace cyimagelab::app {

using Json = nlohmann::json;

struct AppConfig {
    Json data = Json::object();
    std::filesystem::path data_directory;
    std::filesystem::path profile_directory;
    std::filesystem::path config_file;

    [[nodiscard]] std::filesystem::path path(std::string_view key,
                                             std::filesystem::path fallback = {}) const;
};

[[nodiscard]] std::filesystem::path executable_directory();
[[nodiscard]] std::string path_utf8(const std::filesystem::path&);
[[nodiscard]] std::filesystem::path utf8_path(std::string_view);
[[nodiscard]] AppConfig load_config(const std::filesystem::path& override_path = {});
void save_config(const AppConfig&);
[[nodiscard]] std::filesystem::path tool_path(const AppConfig&, std::string_view key, std::string_view executable);
[[nodiscard]] std::filesystem::path cache_directory(const AppConfig&);
[[nodiscard]] std::vector<LocalModelProfile> model_profiles(const AppConfig&);
[[nodiscard]] bool model_files_present(const AppConfig&, const LocalModelProfile&);

class WorkspaceEngine {
public:
    explicit WorkspaceEngine(const AppConfig&, ModelHubCatalog = {});

    Engine engine;
    std::optional<ModelStore> model_store;
    std::shared_ptr<const GpuForensics> gpu;
    // The same Vulkan device and shader compiler, for user shaders. Empty when Vulkan is not configured.
    std::shared_ptr<const GpuDevice> gpu_device;
    std::optional<ShaderCompiler> shader_compiler;
    ShaderLanguage shader_language = ShaderLanguage::glsl;
    std::vector<std::string> diagnostics;
    ModelHubCatalog model_hub;
};

[[nodiscard]] std::shared_ptr<const Decoder> make_wic_decoder();
[[nodiscard]] std::string encode_png_base64(std::size_t width, std::size_t height,
                                             std::span<const std::uint8_t> rgba);
// Writes an RGBA8 image as PNG, replacing the file only once it is complete.
void save_png(const std::filesystem::path&, std::size_t width, std::size_t height, std::span<const std::uint8_t> rgba);
void save_report(const std::filesystem::path& path, const Report& report, bool include_map_values);
void save_file_bytes(const std::filesystem::path&, std::string_view);
void save_byte_range(const std::filesystem::path&, const Image&, ByteRange);

} // namespace cyimagelab::app
