#pragma once

#include <cyimagelab/vision.hpp>

#include <map>

namespace cyimagelab::app {

struct AppConfig;

inline constexpr auto model_hub_setup_url = "https://github.com/MrMybal/CyModelHub/releases/latest";

struct SharedModel {
    std::string status;
    std::vector<std::filesystem::path> files;
};

struct ModelHubCatalog {
    // A catalogue of zero models still means the service answered.
    std::optional<std::size_t> total;
    std::string error;
    std::vector<std::string> names;
    std::map<std::string, SharedModel, std::less<>> profiles;
    [[nodiscard]] bool ready(std::string_view id) const;
};

// Service calls can start the Hub and block. Use these from a background job.
[[nodiscard]] ModelHubCatalog query_model_hub(const AppConfig&);
void install_model(const AppConfig&, std::string_view id);

} // namespace cyimagelab::app
