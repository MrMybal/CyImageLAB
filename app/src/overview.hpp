#pragma once

#include "toolbox.hpp"

#include <cyimagelab/ui/workspace.hpp>

namespace cyimagelab::app {

void register_overview_translations();

struct OverviewInput {
    const Image* file = nullptr;
    const Pixels* pixels = nullptr;
    cyui::ImageData texture;
    std::string_view decode_warning;
    const Image* reference = nullptr;
    const FileInspection* inspection = nullptr;
    const Report* report = nullptr;
    const OriginSummary* origin = nullptr;
    std::size_t selected_tasks = 0;
    std::size_t frame = 0;
    bool busy = false, analyzing = false, has_vision = false;
    std::span<const std::string> recent; // UTF-8 paths, most recent first.
};

struct OverviewActions {
    bool open_image = false, open_reference = false, clear_reference = false, analyze = false;
    bool choose_tasks = false, open_structure = false, open_investigation = false, open_vision = false;
    std::optional<std::string> open_recent;
    std::optional<std::pair<std::size_t, std::size_t>> show_result; // Result index and finding index.
    std::optional<Tool> open_tool;
};

// The landing page: a welcome screen without an image, a dashboard of the file and its report otherwise.
[[nodiscard]] OverviewActions draw_overview(const OverviewInput&);

} // namespace cyimagelab::app
