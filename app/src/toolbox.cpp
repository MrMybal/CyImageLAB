#include "toolbox.hpp"

#include <cyimagelab/ui/workspace.hpp>
#include <cyui/Core.h>

#include <algorithm>
#include <charconv>

namespace cyimagelab::app {
namespace {

std::string tr(const char* value) { return cyui::tr((std::string("tool.") + value).c_str(), value); }
std::string label(const char* value) { return cyui::trLabel((std::string("tool.") + value).c_str(), value); }

enum class Family { manipulation, data, modules };
struct Entry { Tool tool; Family family; const char* name; const char* help; const char* read; };
constexpr std::array entries{
    Entry{Tool::ela, Family::manipulation, "JPEG error levels (ELA)", "Compare the image to a JPEG recompression at the chosen quality.",
          "Bright areas changed more when recompressed. Strong edges and textures can produce the same signal as local edits."},
    Entry{Tool::difference, Family::manipulation, "Pixel comparison", "Open a reference image of the same dimensions.",
          "Bright pixels differ more. Check alignment first: a small shift can highlight the whole image."},
    Entry{Tool::noise, Family::manipulation, "Noise residual", "Inspect local differences in fine image detail.",
          "Compare neighboring regions of similar texture. Edges, sharpening and compression affect the residual."},
    Entry{Tool::repeated_blocks, Family::manipulation, "Repeated blocks", "Locate exact repeated luminance blocks and select each pair in Findings.",
          "A matched pair can come from a repeated pattern or a copy. Inspect both positions in the original."},
    Entry{Tool::spectrum, Family::manipulation, "Frequency spectrum", "Inspect repeated patterns in the spatial frequencies.",
          "A peak represents a repeating pattern. Regular textures and processing can both leave peaks."},
    Entry{Tool::jpeg_sweep, Family::manipulation, "JPEG quality sweep", "Compare several JPEG recompressions. Separate increasing qualities with commas.",
          "Use the map to compare regions of similar detail. The best tested quality is a measurement under this recompression, with unknown history."},
    Entry{Tool::bit_plane, Family::data, "Bit plane", "Display one bit from an integer pixel channel.",
          "Each pixel is either 0 or 1. Smooth patterns or noise may occur naturally in the chosen channel."},
    Entry{Tool::extract_bits, Family::data, "Extract bits", "Read a pixel bitstream as hexadecimal and printable text in Details.",
          "Look for a repeatable header or readable sequence. Isolated printable characters can occur by chance."},
    Entry{Tool::gpu_tiles, Family::modules, "GPU tile statistics", "Measure the mean, variance, minimum and maximum for each tile.",
          "Compare tiles of similar content. A tile’s variance is affected by contrast, texture and noise."},
    Entry{Tool::installed, Family::modules, "Installed analyzer", "Run one local analyzer or plugin with its configured parameters.",
          "Use the selected analyzer’s interpretation in the result panel."}
};

std::vector<int> parse_qualities(std::string_view text) {
    std::vector<int> values;
    while (!text.empty()) {
        const auto separator = text.find(',');
        auto token = text.substr(0, separator);
        const auto begin = token.find_first_not_of(" \t");
        if (begin == std::string_view::npos) return {};
        token = token.substr(begin, token.find_last_not_of(" \t") - begin + 1);
        int quality = 0;
        const auto parsed = std::from_chars(token.data(), token.data() + token.size(), quality);
        if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size() || quality < 1 || quality > 100 ||
            (!values.empty() && quality <= values.back())) return {};
        values.push_back(quality);
        if (separator == std::string_view::npos) break;
        text.remove_prefix(separator + 1);
        if (text.empty()) return {};
    }
    return values.size() >= 2 && values.size() <= 16 ? values : std::vector<int>{};
}
} // namespace

void register_toolbox_translations() {
    cyui::registerTranslations("fr", {
        {"tool.JPEG error levels (ELA)", "Écarts JPEG (ELA)"}, {"tool.Noise residual", "Résidu de bruit"},
        {"tool.Pixel comparison", "Comparaison pixel par pixel"}, {"tool.Bit plane", "Plan de bits"},
        {"tool.Extract bits", "Extraire les bits"}, {"tool.Frequency spectrum", "Spectre fréquentiel"},
        {"tool.Repeated blocks", "Blocs répétés"}, {"tool.JPEG quality sweep", "Balayage des qualités JPEG"},
        {"tool.GPU tile statistics", "Statistiques GPU par tuile"}, {"tool.Installed analyzer", "Analyseur installé"},
        {"tool.Compare the image to a JPEG recompression at the chosen quality.", "Compare l’image à une recompression JPEG à la qualité choisie."},
        {"tool.Inspect local differences in fine image detail.", "Met en évidence les variations locales dans les détails fins."},
        {"tool.Open a reference image of the same dimensions.", "Ouvrez une image de référence de mêmes dimensions."},
        {"tool.Display one bit from an integer pixel channel.", "Affiche un bit d’un canal de pixels entiers."},
        {"tool.Read a pixel bitstream as hexadecimal and printable text in Details.", "Lit le flux de bits. Consultez l’hexadécimal et le texte dans Détails."},
        {"tool.Inspect repeated patterns in the spatial frequencies.", "Permet d’observer les motifs périodiques dans les fréquences spatiales."},
        {"tool.Locate exact repeated luminance blocks and select each pair in Findings.", "Repère les blocs de luminance identiques. Sélectionnez chaque paire dans Constats."},
        {"tool.Compare several JPEG recompressions. Separate increasing qualities with commas.", "Compare plusieurs recompressions JPEG. Séparez les qualités croissantes par des virgules."},
        {"tool.Measure the mean, variance, minimum and maximum for each tile.", "Mesure la moyenne, la variance, le minimum et le maximum de chaque tuile."},
        {"tool.Run one local analyzer or plugin with its configured parameters.", "Exécute un analyseur local ou un plugin avec ses réglages."},
        {"tool.Tool", "Outil"}, {"tool.Quality", "Qualité"}, {"tool.Channel", "Canal"}, {"tool.Bit", "Bit"},
        {"tool.Reference", "Référence"},
        {"tool.Start pixel", "Pixel de départ"}, {"tool.Byte limit", "Limite d’octets"},
        {"tool.Read by column", "Lire par colonne"}, {"tool.Least significant bit first", "Bit de poids faible d’abord"},
        {"tool.FFT max side", "Taille maximale FFT"}, {"tool.Block side", "Côté des blocs"},
        {"tool.Match limit", "Limite de correspondances"}, {"tool.Qualities", "Qualités"}, {"tool.Tile side", "Côté des tuiles"},
        {"tool.Use GPU", "Utiliser le GPU"}, {"tool.Analyzer", "Analyseur"}, {"tool.Select an analyzer", "Choisir un analyseur"},
        {"tool.Run tool", "Exécuter l’outil"}, {"tool.Settings", "Réglages"}, {"tool.Open image", "Ouvrir une image"},
        {"tool.Open reference", "Ouvrir une référence"}, {"tool.Export result", "Exporter le résultat"},
        {"tool.Open an image to run this tool.", "Ouvrez une image pour exécuter cet outil."},
        {"tool.This tool requires integer pixel samples.", "Cet outil nécessite des pixels entiers."},
        {"tool.This tool requires Vulkan compute. See Settings.", "Cet outil nécessite le calcul Vulkan. Consultez les réglages."},
        {"tool.This tool requires a decoded image.", "Cet outil nécessite une image décodée."},
        {"tool.Enter 2 to 16 distinct increasing qualities between 1 and 100.", "Saisissez 2 à 16 qualités distinctes, entre 1 et 100, dans l’ordre croissant."},
        {"tool.Editing clues", "Indices de retouche"}, {"tool.Hidden data", "Données cachées"},
        {"tool.Local analyzers", "Analyseurs locaux"}, {"tool.How to read the result", "Comment lire le résultat"},
        {"tool.Bright areas changed more when recompressed. Strong edges and textures can produce the same signal as local edits.", "Les zones claires changent davantage à la recompression. Les contours et textures peuvent produire le même signal qu’une retouche locale."},
        {"tool.Bright pixels differ more. Check alignment first: a small shift can highlight the whole image.", "Les pixels clairs diffèrent davantage. Vérifie d’abord l’alignement. Un petit décalage peut faire ressortir toute l’image."},
        {"tool.Compare neighboring regions of similar texture. Edges, sharpening and compression affect the residual.", "Compare des zones proches de texture similaire. Les contours, l’accentuation et la compression influencent le résidu."},
        {"tool.A matched pair can come from a repeated pattern or a copy. Inspect both positions in the original.", "Une paire peut venir d’un motif répétitif ou d’une copie. Regarde les deux positions dans l’image originale."},
        {"tool.A peak represents a repeating pattern. Regular textures and processing can both leave peaks.", "Un pic représente un motif périodique. Les textures régulières et les traitements peuvent tous deux créer des pics."},
        {"tool.Use the map to compare regions of similar detail. The best tested quality is a measurement under this recompression, with unknown history.", "Compare les zones de niveau de détail similaire. La meilleure qualité testée dépend de cette recompression. L’historique du fichier reste à établir."},
        {"tool.Each pixel is either 0 or 1. Smooth patterns or noise may occur naturally in the chosen channel.", "Chaque pixel vaut 0 ou 1. Des motifs réguliers ou du bruit peuvent apparaître naturellement dans le canal choisi."},
        {"tool.Look for a repeatable header or readable sequence. Isolated printable characters can occur by chance.", "Cherche un en-tête reconnaissable ou une séquence lisible. Des caractères isolés peuvent apparaître par hasard."},
        {"tool.Compare tiles of similar content. A tile’s variance is affected by contrast, texture and noise.", "Compare des tuiles de contenu similaire. Le contraste, la texture et le bruit influencent la variance."},
        {"tool.Use the selected analyzer’s interpretation in the result panel.", "Le panneau de résultat explique la portée de l’analyseur choisi."}
    });
}

bool Toolbox::draw_navigation(bool active) {
    bool chosen = false;
    constexpr std::array groups{std::pair{Family::manipulation, "Editing clues"},
        std::pair{Family::data, "Hidden data"}, std::pair{Family::modules, "Local analyzers"}};
    for (const auto& [family, title] : groups) {
        cyui::sidebarGroup(tr(title).c_str());
        for (const auto& entry : entries) {
            if (entry.family != family) continue;
            if (ImGui::Selectable(label(entry.name).c_str(), active && options_.tool == entry.tool,
                                  ImGuiSelectableFlags_None, {0, cyui::dp(24)})) {
                if (!active || options_.tool != entry.tool) error_.clear();
                options_.tool = entry.tool;
                chosen = true;
            }
        }
    }
    return chosen;
}

ToolPanelActions Toolbox::draw(const WorkspaceEngine& runtime, bool has_file, const Pixels* image,
                                const Pixels* reference, bool has_result, bool busy) {
    ToolPanelActions actions;
    const cyui::ScopedDisabled blocked(busy);
    const auto current = std::ranges::find(entries, options_.tool, &Entry::tool);
    cyui::heading(tr(current->name).c_str(), 2);
    ImGui::TextWrapped("%s", tr(current->help).c_str());

    const auto tool = options_.tool;
    const int bits = image && std::holds_alternative<std::vector<std::uint16_t>>(image->samples) ? 16 :
                     image && std::holds_alternative<std::vector<std::uint8_t>>(image->samples) ? 8 : 0;
    const bool needs_bits = tool == Tool::bit_plane || tool == Tool::extract_bits;
    const bool supports_gpu = tool == Tool::ela || tool == Tool::difference || tool == Tool::noise;
    const bool has_parameters = tool != Tool::noise || runtime.gpu;
    if (has_parameters && cyui::beginProperties("##manual-parameters", 160)) {
        const auto number = [](const char* name, int& value, int lo, int hi) {
            value = std::clamp(value, lo, hi);
            cyui::property(tr(name).c_str());
            ImGui::SetNextItemWidth(cyui::dp(240));
            ImGui::SliderInt((std::string("##") + name).c_str(), &value, lo, hi, "%d", ImGuiSliderFlags_AlwaysClamp);
        };
        if (tool == Tool::ela) number("Quality", options_.quality, 1, 100);
        if (tool == Tool::difference) {
            cyui::property(tr("Reference").c_str());
            actions.open_reference = cyui::button(label("Open reference").c_str());
        }
        if (supports_gpu && runtime.gpu) {
            cyui::property(tr("Use GPU").c_str());
            ImGui::Checkbox("##gpu", &options_.use_gpu);
        }
        if (needs_bits && bits) {
            cyui::property(tr("Channel").c_str());
            options_.channel = std::clamp(options_.channel, 0, static_cast<int>(image->channels) - 1);
            const auto channel_name = [&](std::size_t index) {
                return index < image->channel_names.size() ? image->channel_names[index] : std::to_string(index);
            };
            ImGui::SetNextItemWidth(cyui::dp(240));
            if (ImGui::BeginCombo("##channel", channel_name(static_cast<std::size_t>(options_.channel)).c_str())) {
                for (std::size_t index = 0; index < image->channels; ++index) {
                    const auto key = std::to_string(index);
                    const cyui::ScopedID scope(key.c_str());
                    if (ImGui::Selectable(channel_name(index).c_str(), index == static_cast<std::size_t>(options_.channel)))
                        options_.channel = static_cast<int>(index);
                }
                ImGui::EndCombo();
            }
            number("Bit", options_.bit, 0, bits - 1);
            if (tool == Tool::extract_bits) {
                number("Start pixel", options_.offset, 0, static_cast<int>(image->width * image->height - 1));
                number("Byte limit", options_.byte_limit, 1, 4096);
                cyui::property(tr("Read by column").c_str());
                ImGui::Checkbox("##columns", &options_.column_major);
                cyui::property(tr("Least significant bit first").c_str());
                ImGui::Checkbox("##least", &options_.lsb_first);
            }
        }
        if (tool == Tool::spectrum) {
            cyui::property(tr("FFT max side").c_str());
            ImGui::SetNextItemWidth(cyui::dp(240));
            if (ImGui::BeginCombo("##fft", std::to_string(options_.fft_side).c_str())) {
                for (const int size : {16, 32, 64, 128, 256, 512, 1024}) {
                    if (ImGui::Selectable(std::to_string(size).c_str(), size == options_.fft_side)) options_.fft_side = size;
                }
                ImGui::EndCombo();
            }
        }
        if (tool == Tool::repeated_blocks) {
            number("Block side", options_.block_side, 2, 32);
            number("Match limit", options_.match_limit, 1, 256);
        }
        if (tool == Tool::jpeg_sweep) {
            cyui::property(tr("Qualities").c_str());
            ImGui::SetNextItemWidth(cyui::dp(240));
            ImGui::InputText("##qualities", qualities_.data(), qualities_.size());
        }
        if (tool == Tool::gpu_tiles) number("Tile side", options_.tile_side, 8, 256);
        if (tool == Tool::installed) {
            const auto catalog = runtime.engine.analyzer_catalog();
            if (std::ranges::find(catalog, options_.analyzer, &std::pair<std::string, Task>::first) == catalog.end())
                options_.analyzer.clear();
            cyui::property(tr("Analyzer").c_str());
            ImGui::SetNextItemWidth(cyui::dp(300));
            const auto current_name = options_.analyzer.empty() ? tr("Select an analyzer") : ui::analyzer_label(options_.analyzer);
            if (ImGui::BeginCombo("##analyzer", current_name.c_str())) {
                for (const auto& item : catalog) {
                    const auto name = ui::analyzer_label(item.first) + "###" + item.first;
                    if (ImGui::Selectable(name.c_str(), item.first == options_.analyzer)) options_.analyzer = item.first;
                }
                ImGui::EndCombo();
            }
        }
        cyui::endProperties();
    }
    const char* unavailable = !has_file ? "Open an image to run this tool." : nullptr;
    if (!unavailable && tool != Tool::installed && !image) unavailable = "This tool requires a decoded image.";
    if (!unavailable && needs_bits && !bits) unavailable = "This tool requires integer pixel samples.";
    if (!unavailable && tool == Tool::difference &&
        (!reference || reference->width != image->width || reference->height != image->height))
        unavailable = "Open a reference image of the same dimensions.";
    if (!unavailable && tool == Tool::gpu_tiles && !runtime.gpu)
        unavailable = "This tool requires Vulkan compute. See Settings.";
    if (!unavailable && tool == Tool::installed && options_.analyzer.empty()) unavailable = "Select an analyzer";
    if (unavailable) cyui::textDim("%s", tr(unavailable).c_str());
    {
        const cyui::ScopedDisabled disabled(unavailable != nullptr);
        if (cyui::primaryButton(label("Run tool").c_str())) {
            auto request = options_;
            request.use_gpu = supports_gpu && runtime.gpu && options_.use_gpu;
            if (tool == Tool::jpeg_sweep) request.qualities = parse_qualities(qualities_.data());
            if (tool == Tool::jpeg_sweep && request.qualities.empty()) error_ = tr("Enter 2 to 16 distinct increasing qualities between 1 and 100.");
            else {
                error_.clear();
                actions.run = std::move(request);
            }
        }
    }
    ImGui::SameLine();
    {
        const cyui::ScopedDisabled disabled(!has_result);
        actions.export_report = cyui::button(label("Export result").c_str());
    }
    if (!error_.empty()) cyui::callout(cyui::Tone::error, error_.c_str());
    cyui::sectionTitle(tr("How to read the result").c_str());
    ImGui::TextWrapped("%s", tr(current->read).c_str());
    cyui::divider();
    return actions;
}

} // namespace cyimagelab::app
