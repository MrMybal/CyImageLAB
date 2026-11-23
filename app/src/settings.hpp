#pragma once

#include "services.hpp"

#include <cyimagelab/ui/workspace.hpp>

namespace cyimagelab::app {

struct SettingsRequest {
    AppConfig config;
    std::string download_profile;
};

void register_settings_translations();
[[nodiscard]] std::vector<ui::TaskAvailability> task_availability(const WorkspaceEngine&);

class Settings {
public:
    explicit Settings(const AppConfig&);

    [[nodiscard]] std::optional<SettingsRequest> draw(bool* open, bool busy, std::string_view feedback,
                                                       const WorkspaceEngine&);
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
    };
    [[nodiscard]] AppConfig edited_config() const;

    AppConfig original_;
    std::array<PathEntry, 9> paths_;
    std::array<char, 64> device_{};
    bool device_overflow_ = false;
    std::vector<Profile> profiles_;
    std::string catalog_issue_;
};

} // namespace cyimagelab::app
