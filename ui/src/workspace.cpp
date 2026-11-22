#include <cyimagelab/ui/workspace.hpp>

#include "strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cyimagelab::ui {
namespace {

using detail::label;
using detail::text;

struct TaskEntry { Task task; const char* caption; };
constexpr std::array task_entries{
    TaskEntry{Task::metadata, "Metadata"}, TaskEntry{Task::provenance, "Provenance"},
    TaskEntry{Task::manipulation, "Manipulation"}, TaskEntry{Task::camera, "Camera"},
    TaskEntry{Task::synthetic, "Synthetic image"}, TaskEntry{Task::hidden_data, "Hidden data"},
    TaskEntry{Task::barcode, "Barcodes"}, TaskEntry{Task::ocr, "OCR"},
    TaskEntry{Task::vision, "Image description"}, TaskEntry{Task::forensic, "Forensic signals"}
};

std::string task_name(Task task) {
    const auto found = std::ranges::find(task_entries, task, &TaskEntry::task);
    return text(found == task_entries.end() ? "Results" : found->caption);
}

struct StatusLabel { const char* name; cyui::Tone tone; };
StatusLabel status_label(Status status) {
    switch (status) {
    case Status::completed: return {"Completed", cyui::Tone::success};
    case Status::unavailable: return {"Unavailable", cyui::Tone::neutral};
    case Status::unsupported: return {"Unsupported", cyui::Tone::neutral};
    case Status::inconclusive: return {"Inconclusive", cyui::Tone::warning};
    case Status::failed: return {"Failed", cyui::Tone::error};
    }
    return {"Unavailable", cyui::Tone::neutral};
}

std::string analyzer_name(std::string_view id) {
    using Pair = std::pair<std::string_view, const char*>;
    static constexpr std::array names{
        Pair{"structure", "Structure"}, Pair{"file-structure", "Structure"},
        Pair{"pixel-inspection", "Pixel inspection"}, Pair{"advanced-forensic", "Advanced forensics"},
        Pair{"gpu-pixel-forensics", "GPU analysis"}, Pair{"geometric-forensic", "Image registration"},
        Pair{"jpeg-dct-forensic", "JPEG coefficients"}, Pair{"decoded-bit-plane", "Bit planes"},
        Pair{"cymcp-vision", "AI vision"}, Pair{"c2patool", "C2PA credentials"},
        Pair{"exiftool", "EXIF metadata"}, Pair{"sensor-and-lens-consistency", "Sensor and lens"},
        Pair{"embedded-previews", "Embedded previews"}, Pair{"synthetic", "AI generation detection"},
        Pair{"camera", "Camera comparison"}, Pair{"ocr", "Text recognition"}, Pair{"barcode", "Barcodes"},
        Pair{"manual-ela", "JPEG error levels"}, Pair{"manual-noise", "Noise residual"},
        Pair{"manual-difference", "Reference difference"}, Pair{"manual-bit-plane", "Bit planes"},
        Pair{"manual-extract-bits", "Extracted bits"}, Pair{"manual-spectrum", "Frequency spectrum"},
        Pair{"manual-blocks", "Repeated blocks"}, Pair{"manual-jpeg-sweep", "JPEG quality sweep"},
        Pair{"manual-tiles", "GPU tile statistics"}, Pair{"dda", "DDA · AI detector"},
        Pair{"univfd", "UnivFD · AI detector"}, Pair{"florence-2-base", "Florence-2 · Description and objects"},
        Pair{"qwen2.5-vl-7b", "Qwen · Description and objects (7B)"},
        Pair{"qwen2.5-vl-32b", "Qwen · Description and objects (32B)"},
        Pair{"tesseract", "Tesseract · Text recognition"}, Pair{"zxing-cpp", "ZXing · Barcodes"},
        Pair{"catnet-v2", "CAT-Net · JPEG regions"}, Pair{"wam-mit", "WAM · Watermark search"},
        Pair{"safire", "SAFIRE · Image regions"}
    };
    for (const auto& [key, caption] : names) if (key == id) return text(caption);
    return std::string(id);
}

const char* result_context(const AnalysisResult& result) {
    if (result.analyzer == "file-structure" || result.analyzer == "structure")
        return "Reads headers, blocks and available checksums. Format deviations can be caused by encoding or damage.";
    if (result.analyzer == "c2patool")
        return "Checks the embedded manifest and its signature. Read the validation state before relying on the declared origin.";
    if (result.analyzer == "exiftool")
        return "Reads metadata recorded in the file. Camera and software fields can be edited.";
    if (result.analyzer == "pixel-inspection" || result.analyzer == "gpu-pixel-forensics")
        return "Maps local pixel differences. Lighting, detail, compression and editing can all influence them.";
    if (result.analyzer == "advanced-forensic" || result.analyzer == "jpeg-dct-forensic")
        return "Measures patterns linked to compression and processing. Inspect the maps alongside the original image.";
    if (result.analyzer == "sensor-and-lens-consistency")
        return "Measures local color and sensor patterns. Compare supported areas and avoid inferring a specific camera model from these maps.";
    if (result.task == Task::synthetic)
        return "Scores reflect the detector’s response on this image. They are not calibrated probabilities of AI generation.";
    if (result.vision || result.task == Task::vision)
        return "Descriptions and boxes are estimates from a vision model. Select an annotation to locate it in the image.";
    if (result.task == Task::hidden_data)
        return "Check whether the pattern or data is consistent across selections. Visible patterns may occur in ordinary encoding.";
    return nullptr;
}

int result_group(Task task) {
    switch (task) {
    case Task::metadata: case Task::provenance: return 0;
    case Task::manipulation: case Task::forensic: case Task::camera: return 1;
    case Task::hidden_data: case Task::barcode: case Task::ocr: return 2;
    case Task::synthetic: case Task::vision: return 3;
    }
    return 0;
}

std::string map_name(std::string_view id) {
    if (id == "noise-residual" || id == "gpu-noise-residual") return text("Noise residual");
    if (id == "jpeg-error-levels" || id == "gpu-jpeg-error-levels") return text("JPEG error levels");
    if (id == "reference-difference" || id == "gpu-reference-difference") return text("Reference difference");
    return std::string(id);
}

bool has_samples(const Map& map) {
    return map.width && map.height && map.width <= map.values.size() / map.height &&
           map.width * map.height == map.values.size();
}

std::size_t default_map(const AnalysisResult& result) {
    const auto found = std::ranges::find_if(result.maps, has_samples);
    return found == result.maps.end() ? no_selection : static_cast<std::size_t>(found - result.maps.begin());
}

void choose_result(ReportState& state, const Report& report, std::size_t index) {
    state.result = index;
    state.map = default_map(report.results[index]);
    state.finding = state.annotation = no_selection;
}

void refresh_report(ReportState& state, const Report* report, std::uint64_t revision) {
    if (state.previous != report || state.revision != revision) {
        state.previous = report;
        state.revision = revision;
        state.result = state.map = state.finding = state.annotation = no_selection;
    }
    if (!report || report->results.empty() || state.result < report->results.size()) return;
    const auto found = std::ranges::find_if(report->results, [](const AnalysisResult& item) {
        return item.status == Status::completed && (item.vision || default_map(item) != no_selection);
    });
    choose_result(state, *report, found == report->results.end() ? 0 : static_cast<std::size_t>(found - report->results.begin()));
}

void wrapped(std::string_view value) {
    if (value.empty()) return;
    ImGui::PushTextWrapPos();
    ImGui::TextUnformatted(value.data(), value.data() + value.size());
    ImGui::PopTextWrapPos();
}

bool row(const char* id, const std::string& title, const std::string& subtitle, bool active, ImU32 marker = 0) {
    const auto start = ImGui::GetCursorScreenPos();
    const auto line = ImGui::GetTextLineHeight();
    const auto width = ImGui::GetContentRegionAvail().x;
    const auto pressed = ImGui::Selectable(id, active, ImGuiSelectableFlags_None, {0, line * 2 + cyui::dp(6)});
    auto* draw = ImGui::GetWindowDrawList();
    const auto& p = cyui::palette();
    const auto indent = cyui::dp(marker ? 19.0f : 7.0f);
    if (marker) draw->AddCircleFilled({start.x + cyui::dp(8), start.y + cyui::dp(3) + line * 0.5f}, cyui::dp(3), marker);
    cyui::clippedText(draw, {start.x + indent, start.y + cyui::dp(3)}, std::max(0.0f, width - indent - cyui::dp(3)),
                      p.text, title.c_str());
    cyui::clippedText(draw, {start.x + indent, start.y + cyui::dp(3) + line},
                      std::max(0.0f, width - indent - cyui::dp(3)), p.textDim, subtitle.c_str());
    if (ImGui::IsItemHovered() &&
        std::max(ImGui::CalcTextSize(title.c_str()).x, ImGui::CalcTextSize(subtitle.c_str()).x) + indent > width) {
        cyui::tooltip((title + "\n" + subtitle).c_str());
    }
    return pressed;
}

void result_list(const char* id, ReportState& state, const Report* report, ImVec2 size) {
    if (ImGui::BeginChild(id, size, ImGuiChildFlags_Borders)) {
        cyui::sectionTitle(text("Results").c_str());
        if (!report || report->results.empty()) {
            cyui::emptyState(text("No report").c_str(), text("Analysis results will appear here.").c_str(), cyui::icon::document);
        } else {
            const auto filter_hint = text("Filter results");
            cyui::filterBox("##result-filter", state.filter, {.hint = filter_hint.c_str()});
            bool visible = false;
            constexpr std::array groups{"File and provenance", "Pixels and edits", "Data and text", "AI and description"};
            for (int group = 0; group < static_cast<int>(groups.size()); ++group) {
                bool first = true;
                for (std::size_t i = 0; i < report->results.size(); ++i) {
                    const auto& result = report->results[i];
                    if (result_group(result.task) != group) continue;
                    const auto name = analyzer_name(result.analyzer);
                    const auto status = status_label(result.status);
                    const auto hint = task_name(result.task) + "  ·  " + text(status.name);
                    if (!state.filter.matches(name, result.analyzer + " " + hint)) continue;
                    if (first) {
                        cyui::sidebarGroup(text(groups[group]).c_str());
                        first = false;
                    }
                    visible = true;
                    const auto key = std::to_string(i);
                    const cyui::ScopedID scope(key.c_str());
                    if (row("##result", name, hint, state.result == i, cyui::toneColour(status.tone)))
                        choose_result(state, *report, i);
                }
            }
            if (!visible) cyui::textDim("%s", text("No matching results").c_str());
        }
    }
    ImGui::EndChild();
}

void choose_map(ReportState& state, const AnalysisResult& result) {
    if (result.maps.empty()) return;
    cyui::textDim("%s", text("Output map").c_str());
    ImGui::SetNextItemWidth(-1);
    const auto preview = state.map < result.maps.size() ? map_name(result.maps[state.map].name) : text("No map selected");
    if (ImGui::BeginCombo("##output-map", preview.c_str())) {
        for (std::size_t i = 0; i < result.maps.size(); ++i) {
            const auto key = std::to_string(i);
            const cyui::ScopedID scope(key.c_str());
            const auto& map = result.maps[i];
            const auto title = map_name(map.name) + "###map";
            const cyui::ScopedDisabled disabled(!has_samples(map));
            if (ImGui::Selectable(title.c_str(), state.map == i)) state.map = i;
        }
        ImGui::EndCombo();
    }
    if (state.map < result.maps.size()) {
        const auto& map = result.maps[state.map];
        cyui::textFaint("%zu x %zu", map.width, map.height);
    }
}

std::string scored(std::optional<double> score, const char* fallback) {
    if (!score || !std::isfinite(*score)) return text(fallback);
    char value[32];
    std::snprintf(value, sizeof(value), "%.6g", *score);
    return text("Score") + "  " + value;
}

void evidence(ReportState& state, const AnalysisResult& result) {
    if (result.vision && !result.vision->caption.empty()) {
        cyui::sectionTitle(text("Description").c_str());
        wrapped(result.vision->caption);
        cyui::divider();
    }
    if (!result.findings.empty()) {
        cyui::sectionTitle(text("Findings").c_str());
        const cyui::ScopedID scope("findings");
        for (std::size_t i = 0; i < result.findings.size(); ++i) {
            const auto id = std::to_string(i);
            const cyui::ScopedID item(id.c_str());
            const auto& finding = result.findings[i];
            if (row("##finding", finding.id, scored(finding.score, finding.bytes ? "Bytes" : "Evidence"), state.finding == i)) {
                state.finding = state.finding == i ? no_selection : i;
                state.annotation = no_selection;
            }
            if (state.finding == i) {
                wrapped(finding.description);
                if (finding.bytes) {
                    cyui::textMono("%s  @%zu +%zu", text("Bytes").c_str(), finding.bytes->offset, finding.bytes->length);
                }
            }
        }
    }
    if (result.vision && !result.vision->annotations.empty()) {
        cyui::sectionTitle(text("Annotations").c_str());
        const cyui::ScopedID scope("annotations");
        for (std::size_t i = 0; i < result.vision->annotations.size(); ++i) {
            const auto id = std::to_string(i);
            const cyui::ScopedID item(id.c_str());
            const auto& annotation = result.vision->annotations[i];
            if (row("##annotation", annotation.label, scored(annotation.score, "Annotations"), state.annotation == i)) {
                state.annotation = state.annotation == i ? no_selection : i;
                state.finding = no_selection;
            }
        }
    } else if (result.findings.empty()) {
        cyui::textDim("%s", text("No findings for this result.").c_str());
    }
}

void details(const Report& report, const AnalysisResult& result) {
    if (cyui::beginSection(label("Original file").c_str(), false)) {
        if (cyui::beginProperties("##file")) {
            cyui::property(text("Format").c_str());
            wrapped(format_name(report.format));
            cyui::property(text("File size").c_str());
            ImGui::Text("%zu %s", report.byte_size, text("Bytes").c_str());
            cyui::property("SHA-256");
            wrapped(report.sha256);
            cyui::endProperties();
        }
        cyui::endSection();
    }
    if (result.fields.empty()) {
        cyui::textDim("%s", text("No fields for this result.").c_str());
        return;
    }
    if (ImGui::BeginTable("##fields", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
        ImGui::TableSetupColumn(text("Field").c_str(), ImGuiTableColumnFlags_WidthStretch, 0.9f);
        ImGui::TableSetupColumn(text("Value").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.1f);
        ImGui::TableHeadersRow();
        for (const auto& field : result.fields) {
            ImGui::TableNextRow();
            if (ImGui::TableNextColumn()) wrapped(field.name);
            if (ImGui::TableNextColumn()) {
                wrapped(field.value);
                if (field.bytes) cyui::textFaint("@%zu +%zu", field.bytes->offset, field.bytes->length);
            }
        }
        ImGui::EndTable();
    }
}

void result_details(const char* id, ReportState& state, const Report* report, ImVec2 size) {
    if (ImGui::BeginChild(id, size, ImGuiChildFlags_Borders)) {
        const auto selected = selected_report_items(report, state);
        if (!selected.result) {
            cyui::emptyState(text("Select a result").c_str(), text("Analysis results will appear here.").c_str(), cyui::icon::document);
        } else {
            const auto& result = *selected.result;
            const auto status = status_label(result.status);
            cyui::heading(analyzer_name(result.analyzer).c_str(), 3);
            cyui::badge(text(status.name).c_str(), status.tone);
            if (result.diagnostic == "No analyzer is registered for this task." ||
                result.status == Status::unavailable) {
                wrapped(text("This analysis needs a local component. See Settings and analysis availability."));
                if (result.diagnostic != "No analyzer is registered for this task." && !result.diagnostic.empty())
                    wrapped(result.diagnostic);
            } else if (!result.diagnostic.empty()) wrapped(result.diagnostic);
            if (const auto explanation = result_context(result)) {
                if (cyui::beginSection(label("Reading this result").c_str())) {
                    wrapped(text(explanation));
                    cyui::endSection();
                }
            }
            cyui::divider();
            choose_map(state, result);
            if (ImGui::BeginTabBar("##details-tabs")) {
                if (ImGui::BeginTabItem(label("Evidence").c_str())) {
                    evidence(state, result);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(label("Details").c_str())) {
                    details(*report, result);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        }
    }
    ImGui::EndChild();
}

ImVec2 fill_size(ImVec2 requested) {
    const auto available = ImGui::GetContentRegionAvail();
    if (requested.x <= 0) requested.x = std::max(cyui::dp(1), available.x + requested.x);
    if (requested.y <= 0) requested.y = std::max(cyui::dp(1), available.y + requested.y);
    return requested;
}

bool has_image(const ImageView& image) {
    return (image.pixels && image.pixels->width && image.pixels->height) ||
           (image.texture.width > 0 && image.texture.height > 0);
}

ViewerInput resolve_viewer(const WorkspaceInput& input, const ReportSelection& selection) {
    auto viewer = input.viewer;
    if (selection.map && selection.map != viewer.layer.map) {
        const auto width = viewer.image.pixels ? viewer.image.pixels->width :
            static_cast<std::size_t>(std::max(0, viewer.image.texture.width));
        const auto height = viewer.image.pixels ? viewer.image.pixels->height :
            static_cast<std::size_t>(std::max(0, viewer.image.texture.height));
        viewer.layer = map_view(selection.map, width, height, input.report_revision, selection.result->fields);
    }
    if (selection.result && selection.result->vision) {
        viewer.vision = &*selection.result->vision;
        viewer.annotation = selection.annotation;
        viewer.vision_revision = input.report_revision;
    }
    if (selection.finding) viewer.finding = selection.finding;
    return viewer;
}

void follow_selection(ViewerState& state, const ReportSelection& previous, const ReportSelection& next,
                      const ViewerInput& viewer) {
    if (next.map && next.map != previous.map) {
        if (state.mode != ViewMode::overlay) {
            state.mode = viewer.layer.placement ? ViewMode::overlay : ViewMode::map;
        }
    }
    if ((next.finding && next.finding != previous.finding && next.finding->region) ||
        (next.annotation != no_selection && (next.result != previous.result || next.annotation != previous.annotation))) {
        state.mode = ViewMode::original;
        state.annotations_visible = true;
        state.fit();
    }
}

void action_row(WorkspaceActions& actions, WorkspaceState& state, const WorkspaceInput& input) {
    const cyui::ScopedDisabled blocked(!input.actions_enabled);
    const auto availability = [&](Task task) -> const TaskAvailability* {
        const auto found = std::ranges::find(input.availability, task, &TaskAvailability::task);
        return found == input.availability.end() ? nullptr : &*found;
    };
    const auto enabled = [&](std::size_t i) {
        const auto* status = availability(task_entries[i].task);
        return state.tasks[i] && (!status || status->available);
    };
    const auto right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    bool first = true;
    const auto next = [&](const std::string& caption) {
        if (!first && ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + cyui::buttonWidth(caption.c_str()) < right) {
            ImGui::SameLine();
        }
        first = false;
    };
    if (input.show_file_actions) {
        next(text("Open image"));
        actions.open_image = cyui::button(label("Open image").c_str());
        next(text("Open reference"));
        actions.open_reference = cyui::button(label("Open reference").c_str());
        if (has_image(input.viewer.reference)) {
            next(text("Remove reference"));
            actions.clear_reference = cyui::iconButton(cyui::icon::close, text("Remove reference").c_str());
        }
    }
    {
        next(text("Analyze"));
        bool any_task = false;
        for (std::size_t i = 0; i < task_entries.size(); ++i) any_task |= enabled(i);
        const cyui::ScopedDisabled disabled(!input.can_analyze || input.running || !any_task);
        if (cyui::primaryButton(label("Analyze").c_str())) {
            actions.analyze.emplace();
            for (std::size_t i = 0; i < task_entries.size(); ++i) {
                if (enabled(i)) actions.analyze->push_back(task_entries[i].task);
            }
        }
    }
    next(text("Analysis tasks"));
    if (cyui::button(label("Analysis tasks").c_str())) ImGui::OpenPopup("##analysis-tasks");
    if (ImGui::BeginPopup("##analysis-tasks")) {
        for (std::size_t i = 0; i < task_entries.size(); ++i) {
            const auto* status = availability(task_entries[i].task);
            const cyui::ScopedDisabled disabled(status && !status->available);
            ImGui::Checkbox(label(task_entries[i].caption).c_str(), &state.tasks[i]);
            if (status && !status->available && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                cyui::tooltip(status->reason.c_str());
        }
        if (input.show_settings && cyui::button(label("Settings and availability").c_str())) {
            actions.open_settings = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    next(text("Export report"));
    {
        const cyui::ScopedDisabled disabled(!input.report);
        actions.export_report = cyui::button(label("Export report").c_str());
    }
    if (input.show_settings) {
        next(text("Settings"));
        actions.open_settings |= cyui::button(label("Settings").c_str());
    }
}

void draw_origin(WorkspaceState& workspace, const WorkspaceInput& input, WorkspaceActions& actions) {
    if (workspace.origin_report != input.report || workspace.origin_revision != input.report_revision) {
        workspace.origin_report = input.report;
        workspace.origin_revision = input.report_revision;
        workspace.origin = summarize_origin(*input.report);
    }
    const auto& origin = workspace.origin;
    const char* title = "AI origin undetermined";
    auto tone = cyui::Tone::neutral;
    switch (origin.verdict) {
    case OriginVerdict::declared_generation: title = "AI generation declared by C2PA"; tone = cyui::Tone::info; break;
    case OriginVerdict::declared_ai_edit: title = "AI-assisted editing declared by C2PA"; tone = cyui::Tone::info; break;
    case OriginVerdict::synthetic_indicators: title = "Model indicates possible AI generation"; tone = cyui::Tone::warning; break;
    case OriginVerdict::mixed_indicators: title = "AI detectors disagree"; tone = cyui::Tone::warning; break;
    default: break;
    }
    constexpr std::array credential_text{"C2PA not checked", "No embedded C2PA credential", "Unverified C2PA credential",
        "Invalid C2PA credential", "Valid C2PA credential, untrusted signer", "Trusted C2PA credential"};
    const auto credential = text(credential_text[static_cast<std::size_t>(origin.credential)]);
    cyui::callout(tone, text(title).c_str());
    std::string explanation = credential;
    if (!origin.issuer.empty()) explanation += " · " + origin.issuer;
    if (origin.classifier_scores.empty()) explanation += " · " + text("No AI classifier result");
    else {
        explanation += " · " + text("Raw model scores");
        for (const auto& [name, score] : origin.classifier_scores) {
            char number[24]{};
            std::snprintf(number, sizeof number, "%.2f", score);
            explanation += " · " + name + " " + number;
        }
    }
    wrapped(explanation);
    if (input.show_settings && origin.classifier_scores.empty() && !input.running) {
        if (cyui::ghostButton(label("Configure AI detection").c_str())) actions.open_settings = true;
    }
}

} // namespace

std::string analyzer_label(std::string_view id) { return analyzer_name(id); }

ReportSelection selected_report_items(const Report* report, const ReportState& state) noexcept {
    ReportSelection result;
    if (!report || state.result >= report->results.size()) return result;
    result.result = &report->results[state.result];
    if (state.map < result.result->maps.size() && has_samples(result.result->maps[state.map])) result.map = &result.result->maps[state.map];
    if (state.finding < result.result->findings.size()) result.finding = &result.result->findings[state.finding];
    if (result.result->vision && state.annotation < result.result->vision->annotations.size()) result.annotation = state.annotation;
    return result;
}

void draw_report_browser(const char* id, ReportState& state, const Report* report, std::uint64_t revision, ImVec2 size) {
    refresh_report(state, report, revision);
    size = fill_size(size);
    const cyui::ScopedID scope(id);
    if (size.x >= cyui::dp(530)) {
        const auto left = std::min(cyui::dp(250), size.x * 0.42f);
        result_list("##results", state, report, {left, size.y});
        ImGui::SameLine();
        result_details("##details", state, report, {std::max(cyui::dp(1), size.x - left - ImGui::GetStyle().ItemSpacing.x), size.y});
    } else if (ImGui::BeginTabBar("##report")) {
        if (ImGui::BeginTabItem(label("Results").c_str())) {
            result_list("##results", state, report, {size.x, fill_size({}).y});
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(label("Details").c_str())) {
            result_details("##details", state, report, {size.x, fill_size({}).y});
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

WorkspaceActions draw_workspace(const char* id, WorkspaceState& state, const WorkspaceInput& input, ImVec2 size) {
    WorkspaceActions actions;
    refresh_report(state.report, input.report, input.report_revision);
    if (ImGui::BeginChild(id, size)) {
        auto shown = selected_report_items(input.report, state.report);
        const auto filename = std::string(input.viewer.image.name);
        cyui::panelHeader(text(input.show_origin ? "Image forensics" : "Tool result").c_str(),
                          filename.empty() ? nullptr : filename.c_str());
        if (input.show_actions) action_row(actions, state, input);
        if (input.report && input.show_origin) draw_origin(state, input, actions);
        if (input.running) {
            const auto progress = std::isfinite(input.progress) ? std::clamp(input.progress, -1.0f, 1.0f) : -1.0f;
            cyui::progressBar(progress, {-1, 0}, text("Analysis running").c_str(), cyui::Tone::accent);
        }
        if (!input.error.empty()) cyui::callout(cyui::Tone::error, std::string(input.error).c_str());
        cyui::divider();

        const auto draw_active_viewer = [&](ImVec2 view_size) {
            const auto selection = selected_report_items(input.report, state.report);
            const auto viewer = resolve_viewer(input, selection);
            follow_selection(state.viewer, shown, selection, viewer);
            shown = selection;
            actions.hit = draw_viewer("##viewer", state.viewer, viewer, view_size);
        };

        const auto room = fill_size({});
        if (room.x >= cyui::dp(input.show_result_list ? 900.0f : 660.0f)) {
            const auto left = input.show_result_list ? cyui::dp(213) : 0.0f;
            const auto right = cyui::dp(302);
            const auto gap = ImGui::GetStyle().ItemSpacing.x;
            if (input.show_result_list) {
                result_list("##results", state.report, input.report, {left, room.y});
                ImGui::SameLine();
            }
            draw_active_viewer({room.x - left - right - gap * (input.show_result_list ? 2 : 1), room.y});
            ImGui::SameLine();
            result_details("##detail", state.report, input.report, {right, room.y});
        } else if (ImGui::BeginTabBar("##workspace-tabs")) {
            if (ImGui::BeginTabItem(label("Viewer").c_str())) {
                draw_active_viewer({});
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(label("Results").c_str())) {
                if (input.show_result_list)
                    draw_report_browser("##report", state.report, input.report, input.report_revision);
                else result_details("##details", state.report, input.report, fill_size({}));
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        const auto after = selected_report_items(input.report, state.report);
        follow_selection(state.viewer, shown, after, resolve_viewer(input, after));
    }
    ImGui::EndChild();
    return actions;
}

} // namespace cyimagelab::ui
