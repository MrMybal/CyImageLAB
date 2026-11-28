#pragma once

#include "services.hpp"

#include <cyimagelab/ui/workspace.hpp>

namespace cyimagelab::app {

struct SettingsRequest {
    AppConfig config;
    std::string download_profile;
    bool refresh_models = false;
};

void register_settings_translations();
void draw_model_hub_status(const ModelHubCatalog&);
[[nodiscard]] std::vector<ui::TaskAvailability> task_availability(const WorkspaceEngine&);

class Settings {
public:
    Settings(const AppConfig&, const ModelHubCatalog&);

    [[nodiscard]] std::optional<SettingsRequest> draw(bool* open, bool busy, std::string_view feedback,
                                                       const WorkspaceEngine&, bool refreshing_models);
private:
    struct PathEntry {
        const char* key;
        const char* name;
        std::array<char, 2048> value{};
        std::string discovered;
        bool overflow = false; // The stored value is too long for the field and is kept unchanged.
    };
    struct Profile {
        LocalModelProfile model;
        bool active = false;
        bool present = false;
        bool edited = false;
    };
    [[nodiscard]] AppConfig edited_config() const;

    AppConfig original_;
    std::array<PathEntry, 10> paths_;
    std::array<char, 64> device_{};
    bool device_overflow_ = false;
    std::vector<Profile> profiles_;
    std::string catalog_issue_;
};

} // namespace cyimagelab::app
