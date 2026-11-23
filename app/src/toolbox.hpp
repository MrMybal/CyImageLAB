#pragma once

#include "manual.hpp"

#include <array>

namespace cyimagelab::app {

void register_toolbox_translations();

struct ToolPanelActions {
    std::optional<ToolRequest> run;
    bool open_reference = false, export_report = false;
};

struct ToolEntry {
    Tool tool;
    int family; // 0 editing clues, 1 hidden data, 2 image processing, 3 local analyzers.
    const char* icon;
    std::string name, summary;
};

// Translated tools in display order, for menus and shortcuts.
[[nodiscard]] std::vector<ToolEntry> tool_entries();
[[nodiscard]] std::string tool_family_label(int family);

class Toolbox {
public:
    // The parameter column of the tool page.
    [[nodiscard]] ToolPanelActions draw(const WorkspaceEngine&, bool has_file, const Pixels*, const Pixels* reference,
                                        bool has_result, bool busy);
    // Sidebar entries. Returns true when a tool was chosen. A compact sidebar shows icons only.
    [[nodiscard]] bool draw_navigation(bool active, bool compact);
    [[nodiscard]] Tool selected() const noexcept { return options_.tool; }
    void select(Tool tool) noexcept;

private:
    ToolRequest options_;
    std::array<char, 128> qualities_{'7', '0', ',', ' ', '8', '0', ',', ' ', '9', '0', ',', ' ', '9', '5'};
    std::string error_;
};

} // namespace cyimagelab::app
