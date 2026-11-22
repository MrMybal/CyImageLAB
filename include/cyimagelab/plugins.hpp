#pragma once

#include <cyimagelab/cyimagelab.hpp>

namespace cyimagelab {

struct PluginOptions {
    std::size_t max_output_items = 512;
    std::size_t max_output_bytes = 64 * 1024 * 1024;
};

struct LoadedPlugin {
    std::string id;
    std::vector<std::shared_ptr<const Analyzer>> analyzers;
};

// Enumerates regular library files in the directory. The caller selects which ones to load.
[[nodiscard]] std::vector<std::filesystem::path> discover_plugins(const std::filesystem::path& directory);
[[nodiscard]] LoadedPlugin load_plugin(const std::filesystem::path&, PluginOptions = {});
void register_plugin(Engine&, const LoadedPlugin&);

} // namespace cyimagelab
