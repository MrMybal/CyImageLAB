#include <cyimagelab/ui/workspace.hpp>

#include "strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace cyimagelab::ui {
namespace {

using detail::label;
using detail::text;

constexpr std::array<TaskInfo, task_count> task_entries{
    TaskInfo{Task::metadata, "Metadata", "File blocks, EXIF and embedded fields."},
    TaskInfo{Task::provenance, "Provenance", "C2PA content credentials and their signature."},
    TaskInfo{Task::manipulation, "Manipulation", "Pixel maps that can reveal local edits."},
    TaskInfo{Task::camera, "Camera", "Comparison with a reference camera fingerprint."},
    TaskInfo{Task::synthetic, "Synthetic image", "Detectors trained on AI-generated images."},
    TaskInfo{Task::hidden_data, "Hidden data", "Bit planes and payloads hidden in the pixels."},
    TaskInfo{Task::barcode, "Barcodes", "Decode barcodes and QR codes."},
    TaskInfo{Task::ocr, "OCR", "Read the text visible in the image."},
    TaskInfo{Task::vision, "Image description", "Describe the scene and locate objects with a local model."},
    TaskInfo{Task::forensic, "Forensic signals", "Compression, sensor and geometry measurements."}
};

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
        Pair{"zxing", "ZXing · Barcodes"},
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
    using Pair = std::pair<std::string_view, const char*>;
    static constexpr std::array names{
        Pair{"noise-residual", "Noise residual"}, Pair{"gpu-noise-residual", "Noise residual"},
        Pair{"jpeg-error-levels", "JPEG error levels"}, Pair{"gpu-jpeg-error-levels", "JPEG error levels"},
        Pair{"reference-difference", "Reference difference"}, Pair{"gpu-reference-difference", "Reference difference"},
        Pair{"bit-plane", "Bit plane"}, Pair{"frequency-log-power", "Frequency spectrum"},
        Pair{"fft-log-magnitude", "Frequency spectrum"}, Pair{"jpeg-best-quality", "Best JPEG quality"},
        Pair{"jpeg-error-spread", "JPEG error spread"},
        Pair{"jpeg-aligned-double-compression", "Aligned double compression"},
        Pair{"jpeg-shifted-grid-support", "Shifted JPEG grid"},
        Pair{"aligned-luminance-difference", "Aligned luminance difference"},
        Pair{"aligned-channel-difference", "Aligned color difference"},
        Pair{"aligned-reference-luminance", "Aligned reference"}, Pair{"aligned-overlap", "Registration overlap"},
        Pair{"aligned-noise-correlation", "Aligned noise correlation"},
        Pair{"catnet-manipulation-score", "CAT-Net manipulation score"},
        Pair{"wam-detection-score", "Watermark detection"}, Pair{"wam-message-labels", "Watermark messages"},
        Pair{"safire-source-partition", "Source partition"}, Pair{"safire-relative-score", "Source score"},
        Pair{"embedded-preview-difference", "Embedded preview difference"},
        Pair{"chromatic-support", "Chromatic support"}, Pair{"chromatic-model-residual", "Chromatic residual"},
        Pair{"chromatic-red-shift-x", "Red shift (X)"}, Pair{"chromatic-red-shift-y", "Red shift (Y)"},
        Pair{"chromatic-blue-shift-x", "Blue shift (X)"}, Pair{"chromatic-blue-shift-y", "Blue shift (Y)"},
        Pair{"cfa-sample-support", "CFA support"}, Pair{"cfa-green-phase", "CFA green phase"},
        Pair{"gpu-tile-luminance-mean", "Tile mean"}, Pair{"gpu-tile-luminance-variance", "Tile variance"},
        Pair{"gpu-tile-luminance-minimum", "Tile minimum"}, Pair{"gpu-tile-luminance-maximum", "Tile maximum"},
        Pair{"model-mask", "Model mask"}, Pair{"dctr-diagonal-lda", "DCTR projection"}
    };
    for (const auto& [key, caption] : names) if (key == id) return text(caption);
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

// Returns true when the report changed and the previous selection was dropped.
bool refresh_report(ReportState& state, const Report* report, std::uint64_t revision) {
    bool reset = false;
    if (state.previous != report || state.revision != revision) {
        state.previous = report;
        state.revision = revision;
        state.result = state.map = state.finding = state.annotation = no_selection;
        reset = true;
    }
    if (!report || report->results.empty() || state.result < report->results.size()) return reset;
    const auto found = std::ranges::find_if(report->results, [](const AnalysisResult& item) {
        return item.status == Status::completed && (item.vision || default_map(item) != no_selection);
    });
    choose_result(state, *report, found == report->results.end() ? 0 : static_cast<std::size_t>(found - report->results.begin()));
    return reset;
}

void wrapped(std::string_view value) {
    if (value.empty()) return;
    ImGui::PushTextWrapPos();
    ImGui::TextUnformatted(value.data(), value.data() + value.size());
    ImGui::PopTextWrapPos();
}

std::string number(double value, const char* format = "%.3g") {
    char buffer[32]{};
    std::snprintf(buffer, sizeof buffer, format, value);
    return buffer;
}

// A two-line selectable row: a status dot, a title, a dimmed subtitle and an optional right-aligned note.
bool row(const char* id, const std::string& title, const std::string& subtitle, bool active, ImU32 marker = 0,
         const std::string& note = {}) {
    const auto start = ImGui::GetCursorScreenPos();
    const auto line = ImGui::GetTextLineHeight();
    const auto width = ImGui::GetContentRegionAvail().x;
    const auto pressed = ImGui::Selectable(id, active, ImGuiSelectableFlags_None, {0, line * 2 + cyui::dp(8)});
    auto* draw = ImGui::GetWindowDrawList();
    const auto& p = cyui::palette();
    const auto indent = cyui::dp(marker ? 20.0f : 8.0f);
    if (marker) draw->AddCircleFilled({start.x + cyui::dp(9), start.y + cyui::dp(4) + line * 0.5f}, cyui::dp(3.5f), marker);
    const auto note_width = note.empty() ? 0.0f : ImGui::CalcTextSize(note.c_str()).x + cyui::dp(8);
    const auto room = std::max(0.0f, width - indent - cyui::dp(4) - note_width);
    cyui::clippedText(draw, {start.x + indent, start.y + cyui::dp(4)}, room, p.text, title.c_str());
    cyui::clippedText(draw, {start.x + indent, start.y + cyui::dp(4) + line},
                      std::max(0.0f, width - indent - cyui::dp(4)), p.textDim, subtitle.c_str());
    if (!note.empty()) {
        draw->AddText({start.x + width - note_width + cyui::dp(2), start.y + cyui::dp(4)}, p.textDim, note.c_str());
    }
    if (ImGui::IsItemHovered() &&
        std::max(ImGui::CalcTextSize(title.c_str()).x + note_width, ImGui::CalcTextSize(subtitle.c_str()).x) + indent > width) {
        cyui::tooltip((title + "\n" + subtitle).c_str());
    }
    return pressed;
}

// A vertical handle between two panels. `width` grows when dragged towards `grow_right`.
void splitter(const char* id, float& width, float minimum, float maximum, float height, bool grow_right) {
    const auto thickness = cyui::dp(7);
    const auto start = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, {thickness, std::max(1.0f, height)});
    const auto hovered = ImGui::IsItemHovered();
    const auto active = ImGui::IsItemActive();
    if (hovered || active) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (active) {
        const auto delta = ImGui::GetIO().MouseDelta.x;
        width = std::clamp(width + (grow_right ? delta : -delta), minimum, std::max(minimum, maximum));
    }
    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) width = 0; // Restore the default.
    const auto& p = cyui::palette();
    const auto x = start.x + thickness * 0.5f;
    ImGui::GetWindowDrawList()->AddLine({x, start.y + cyui::dp(4)}, {x, start.y + height - cyui::dp(4)},
                                        active ? p.accent : hovered ? p.lineStrong : 0, cyui::dp(active ? 2.0f : 1.0f));
    if (hovered) cyui::tooltip(text("Drag to resize. Double click restores the width.").c_str());
}

bool result_list(const char* id, ReportState& state, const Report* report, ImVec2 size, bool can_analyze) {
    bool analyze = false;
    if (ImGui::BeginChild(id, size, ImGuiChildFlags_Borders)) {
        cyui::sectionTitle(text("Results").c_str());
        if (report && !report->results.empty()) {
            ImGui::SameLine();
            cyui::badge(std::to_string(report->results.size()).c_str());
        }
        if (!report || report->results.empty()) {
            cyui::emptyState(text("No report yet").c_str(), text("Run an analysis to list its results.").c_str(),
                             cyui::icon::document);
            if (can_analyze) {
                const auto caption = label("Analyze");
                const auto width = cyui::buttonWidth(caption.c_str());
                ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetContentRegionAvail().x - width) * 0.5f));
                analyze = cyui::primaryButton(caption.c_str());
            }
        } else {
            std::array<std::size_t, 5> counts{};
            for (const auto& result : report->results) ++counts[static_cast<std::size_t>(result.status)];
            constexpr std::array shown{Status::completed, Status::inconclusive, Status::failed, Status::unavailable};
            bool first = true;
            for (const auto status : shown) {
                auto count = counts[static_cast<std::size_t>(status)];
                if (status == Status::unavailable) count += counts[static_cast<std::size_t>(Status::unsupported)];
                if (!count) continue;
                if (!first) ImGui::SameLine(0, cyui::dp(10));
                first = false;
                cyui::statusDot(cyui::toneColour(status_tone(status)), status_label(status).c_str());
                ImGui::SameLine(0, cyui::dp(4));
                cyui::textDim("%zu", count);
                if (ImGui::IsItemHovered()) cyui::tooltip(status_label(status).c_str());
            }
            const auto filter_hint = text("Filter results");
            cyui::filterBox("##result-filter", state.filter, {.hint = filter_hint.c_str(), .shortcut = false});
            bool visible = false;
            constexpr std::array groups{"File and provenance", "Pixels and edits", "Data and text", "AI and description"};
            for (int group = 0; group < static_cast<int>(groups.size()); ++group) {
                bool header = false;
                for (std::size_t i = 0; i < report->results.size(); ++i) {
                    const auto& result = report->results[i];
                    if (result_group(result.task) != group) continue;
                    const auto name = analyzer_name(result.analyzer);
                    std::string hint = task_label(result.task) + "  ·  " + status_label(result.status);
                    if (!state.filter.matches(name, result.analyzer + " " + hint)) continue;
                    if (!header) {
                        cyui::space(4);
                        cyui::overline(text(groups[group]).c_str(), cyui::palette().textFaint);
                        header = true;
                    }
                    visible = true;
                    std::string note;
                    if (!result.findings.empty()) note = std::to_string(result.findings.size());
                    if (!result.maps.empty()) hint += "  ·  " + std::to_string(result.maps.size()) + " " + text("maps");
                    const cyui::ScopedID scope(static_cast<int>(i));
                    if (row("##result", name, hint, state.result == i, cyui::toneColour(status_tone(result.status)), note))
                        choose_result(state, *report, i);
                    if (!note.empty() && ImGui::IsItemHovered())
                        cyui::tooltip((note + " " + text("findings")).c_str());
                }
            }
            if (!visible) cyui::textDim("%s", text("No matching results").c_str());
        }
    }
    ImGui::EndChild();
    return analyze;
}

void choose_map(ReportState& state, const AnalysisResult& result) {
    std::size_t usable = 0;
    for (const auto& map : result.maps) usable += has_samples(map);
    if (!usable) return;
    cyui::sectionTitle((text("Maps") + " (" + std::to_string(result.maps.size()) + ")").c_str());
    if (result.maps.size() <= 8) {
        for (std::size_t i = 0; i < result.maps.size(); ++i) {
            const auto& map = result.maps[i];
            const cyui::ScopedID scope(static_cast<int>(i));
            const cyui::ScopedDisabled disabled(!has_samples(map));
            const auto start = ImGui::GetCursorScreenPos();
            const auto width = ImGui::GetContentRegionAvail().x;
            if (ImGui::Selectable("##map", state.map == i)) state.map = i;
            const auto dims = std::to_string(map.width) + " x " + std::to_string(map.height);
            const auto dims_width = ImGui::CalcTextSize(dims.c_str()).x;
            auto* draw = ImGui::GetWindowDrawList();
            const auto& p = cyui::palette();
            cyui::clippedText(draw, {start.x + cyui::dp(6), start.y}, std::max(0.0f, width - dims_width - cyui::dp(16)),
                              state.map == i ? p.text : p.textDim, map_name(map.name).c_str());
            draw->AddText({start.x + width - dims_width - cyui::dp(4), start.y}, p.textFaint, dims.c_str());
            if (ImGui::IsItemHovered()) cyui::tooltip(map.name.c_str());
        }
    } else {
        ImGui::SetNextItemWidth(-1);
        const auto preview = state.map < result.maps.size() ? map_name(result.maps[state.map].name) : text("No map selected");
        if (ImGui::BeginCombo("##output-map", preview.c_str())) {
            for (std::size_t i = 0; i < result.maps.size(); ++i) {
                const cyui::ScopedID scope(static_cast<int>(i));
                const auto& map = result.maps[i];
                const auto title = map_name(map.name) + "###map";
                const cyui::ScopedDisabled disabled(!has_samples(map));
                if (ImGui::Selectable(title.c_str(), state.map == i)) state.map = i;
            }
            ImGui::EndCombo();
        }
    }
    cyui::space(4);
}

std::string scored(std::optional<double> score) {
    if (!score || !std::isfinite(*score)) return {};
    return number(*score);
}

std::string pretty_id(std::string_view id) {
    std::string result(id);
    std::ranges::replace(result, '-', ' ');
    std::ranges::replace(result, '_', ' ');
    if (!result.empty() && result.front() >= 'a' && result.front() <= 'z') result.front() = static_cast<char>(result.front() - 32);
    return result;
}

void evidence(ReportState& state, const AnalysisResult& result) {
    if (result.vision && !result.vision->caption.empty()) {
        cyui::sectionTitle(text("Description").c_str());
        wrapped(result.vision->caption);
        cyui::divider();
    }
    if (!result.findings.empty()) {
        const cyui::ScopedID scope("findings");
        for (std::size_t i = 0; i < result.findings.size(); ++i) {
            const cyui::ScopedID item(static_cast<int>(i));
            const auto& finding = result.findings[i];
            std::string subtitle = finding.region ? text("Located in the image") : finding.bytes ? text("Located in the file") : text("Evidence");
            if (finding.region) subtitle += "  ·  " + std::to_string(finding.region->x) + ", " + std::to_string(finding.region->y);
            if (finding.bytes) subtitle += "  ·  @" + std::to_string(finding.bytes->offset);
            const auto marker = finding.region ? cyui::palette().warning : finding.bytes ? cyui::palette().info : cyui::palette().textFaint;
            if (row("##finding", pretty_id(finding.id), subtitle, state.finding == i, marker, scored(finding.score))) {
                state.finding = state.finding == i ? no_selection : i;
                state.annotation = no_selection;
            }
            if (state.finding == i) {
                ImGui::Indent(cyui::dp(8));
                wrapped(finding.description);
                if (finding.bytes) {
                    cyui::textMono("%s  @%zu  +%zu", text("Bytes").c_str(), finding.bytes->offset, finding.bytes->length);
                }
                if (finding.region) {
                    cyui::textMono("x %zu  y %zu  %zu x %zu", finding.region->x, finding.region->y,
                                   finding.region->width, finding.region->height);
                }
                ImGui::Unindent(cyui::dp(8));
                cyui::space(4);
            }
        }
    }
    if (result.vision && !result.vision->annotations.empty()) {
        cyui::sectionTitle((text("Annotations") + " (" + std::to_string(result.vision->annotations.size()) + ")").c_str());
        const cyui::ScopedID scope("annotations");
        for (std::size_t i = 0; i < result.vision->annotations.size(); ++i) {
            const cyui::ScopedID item(static_cast<int>(i));
            const auto& annotation = result.vision->annotations[i];
            std::string subtitle = annotation.region ? text("Box") : annotation.mask ? text("Mask") :
                annotation.point ? text("Point") : text("Label");
            if (row("##annotation", annotation.label, subtitle, state.annotation == i, cyui::palette().info,
                    scored(annotation.score))) {
                state.annotation = state.annotation == i ? no_selection : i;
                state.finding = no_selection;
            }
        }
    } else if (result.findings.empty()) {
        cyui::textDim("%s", text("No findings for this result.").c_str());
        if (!result.maps.empty()) cyui::textFaint("%s", text("Inspect its maps in the viewer.").c_str());
    }
}

void fields_table(ReportState& state, const AnalysisResult& result) {
    if (result.fields.empty()) {
        cyui::textDim("%s", text("No fields for this result.").c_str());
        return;
    }
    if (result.fields.size() > 8) {
        const auto hint = text("Filter fields");
        cyui::filterBox("##field-filter", state.field_filter, {.hint = hint.c_str(), .shortcut = false});
    }
    if (ImGui::BeginTable("##fields", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Resizable)) {
        ImGui::TableSetupColumn(text("Field").c_str(), ImGuiTableColumnFlags_WidthStretch, 0.9f);
        ImGui::TableSetupColumn(text("Value").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.1f);
        ImGui::TableHeadersRow();
        int shown = 0;
        for (const auto& field : result.fields) {
            if (!state.field_filter.matches(field.name, field.value)) continue;
            ImGui::TableNextRow();
            const cyui::ScopedID scope(shown);
            if (ImGui::TableNextColumn()) {
                ImGui::Selectable(field.name.c_str(), false,
                                  ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap);
                if (ImGui::BeginPopupContextItem("##field-copy")) {
                    if (ImGui::MenuItem(label("Copy value").c_str())) ImGui::SetClipboardText(field.value.c_str());
                    if (ImGui::MenuItem(label("Copy field and value").c_str()))
                        ImGui::SetClipboardText((field.name + "	" + field.value).c_str());
                    ImGui::EndPopup();
                }
            }
            if (ImGui::TableNextColumn()) {
                wrapped(field.value);
                if (field.bytes) cyui::textFaint("@%zu  +%zu", field.bytes->offset, field.bytes->length);
            }
            ++shown;
        }
        ImGui::EndTable();
        if (!shown) cyui::textDim("%s", text("No matching fields").c_str());
    }
    cyui::textFaint("%s", text("Right click a row to copy its value.").c_str());
}

void file_details(const Report& report) {
    if (cyui::beginProperties("##file")) {
        cyui::property(text("Name").c_str());
        wrapped(report.name);
        cyui::property(text("Format").c_str());
        wrapped(format_name(report.format));
        cyui::property(text("File size").c_str());
        ImGui::Text("%s  (%zu %s)", format_bytes(report.byte_size).c_str(), report.byte_size, text("bytes").c_str());
        cyui::property("SHA-256");
        {
            const cyui::ScopedFont mono(cyui::monoFont(), 0.92f);
            wrapped(report.sha256);
        }
        if (cyui::ghostButton(label("Copy").c_str())) ImGui::SetClipboardText(report.sha256.c_str());
        cyui::endProperties();
    }
}

cyui::Tone diagnostic_tone(Status status) {
    switch (status) {
    case Status::failed: return cyui::Tone::error;
    case Status::inconclusive: return cyui::Tone::warning;
    case Status::completed: return cyui::Tone::info;
    default: return cyui::Tone::neutral;
    }
}

void result_details(const char* id, ReportState& state, const Report* report, ImVec2 size,
                    std::string_view empty_message = {}) {
    if (ImGui::BeginChild(id, size, ImGuiChildFlags_Borders)) {
        const auto selected = selected_report_items(report, state);
        if (!selected.result) {
            if (empty_message.empty()) {
                cyui::emptyState(text("Select a result").c_str(), text("Its findings, fields and maps appear here.").c_str(),
                                 cyui::icon::info);
            } else {
                cyui::emptyState(text("No result yet").c_str(), std::string(empty_message).c_str(), cyui::icon::info);
            }
        } else {
            const auto& result = *selected.result;
            cyui::heading(analyzer_name(result.analyzer).c_str(), 3);
            cyui::badge(status_label(result.status).c_str(), status_tone(result.status));
            ImGui::SameLine();
            cyui::badge(task_label(result.task).c_str());
            if (ImGui::IsItemHovered()) cyui::tooltip(task_description(result.task).c_str());
            cyui::space(4);
            if (result.diagnostic == "No analyzer is registered for this task." || result.status == Status::unavailable) {
                cyui::callout(cyui::Tone::neutral,
                              text("This analysis needs a local component. See Settings and analysis availability.").c_str());
                if (result.diagnostic != "No analyzer is registered for this task." && !result.diagnostic.empty())
                    wrapped(result.diagnostic);
            } else if (!result.diagnostic.empty()) {
                cyui::callout(diagnostic_tone(result.status), result.diagnostic.c_str());
            }
            if (const auto explanation = result_context(result)) {
                if (cyui::beginSection(label("Reading this result").c_str())) {
                    const cyui::ScopedColor colour(ImGuiCol_Text, cyui::palette().textDim);
                    wrapped(text(explanation));
                    cyui::endSection();
                }
            }
            choose_map(state, result);
            if (ImGui::BeginTabBar("##details-tabs")) {
                const auto findings = result.findings.size() + (result.vision ? result.vision->annotations.size() : 0);
                const auto evidence_title = text("Evidence") + (findings ? " (" + std::to_string(findings) + ")" : "") + "###evidence";
                const auto fields_title = text("Fields") + (result.fields.empty() ? "" : " (" + std::to_string(result.fields.size()) + ")") + "###fields";
                const auto focus = std::exchange(state.focus_findings, false);
                if (ImGui::BeginTabItem(evidence_title.c_str(), nullptr, focus ? ImGuiTabItemFlags_SetSelected : 0)) {
                    evidence(state, result);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(fields_title.c_str())) {
                    fields_table(state, result);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem(label("File").c_str())) {
                    file_details(*report);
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
    if (selection.result) viewer.findings = selection.result->findings;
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
        actions.open_image = cyui::iconTextButton(cyui::icon::openFile, label("Open image").c_str());
        next(text("Open reference"));
        actions.open_reference = cyui::iconTextButton(cyui::icon::add, label("Open reference").c_str());
        if (has_image(input.viewer.reference)) {
            next(text("Remove reference"));
            actions.clear_reference = cyui::iconButton(cyui::icon::close, text("Remove reference").c_str());
        }
    }
    const auto tasks = selected_tasks(state.tasks, input.availability);
    {
        next(text("Analyze"));
        const cyui::ScopedDisabled disabled(!input.can_analyze || input.running || tasks.empty());
        if (cyui::primaryButton(label("Analyze").c_str())) actions.analyze = tasks;
    }
    const auto chooser = text("Analysis tasks") + " (" + std::to_string(tasks.size()) + ")###tasks";
    next(chooser);
    if (cyui::button(chooser.c_str())) ImGui::OpenPopup("##analysis-tasks");
    if (ImGui::BeginPopup("##analysis-tasks")) {
        (void)draw_task_selection(state.tasks, input.availability);
        if (input.show_settings) {
            cyui::divider();
            if (cyui::ghostButton(label("Settings and availability").c_str())) {
                actions.open_settings = true;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    next(text("Export report"));
    {
        const cyui::ScopedDisabled disabled(!input.report);
        actions.export_report = cyui::iconTextButton(cyui::icon::exportFile, label("Export report").c_str());
    }
    if (input.show_settings) {
        next(text("Settings"));
        actions.open_settings |= cyui::iconButton(cyui::icon::settings, text("Settings").c_str());
    }
}

} // namespace

// ---- Shared vocabulary ---------------------------------------------------------------------------

std::span<const TaskInfo> task_catalog() noexcept { return task_entries; }

std::string task_label(Task task) {
    const auto found = std::ranges::find(task_entries, task, &TaskInfo::task);
    return text(found == task_entries.end() ? "Results" : found->caption);
}

std::string task_description(Task task) {
    const auto found = std::ranges::find(task_entries, task, &TaskInfo::task);
    return found == task_entries.end() ? std::string{} : text(found->description);
}

std::string status_label(Status status) {
    switch (status) {
    case Status::completed: return text("Completed");
    case Status::unavailable: return text("Unavailable");
    case Status::unsupported: return text("Unsupported");
    case Status::inconclusive: return text("Inconclusive");
    case Status::failed: return text("Failed");
    }
    return text("Unavailable");
}

cyui::Tone status_tone(Status status) {
    switch (status) {
    case Status::completed: return cyui::Tone::success;
    case Status::inconclusive: return cyui::Tone::warning;
    case Status::failed: return cyui::Tone::error;
    default: return cyui::Tone::neutral;
    }
}

std::string map_label(std::string_view id) { return map_name(id); }
std::string analyzer_label(std::string_view id) { return analyzer_name(id); }

std::string result_guidance(const AnalysisResult& result) {
    const auto* explanation = result_context(result);
    return explanation ? text(explanation) : std::string{};
}

std::string format_bytes(std::uint64_t bytes) {
    constexpr std::array english{"B", "KB", "MB", "GB"};
    constexpr std::array french{"o", "Ko", "Mo", "Go"};
    const bool fr = cyui::locale() == "fr";
    double value = static_cast<double>(bytes);
    std::size_t unit = 0;
    while (value >= 1024 && unit + 1 < english.size()) {
        value /= 1024;
        ++unit;
    }
    char buffer[48]{};
    if (unit == 0) std::snprintf(buffer, sizeof buffer, "%llu %s", static_cast<unsigned long long>(bytes), fr ? french[0] : english[0]);
    else std::snprintf(buffer, sizeof buffer, value < 10 ? "%.1f %s" : "%.0f %s", value, fr ? french[unit] : english[unit]);
    std::string result = buffer;
    if (fr) std::ranges::replace(result, '.', ',');
    return result;
}

bool draw_task_selection(std::array<bool, task_count>& tasks, std::span<const TaskAvailability> availability) {
    bool changed = false;
    const auto status = [&](Task task) -> const TaskAvailability* {
        const auto found = std::ranges::find(availability, task, &TaskAvailability::task);
        return found == availability.end() ? nullptr : &*found;
    };
    cyui::sectionTitle(text("Analyses to run").c_str());
    if (cyui::ghostButton(label("All").c_str())) {
        tasks.fill(true);
        changed = true;
    }
    ImGui::SameLine(0, cyui::dp(2));
    if (cyui::ghostButton(label("Recommended").c_str())) {
        tasks = {true, true, true, false, true, false, false, false, false, true};
        changed = true;
    }
    if (ImGui::IsItemHovered()) cyui::tooltip(text("Metadata, provenance, manipulation, AI detection and forensic signals.").c_str());
    ImGui::SameLine(0, cyui::dp(2));
    if (cyui::ghostButton(label("None").c_str())) {
        tasks.fill(false);
        changed = true;
    }
    cyui::divider(3);
    const auto width = std::max(cyui::dp(340), ImGui::GetContentRegionAvail().x);
    for (std::size_t i = 0; i < task_entries.size(); ++i) {
        const cyui::ScopedID scope(static_cast<int>(i));
        const auto* state = status(task_entries[i].task);
        const bool ready = !state || state->available;
        {
            const cyui::ScopedDisabled disabled(!ready);
            bool checked = tasks[i] && ready;
            if (ImGui::Checkbox(label(task_entries[i].caption).c_str(), &checked)) {
                tasks[i] = checked;
                changed = true;
            }
        }
        if (!ready) {
            ImGui::SameLine();
            cyui::badge(text("Setup needed").c_str(), cyui::Tone::warning);
            if (ImGui::IsItemHovered() && !state->reason.empty()) cyui::tooltip(state->reason.c_str());
        }
        ImGui::Indent(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width - ImGui::GetFrameHeight());
        cyui::textFaint("%s", text(!ready && !state->reason.empty() ? state->reason.c_str() : task_entries[i].description).c_str());
        ImGui::PopTextWrapPos();
        ImGui::Unindent(ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x);
    }
    return changed;
}

std::vector<Task> selected_tasks(const std::array<bool, task_count>& tasks, std::span<const TaskAvailability> availability) {
    std::vector<Task> result;
    for (std::size_t i = 0; i < task_entries.size(); ++i) {
        if (!tasks[i]) continue;
        const auto found = std::ranges::find(availability, task_entries[i].task, &TaskAvailability::task);
        if (found == availability.end() || found->available) result.push_back(task_entries[i].task);
    }
    return result;
}

void draw_origin_summary(const OriginSummary& origin) {
    const char* title = "AI origin undetermined";
    auto tone = cyui::Tone::neutral;
    switch (origin.verdict) {
    case OriginVerdict::declared_generation: title = "AI generation declared by C2PA"; tone = cyui::Tone::info; break;
    case OriginVerdict::declared_ai_edit: title = "AI-assisted editing declared by C2PA"; tone = cyui::Tone::info; break;
    case OriginVerdict::synthetic_indicators: title = "Model indicates possible AI generation"; tone = cyui::Tone::warning; break;
    case OriginVerdict::mixed_indicators: title = "AI detectors disagree"; tone = cyui::Tone::warning; break;
    default: break;
    }
    cyui::callout(tone, text(title).c_str());
    constexpr std::array credential_text{"C2PA not checked", "No embedded C2PA credential", "Unverified C2PA credential",
        "Invalid C2PA credential", "Valid C2PA credential, untrusted signer", "Trusted C2PA credential"};
    constexpr std::array credential_tone{cyui::Tone::neutral, cyui::Tone::neutral, cyui::Tone::warning,
        cyui::Tone::error, cyui::Tone::info, cyui::Tone::success};
    const auto index = static_cast<std::size_t>(origin.credential);
    if (cyui::beginProperties("##origin", 120)) {
        cyui::property("C2PA");
        cyui::badge(text(credential_text[index]).c_str(), credential_tone[index]);
        if (!origin.issuer.empty()) {
            cyui::property(text("Signer").c_str());
            wrapped(origin.issuer);
        }
        if (origin.classifier_scores.empty()) {
            cyui::property(text("AI detectors").c_str());
            cyui::textDim("%s", text("No AI classifier result").c_str());
        }
        for (const auto& [name, score] : origin.classifier_scores) {
            cyui::property(analyzer_name(name).c_str());
            const auto fraction = std::isfinite(score) ? static_cast<float>(std::clamp(score, 0.0, 1.0)) : 0.0f;
            const auto score_tone = score >= 0.70 ? cyui::Tone::warning : score <= 0.30 ? cyui::Tone::success : cyui::Tone::info;
            cyui::progressBar(fraction, {-1, 0}, number(score, "%.2f").c_str(), score_tone);
        }
        cyui::endProperties();
    }
    if (!origin.classifier_scores.empty())
        cyui::textFaint("%s", text("Raw detector scores, not calibrated probabilities.").c_str());
}

// ---- Report browser --------------------------------------------------------------------------------

ReportSelection selected_report_items(const Report* report, const ReportState& state) noexcept {
    ReportSelection result;
    if (!report || state.result >= report->results.size()) return result;
    result.result = &report->results[state.result];
    if (state.map < result.result->maps.size() && has_samples(result.result->maps[state.map])) result.map = &result.result->maps[state.map];
    if (state.finding < result.result->findings.size()) result.finding = &result.result->findings[state.finding];
    if (result.result->vision && state.annotation < result.result->vision->annotations.size()) result.annotation = state.annotation;
    return result;
}

void select_report_item(ReportState& state, const Report& report, std::uint64_t revision, std::size_t result,
                        std::size_t finding) {
    state.previous = &report;
    state.revision = revision;
    if (result >= report.results.size()) return;
    choose_result(state, report, result);
    if (finding < report.results[result].findings.size()) {
        state.finding = finding;
        state.focus_findings = true;
    }
}

void draw_report_browser(const char* id, ReportState& state, const Report* report, std::uint64_t revision, ImVec2 size) {
    refresh_report(state, report, revision);
    size = fill_size(size);
    const cyui::ScopedID scope(id);
    if (size.x >= cyui::dp(530)) {
        const auto left = std::min(cyui::dp(250), size.x * 0.42f);
        (void)result_list("##results", state, report, {left, size.y}, false);
        ImGui::SameLine();
        result_details("##details", state, report, {std::max(cyui::dp(1), size.x - left - ImGui::GetStyle().ItemSpacing.x), size.y});
    } else if (ImGui::BeginTabBar("##report")) {
        if (ImGui::BeginTabItem(label("Results").c_str())) {
            (void)result_list("##results", state, report, {size.x, fill_size({}).y}, false);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(label("Details").c_str())) {
            result_details("##details", state, report, {size.x, fill_size({}).y});
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

// ---- Workspace -------------------------------------------------------------------------------------

WorkspaceActions draw_workspace(const char* id, WorkspaceState& state, const WorkspaceInput& input, ImVec2 size) {
    WorkspaceActions actions;
    // A new report counts as a fresh selection, so the viewer shows its first map over the image.
    const auto reset = refresh_report(state.report, input.report, input.report_revision);
    if (ImGui::BeginChild(id, size)) {
        auto shown = reset ? ReportSelection{} : selected_report_items(input.report, state.report);
        if (input.show_header) {
            const auto filename = std::string(input.viewer.image.name);
            cyui::panelHeader(text(input.show_origin ? "Image forensics" : "Tool result").c_str(),
                              filename.empty() ? nullptr : filename.c_str());
            if (input.show_actions) action_row(actions, state, input);
            if (input.report && input.show_origin) {
                if (state.origin_report != input.report || state.origin_revision != input.report_revision) {
                    state.origin_report = input.report;
                    state.origin_revision = input.report_revision;
                    state.origin = summarize_origin(*input.report);
                }
                draw_origin_summary(state.origin);
                if (input.show_settings && state.origin.classifier_scores.empty() && !input.running) {
                    if (cyui::ghostButton(label("Configure AI detection").c_str())) actions.open_settings = true;
                }
            }
        }
        if (input.running) {
            const auto progress = std::isfinite(input.progress) ? std::clamp(input.progress, -1.0f, 1.0f) : -1.0f;
            cyui::progressBar(progress, {-1, 0}, text("Analysis running").c_str(), cyui::Tone::accent);
        }
        if (!input.error.empty()) cyui::callout(cyui::Tone::error, std::string(input.error).c_str());
        if (input.show_header) cyui::divider();

        const auto draw_active_viewer = [&](ImVec2 view_size) {
            const auto selection = selected_report_items(input.report, state.report);
            const auto viewer = resolve_viewer(input, selection);
            follow_selection(state.viewer, shown, selection, viewer);
            shown = selection;
            actions.hit = draw_viewer("##viewer", state.viewer, viewer, view_size);
        };

        const auto room = fill_size({});
        const auto list = input.show_result_list;
        if (room.x >= cyui::dp(list ? 860.0f : 620.0f)) {
            const auto gap = cyui::dp(7);
            const auto min_view = cyui::dp(300);
            const auto default_left = cyui::dp(260), default_right = cyui::dp(350);
            auto left = list ? (state.results_width > 0 ? state.results_width : default_left) : 0.0f;
            auto right = state.inspector_width > 0 ? state.inspector_width : default_right;
            const auto sides = room.x - min_view - gap * (list ? 2 : 1);
            if (left + right > sides) {
                const auto scale = sides / (left + right);
                left *= scale;
                right *= scale;
            }
            const cyui::ScopedVar spacing(ImGuiStyleVar_ItemSpacing, ImVec2{0, ImGui::GetStyle().ItemSpacing.y});
            if (list) {
                actions.analyze = result_list("##results", state.report, input.report, {left, room.y},
                                              input.can_analyze && !input.running && input.actions_enabled)
                    ? std::optional{selected_tasks(state.tasks, input.availability)} : std::nullopt;
                if (actions.analyze && actions.analyze->empty()) actions.analyze.reset();
                ImGui::SameLine();
                auto width = left;
                splitter("##split-left", width, cyui::dp(180), sides - cyui::dp(240), room.y, true);
                if (width != left) state.results_width = width;
                ImGui::SameLine();
            }
            draw_active_viewer({std::max(cyui::dp(1), room.x - left - right - gap * (list ? 2 : 1)), room.y});
            ImGui::SameLine();
            auto width = right;
            splitter("##split-right", width, cyui::dp(240), sides - left, room.y, false);
            if (width != right) state.inspector_width = width;
            ImGui::SameLine();
            result_details("##detail", state.report, input.report, {right, room.y}, input.empty_message);
        } else if (ImGui::BeginTabBar("##workspace-tabs")) {
            if (ImGui::BeginTabItem(label("Viewer").c_str())) {
                draw_active_viewer({});
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(label("Results").c_str())) {
                if (input.show_result_list)
                    draw_report_browser("##report", state.report, input.report, input.report_revision);
                else result_details("##details", state.report, input.report, fill_size({}), input.empty_message);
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
