#pragma once

#include "services.hpp"

#include <cyimagelab/ui/workspace.hpp>

namespace cyimagelab::app {

void register_setup_translations();

struct SetupRequest {
    std::vector<std::string> download_profiles; // Models to download and enable.
    bool finished = false;                      // Close the assistant and remember it ran.
    bool open_settings = false;
};

// A guided first launch: language and theme, what is ready, the external tools found on this
// computer, and a one-click download of the recommended local models.
class SetupAssistant {
public:
    explicit SetupAssistant(const AppConfig&);
    [[nodiscard]] std::optional<SetupRequest> draw(bool* open, const WorkspaceEngine&,
                                                   std::span<const ui::TaskAvailability>, bool busy,
                                                   std::string_view feedback);

private:
    struct ToolEntry {
        const char* key;
        const char* name;
        const char* purpose;
        std::string found;
    };
    struct ModelEntry {
        LocalModelProfile profile;
        bool present = false, chosen = false;
        std::uint64_t bytes = 0;
    };
    std::vector<ToolEntry> tools_;
    std::vector<ModelEntry> models_;
    std::string catalog_issue_;
    int step_ = 0;
};

} // namespace cyimagelab::app
