#pragma once

#include "manual.hpp"

#include <array>

namespace cyimagelab::app {

void register_toolbox_translations();

struct ToolPanelActions {
    std::optional<ToolRequest> run;
    bool open_reference = false, export_report = false;
};

class Toolbox {
public:
    [[nodiscard]] ToolPanelActions draw(const WorkspaceEngine&, bool has_file, const Pixels*, const Pixels* reference,
                                        bool has_result, bool busy);
    [[nodiscard]] bool draw_navigation(bool active);
    [[nodiscard]] Tool selected() const noexcept { return options_.tool; }

private:
    ToolRequest options_;
    std::array<char, 128> qualities_{'7', '0', ',', ' ', '8', '0', ',', ' ', '9', '0', ',', ' ', '9', '5'};
    std::string error_;
};

} // namespace cyimagelab::app
