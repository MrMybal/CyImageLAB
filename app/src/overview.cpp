#include "overview.hpp"

#include "structure_view.hpp"

#include <cyui/Core.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>

namespace cyimagelab::app {
namespace {
namespace fs = std::filesystem;

std::string tr(const char* value) { return cyui::tr((std::string("overview.") + value).c_str(), value); }
std::string label(const char* value) { return cyui::trLabel((std::string("overview.") + value).c_str(), value); }

void wrapped_dim(const std::string& value) {
    const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
    ImGui::PushTextWrapPos();
    ImGui::TextUnformatted(value.c_str());
    ImGui::PopTextWrapPos();
}

// Puts buttons on one line while they fit, then wraps.
class Flow {
public:
    Flow() : right_(ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x) {}
    void next(float width) {
        if (!first_ && ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width < right_) ImGui::SameLine();
        first_ = false;
    }
private:
    float right_;
    bool first_ = true;
};

std::string sample_type(const Pixels& pixels) {
    return std::visit([](const auto& data) -> std::string {
        using Value = typename std::decay_t<decltype(data)>::value_type;
        if constexpr (std::is_same_v<Value, std::uint8_t>) return "8 bits";
        else if constexpr (std::is_same_v<Value, std::uint16_t>) return "16 bits";
        else return tr("floating point");
    }, pixels.samples);
}

std::string channels(const Pixels& pixels) {
    std::string result;
    for (std::size_t i = 0; i < pixels.channels; ++i) {
        if (!result.empty()) result += ' ';
        result += i < pixels.channel_names.size() ? pixels.channel_names[i] : std::to_string(i + 1);
    }
    return result;
}

void welcome(const OverviewInput& input, OverviewActions& actions) {
    const auto room = ImGui::GetContentRegionAvail();
    const auto width = std::min(room.x, cyui::dp(820));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, (room.x - width) * 0.5f));
    if (ImGui::BeginChild("##welcome", {width, 0})) {
        cyui::space(std::max(8.0f, room.y / cyui::dp(1) * 0.06f));
        cyui::heading("CyImageLab", 1);
        wrapped_dim(tr("A workbench to examine where an image comes from and whether it was altered."));
        cyui::space(14);
        struct Step { const char* icon; const char* title; const char* text; };
        constexpr std::array steps{
            Step{cyui::icon::openFile, "1. Open", "Open or drop the image to examine. Add a reference image to compare two versions."},
            Step{cyui::icon::play, "2. Analyze", "Choose the analyses and press Analyze (F5). Metadata, C2PA, edit maps and AI detectors run locally."},
            Step{cyui::icon::search, "3. Examine", "Read the summary, then inspect each map and finding over the image in Investigation."},
        };
        if (ImGui::BeginTable("##steps", 3, ImGuiTableFlags_SizingStretchSame)) {
            for (const auto& step : steps) {
                ImGui::TableNextColumn();
                const cyui::ScopedID scope(step.title);
                if (cyui::beginCard("##step", nullptr, 128)) {
                    if (cyui::iconsAvailable()) {
                        const cyui::ScopedFont big(cyui::uiFont(), 1.6f);
                        cyui::textColoured(cyui::palette().accent, "%s", step.icon);
                    }
                    cyui::heading(tr(step.title).c_str(), 3);
                    wrapped_dim(tr(step.text));
                }
                cyui::endCard();
            }
            ImGui::EndTable();
        }
        cyui::space(14);
        if (cyui::primaryButton(label("Open an image (Ctrl+O)").c_str())) actions.open_image = true;
        ImGui::SameLine();
        cyui::textFaint("%s", tr("or drop a file onto the window").c_str());
        cyui::space(18);
        if (!input.recent.empty()) {
            cyui::sectionTitle(tr("Recent files").c_str());
            for (std::size_t i = 0; i < input.recent.size(); ++i) {
                const cyui::ScopedID scope(static_cast<int>(i));
                const auto path = utf8_path(input.recent[i]);
                const auto name = path_utf8(path.filename());
                const auto folder = path_utf8(path.parent_path());
                const auto start = ImGui::GetCursorScreenPos();
                const auto line = ImGui::GetTextLineHeight();
                if (ImGui::Selectable("##recent", false, 0, {0, line * 2 + cyui::dp(6)})) actions.open_recent = input.recent[i];
                auto* draw = ImGui::GetWindowDrawList();
                const auto& p = cyui::palette();
                const auto avail = ImGui::GetItemRectSize().x;
                auto x = start.x + cyui::dp(6);
                if (cyui::iconsAvailable()) {
                    draw->AddText({x, start.y + cyui::dp(3) + line * 0.5f}, p.textDim, cyui::icon::photo);
                    x += ImGui::GetFontSize() + cyui::dp(10);
                }
                cyui::clippedText(draw, {x, start.y + cyui::dp(3)}, avail - (x - start.x), p.text, name.c_str());
                cyui::clippedText(draw, {x, start.y + cyui::dp(3) + line}, avail - (x - start.x), p.textFaint, folder.c_str());
                if (ImGui::IsItemHovered()) cyui::tooltip(input.recent[i].c_str());
            }
            cyui::space(12);
        }
        cyui::textFaint("%s", tr("PNG, JPEG, WebP, GIF, BMP and TIFF are read directly. Windows codecs add HEIF, AVIF and camera formats when installed.").c_str());
    }
    ImGui::EndChild();
}

void preview(const OverviewInput& input, OverviewActions& actions) {
    if (cyui::beginCard("##preview", tr("Image").c_str())) {
        const auto width = ImGui::GetContentRegionAvail().x;
        if (input.texture.texture && input.texture.width > 0 && input.texture.height > 0) {
            const auto aspect = static_cast<float>(input.texture.height) / static_cast<float>(input.texture.width);
            auto size = ImVec2{width, width * aspect};
            const auto limit = std::max(cyui::dp(180), ImGui::GetMainViewport()->WorkSize.y * 0.48f);
            if (size.y > limit) size = {limit / aspect, limit};
            const auto start = ImGui::GetCursorScreenPos();
            const ImVec2 origin{start.x + (width - size.x) * 0.5f, start.y};
            auto* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(origin, {origin.x + size.x, origin.y + size.y}, cyui::palette().bg0);
            draw->AddImage(input.texture.texture, origin, {origin.x + size.x, origin.y + size.y},
                           input.texture.uvMin, input.texture.uvMax);
            if (ImGui::InvisibleButton("##open-viewer", {width, size.y})) actions.open_investigation = true;
            if (ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                draw->AddRect(origin, {origin.x + size.x, origin.y + size.y}, cyui::palette().accent, 0, 0, cyui::dp(1.5f));
                cyui::tooltip(tr("Open in Investigation").c_str());
            }
        } else {
            cyui::callout(cyui::Tone::warning, tr("The pixels could not be decoded. File structure and metadata remain available.").c_str());
        }
    }
    cyui::endCard();

    if (cyui::beginCard("##quick-tools", tr("Manual tools").c_str())) {
        wrapped_dim(tr("Run one measurement with your own parameters and inspect its map."));
        const auto tools = tool_entries();
        Flow flow;
        for (const auto& tool : tools) {
            if (tool.tool == Tool::installed || tool.tool == Tool::gpu_tiles) continue;
            if (tool.tool == Tool::difference && !input.reference) continue;
            const cyui::ScopedID scope(static_cast<int>(tool.tool));
            flow.next(cyui::buttonWidth(tool.name.c_str()) + ImGui::GetFontSize() * 2);
            if (cyui::iconTextButton(tool.icon, tool.name.c_str(), cyui::Variant::secondary)) actions.open_tool = tool.tool;
            if (ImGui::IsItemHovered()) cyui::tooltip(tool.summary.c_str());
        }
    }
    cyui::endCard();
}

void file_card(const OverviewInput& input, OverviewActions& actions) {
    const auto& file = *input.file;
    if (cyui::beginCard("##file", tr("File").c_str())) {
        if (!input.decode_warning.empty()) cyui::callout(cyui::Tone::warning, std::string(input.decode_warning).c_str());
        if (cyui::beginProperties("##file-properties", 120)) {
            cyui::property(tr("Name").c_str());
            ImGui::TextWrapped("%s", file.name().c_str());
            cyui::property(tr("Format").c_str());
            std::string format(format_name(file.format()));
            std::ranges::transform(format, format.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            if (input.pixels && !input.pixels->decoder.empty()) format += "  ·  " + tr("decoded by") + " " + input.pixels->decoder;
            ImGui::TextWrapped("%s", format.c_str());
            if (input.pixels) {
                cyui::property(tr("Dimensions").c_str());
                const auto megapixels = static_cast<double>(input.pixels->width) * input.pixels->height / 1e6;
                ImGui::Text("%zu x %zu px  ·  %.1f MP", input.pixels->width, input.pixels->height, megapixels);
                cyui::property(tr("Channels").c_str());
                ImGui::Text("%s  ·  %s", channels(*input.pixels).c_str(), sample_type(*input.pixels).c_str());
            }
            cyui::property(tr("Size").c_str());
            ImGui::Text("%s  (%zu %s)", ui::format_bytes(file.bytes().size()).c_str(), file.bytes().size(), tr("bytes").c_str());
            cyui::property("SHA-256", tr("Fingerprint of the original bytes. Quote it to identify the exact file examined.").c_str());
            {
                const cyui::ScopedFont mono(cyui::monoFont(), 0.9f);
                ImGui::PushTextWrapPos();
                ImGui::TextUnformatted(file.digest().c_str());
                ImGui::PopTextWrapPos();
            }
            if (cyui::ghostButton(label("Copy").c_str())) {
                ImGui::SetClipboardText(file.digest().c_str());
                cyui::notify(tr("SHA-256 copied").c_str(), cyui::Tone::success);
            }
            cyui::property(tr("Frame").c_str());
            ImGui::Text("%zu", input.frame);
            cyui::property(tr("Reference").c_str());
            if (input.reference) {
                ImGui::TextWrapped("%s", input.reference->name().c_str());
                if (cyui::ghostButton(label("Remove").c_str())) actions.clear_reference = true;
            } else {
                const cyui::ScopedDisabled disabled(input.busy);
                if (cyui::ghostButton(label("Add a reference (Ctrl+R)").c_str())) actions.open_reference = true;
            }
            cyui::endProperties();
        }
    }
    cyui::endCard();
}

void analysis_card(const OverviewInput& input, OverviewActions& actions) {
    if (cyui::beginCard("##analysis", tr("Analysis").c_str())) {
        if (input.analyzing) {
            cyui::progressBar(-1, {-1, 0}, tr("Analysis running").c_str(), cyui::Tone::accent);
        } else if (!input.report) {
            wrapped_dim(tr("No analysis has run on this image yet."));
            char selected[96]{};
            std::snprintf(selected, sizeof selected, "%s: %zu", tr("Selected analyses").c_str(), input.selected_tasks);
            cyui::textDim("%s", selected);
            ImGui::SameLine();
            if (cyui::linkText(tr("Change").c_str())) actions.choose_tasks = true;
            const cyui::ScopedDisabled disabled(input.busy || !input.selected_tasks);
            if (cyui::primaryButton(label("Analyze (F5)").c_str())) actions.analyze = true;
        }
        if (input.report && !input.report->results.empty()) {
            const auto& results = input.report->results;
            std::array<std::size_t, 5> counts{};
            for (const auto& result : results) ++counts[static_cast<std::size_t>(result.status)];
            const auto unavailable = counts[static_cast<std::size_t>(Status::unavailable)] +
                                     counts[static_cast<std::size_t>(Status::unsupported)];
            const auto pill = [](std::size_t count, Status status) {
                if (!count) return;
                cyui::badge((std::to_string(count) + " " + ui::status_label(status)).c_str(), ui::status_tone(status));
                ImGui::SameLine();
            };
            pill(counts[static_cast<std::size_t>(Status::completed)], Status::completed);
            pill(counts[static_cast<std::size_t>(Status::inconclusive)], Status::inconclusive);
            pill(counts[static_cast<std::size_t>(Status::failed)], Status::failed);
            pill(unavailable, Status::unavailable);
            ImGui::NewLine();

            // One entry per analyzer: scores from different analyzers use different scales and are never
            // ranked against each other. Within an analyzer, its strongest finding stands for the group.
            struct Item { std::size_t result, finding, count, located; int rank; };
            std::vector<Item> attention;
            for (std::size_t i = 0; i < results.size(); ++i) {
                const auto& result = results[i];
                if (result.status == Status::failed || result.status == Status::inconclusive)
                    attention.push_back({i, ui::no_selection, 0, 0, 0});
                if (result.findings.empty()) continue;
                std::size_t best = 0, located = 0;
                double best_score = -std::numeric_limits<double>::infinity();
                bool scored = false;
                for (std::size_t j = 0; j < result.findings.size(); ++j) {
                    const auto& finding = result.findings[j];
                    located += finding.region || finding.bytes;
                    if (finding.score && std::isfinite(*finding.score) && *finding.score > best_score) {
                        best_score = *finding.score;
                        best = j;
                        scored = true;
                    } else if (!scored && finding.region && !result.findings[best].region) {
                        best = j;
                    }
                }
                attention.push_back({i, best, result.findings.size(), located, located ? 1 : 2});
            }
            std::ranges::stable_sort(attention, std::less{}, &Item::rank);
            cyui::sectionTitle(tr("Points of attention").c_str());
            if (ImGui::IsItemHovered()) cyui::tooltip(tr("Scores are compared only within the same analyzer.").c_str());
            if (attention.empty()) cyui::textDim("%s", tr("No finding stands out. Inspect the maps to confirm.").c_str());
            const auto shown = std::min<std::size_t>(attention.size(), 8);
            for (std::size_t k = 0; k < shown; ++k) {
                const auto& item = attention[k];
                const auto& result = results[item.result];
                const cyui::ScopedID scope(static_cast<int>(k));
                std::string title = ui::analyzer_label(result.analyzer);
                std::string detail;
                ImU32 colour = cyui::toneColour(ui::status_tone(result.status));
                if (item.finding != ui::no_selection) {
                    const auto& finding = result.findings[item.finding];
                    title += "  ·  " + std::to_string(item.count) + " " + tr("findings");
                    if (item.located) title += " (" + std::to_string(item.located) + " " + tr("located") + ")";
                    detail = finding.description.empty() ? finding.id : finding.description;
                    if (finding.score && std::isfinite(*finding.score)) {
                        char score[48]{};
                        std::snprintf(score, sizeof score, "%s %.3g  ·  ", tr("Strongest").c_str(), *finding.score);
                        detail = score + detail;
                    }
                    colour = item.located ? cyui::palette().warning : cyui::palette().info;
                } else {
                    detail = result.diagnostic.empty() ? ui::status_label(result.status) : result.diagnostic;
                }
                const auto start = ImGui::GetCursorScreenPos();
                const auto line = ImGui::GetTextLineHeight();
                if (ImGui::Selectable("##attention", false, 0, {0, line * 2 + cyui::dp(6)}))
                    actions.show_result = std::pair{item.result, item.finding};
                auto* draw = ImGui::GetWindowDrawList();
                const auto avail = ImGui::GetItemRectSize().x - cyui::dp(24);
                draw->AddCircleFilled({start.x + cyui::dp(8), start.y + cyui::dp(3) + line * 0.5f}, cyui::dp(3.5f), colour);
                cyui::clippedText(draw, {start.x + cyui::dp(20), start.y + cyui::dp(3)}, avail, cyui::palette().text, title.c_str());
                cyui::clippedText(draw, {start.x + cyui::dp(20), start.y + cyui::dp(3) + line}, avail, cyui::palette().textDim,
                                  detail.c_str());
                if (ImGui::IsItemHovered()) cyui::tooltip((detail + "\n\n" + tr("Click to inspect it over the image.")).c_str());
            }
            if (attention.size() > shown) cyui::textFaint("+ %zu", attention.size() - shown);
            cyui::space(4);
            if (cyui::iconTextButton(cyui::icon::search, label("Open Investigation (Ctrl+2)").c_str())) actions.open_investigation = true;
            ImGui::SameLine();
            const cyui::ScopedDisabled disabled(input.busy);
            if (cyui::ghostButton(label("Analyze again").c_str())) actions.analyze = true;
        }
    }
    cyui::endCard();
}

void origin_card(const OverviewInput& input, OverviewActions& actions) {
    if (cyui::beginCard("##origin", tr("Origin and authenticity").c_str())) {
        if (input.report && input.origin) {
            ui::draw_origin_summary(*input.origin);
        } else {
            wrapped_dim(tr("The analysis checks C2PA content credentials and, when configured, AI-generation detectors."));
        }
        if (input.has_vision) {
            const cyui::ScopedDisabled disabled(input.busy);
            if (cyui::ghostButton(label("Describe with AI vision (Ctrl+I)").c_str())) actions.open_vision = true;
        }
    }
    cyui::endCard();
}

void structure_card(const OverviewInput& input, OverviewActions& actions) {
    if (cyui::beginCard("##structure", tr("File structure").c_str())) {
        if (!input.inspection) {
            wrapped_dim(tr("Blocks are detailed for PNG, JPEG, WebP and GIF. The byte explorer stays available."));
        } else {
            const auto& inspection = *input.inspection;
            const auto mismatches = std::ranges::count(inspection.segments, std::optional<bool>(false), &Segment::checksum_valid);
            ImGui::Text("%zu %s", inspection.segments.size(), tr("blocks").c_str());
            ImGui::SameLine(0, cyui::dp(14));
            if (inspection.warnings.empty()) cyui::badge(tr("No structural anomaly").c_str(), cyui::Tone::success);
            else cyui::badge((std::to_string(inspection.warnings.size()) + " " + tr("checks to review")).c_str(), cyui::Tone::warning);
            if (mismatches) {
                ImGui::SameLine();
                cyui::badge((std::to_string(mismatches) + " CRC").c_str(), cyui::Tone::warning);
            }
            for (std::size_t i = 0; i < std::min<std::size_t>(inspection.warnings.size(), 3); ++i)
                ImGui::BulletText("%s", structure_warning_text(inspection.warnings[i]).c_str());
            if (inspection.trailing) {
                char text[160]{};
                std::snprintf(text, sizeof text, "%s: %zu %s", tr("Data after the end of the image").c_str(),
                              inspection.trailing->length, tr("bytes").c_str());
                cyui::callout(cyui::Tone::warning, text);
            }
        }
        if (cyui::iconTextButton(cyui::icon::code, label("Examine the structure (Ctrl+3)").c_str())) actions.open_structure = true;
    }
    cyui::endCard();
}

} // namespace

void register_overview_translations() {
    cyui::registerTranslations("fr", {
        {"overview.A workbench to examine where an image comes from and whether it was altered.",
         "Un atelier pour établir d’où vient une image et si elle a été modifiée."},
        {"overview.1. Open", "1. Ouvrir"}, {"overview.2. Analyze", "2. Analyser"}, {"overview.3. Examine", "3. Examiner"},
        {"overview.Open or drop the image to examine. Add a reference image to compare two versions.",
         "Ouvrez ou déposez l’image à examiner. Ajoutez une image de référence pour comparer deux versions."},
        {"overview.Choose the analyses and press Analyze (F5). Metadata, C2PA, edit maps and AI detectors run locally.",
         "Choisissez les analyses puis Analyser (F5). Métadonnées, C2PA, cartes de retouche et détecteurs IA s’exécutent en local."},
        {"overview.Read the summary, then inspect each map and finding over the image in Investigation.",
         "Lisez la synthèse, puis examinez chaque carte et chaque constat sur l’image dans Investigation."},
        {"overview.Open an image (Ctrl+O)", "Ouvrir une image (Ctrl+O)"},
        {"overview.or drop a file onto the window", "ou déposez un fichier dans la fenêtre"},
        {"overview.Recent files", "Fichiers récents"},
        {"overview.PNG, JPEG, WebP, GIF, BMP and TIFF are read directly. Windows codecs add HEIF, AVIF and camera formats when installed.",
         "PNG, JPEG, WebP, GIF, BMP et TIFF sont lus directement. Les codecs Windows ajoutent HEIF, AVIF et les formats d’appareil photo s’ils sont installés."},
        {"overview.Image", "Image"}, {"overview.Open in Investigation", "Ouvrir dans Investigation"},
        {"overview.The pixels could not be decoded. File structure and metadata remain available.",
         "Les pixels n’ont pas pu être décodés. La structure du fichier et les métadonnées restent accessibles."},
        {"overview.Manual tools", "Outils manuels"},
        {"overview.Run one measurement with your own parameters and inspect its map.",
         "Lancez une mesure avec vos propres paramètres et examinez sa carte."},
        {"overview.File", "Fichier"}, {"overview.Name", "Nom"}, {"overview.Format", "Format"},
        {"overview.decoded by", "décodé par"}, {"overview.Dimensions", "Dimensions"}, {"overview.Channels", "Canaux"},
        {"overview.floating point", "virgule flottante"}, {"overview.Size", "Taille"}, {"overview.bytes", "octets"},
        {"overview.Fingerprint of the original bytes. Quote it to identify the exact file examined.",
         "Empreinte des octets d’origine. Citez-la pour identifier précisément le fichier examiné."},
        {"overview.Copy", "Copier"}, {"overview.SHA-256 copied", "SHA-256 copié"}, {"overview.Frame", "Frame"},
        {"overview.Reference", "Référence"}, {"overview.Remove", "Retirer"},
        {"overview.Add a reference (Ctrl+R)", "Ajouter une référence (Ctrl+R)"},
        {"overview.Analysis", "Analyse"}, {"overview.Analysis running", "Analyse en cours"},
        {"overview.No analysis has run on this image yet.", "Aucune analyse n’a encore été lancée sur cette image."},
        {"overview.Selected analyses", "Analyses sélectionnées"}, {"overview.Change", "Modifier"},
        {"overview.Analyze (F5)", "Analyser (F5)"}, {"overview.Points of attention", "Points d’attention"},
        {"overview.findings", "constats"}, {"overview.located", "localisés"}, {"overview.Strongest", "Plus fort"},
        {"overview.Scores are compared only within the same analyzer.", "Les scores ne sont comparés qu’au sein d’un même analyseur."},
        {"overview.No finding stands out. Inspect the maps to confirm.",
         "Aucun constat ne ressort. Examinez les cartes pour le confirmer."},
        {"overview.Click to inspect it over the image.", "Cliquez pour l’examiner sur l’image."},
        {"overview.Open Investigation (Ctrl+2)", "Ouvrir l’investigation (Ctrl+2)"},
        {"overview.Analyze again", "Relancer l’analyse"},
        {"overview.Origin and authenticity", "Origine et authenticité"},
        {"overview.The analysis checks C2PA content credentials and, when configured, AI-generation detectors.",
         "L’analyse vérifie les certificats de contenu C2PA et, s’ils sont configurés, les détecteurs de génération IA."},
        {"overview.Describe with AI vision (Ctrl+I)", "Décrire avec la vision IA (Ctrl+I)"},
        {"overview.File structure", "Structure du fichier"},
        {"overview.Blocks are detailed for PNG, JPEG, WebP and GIF. The byte explorer stays available.",
         "Les blocs sont détaillés pour PNG, JPEG, WebP et GIF. L’explorateur d’octets reste accessible."},
        {"overview.blocks", "blocs"}, {"overview.No structural anomaly", "Aucune anomalie de structure"},
        {"overview.checks to review", "contrôles à examiner"},
        {"overview.Data after the end of the image", "Données après la fin de l’image"},
        {"overview.Examine the structure (Ctrl+3)", "Examiner la structure (Ctrl+3)"}
    });
}

OverviewActions draw_overview(const OverviewInput& input) {
    OverviewActions actions;
    if (!input.file) {
        welcome(input, actions);
        return actions;
    }
    const auto room = ImGui::GetContentRegionAvail();
    const auto gap = ImGui::GetStyle().ItemSpacing.x;
    if (room.x >= cyui::dp(760)) {
        const auto left = std::clamp(room.x * 0.44f, cyui::dp(320), cyui::dp(720));
        if (ImGui::BeginChild("##overview-left", {left, 0})) preview(input, actions);
        ImGui::EndChild();
        ImGui::SameLine(0, gap * 2);
        if (ImGui::BeginChild("##overview-right", {0, 0})) {
            analysis_card(input, actions);
            origin_card(input, actions);
            file_card(input, actions);
            structure_card(input, actions);
        }
        ImGui::EndChild();
    } else {
        if (ImGui::BeginChild("##overview-stack", {0, 0})) {
            analysis_card(input, actions);
            preview(input, actions);
            origin_card(input, actions);
            file_card(input, actions);
            structure_card(input, actions);
        }
        ImGui::EndChild();
    }
    return actions;
}

} // namespace cyimagelab::app
