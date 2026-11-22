#include "structure_view.hpp"

#include <cyui/Core.h>

#include <algorithm>
#include <charconv>
#include <cstdio>

namespace cyimagelab::app {
namespace {

std::string tr(const char* value) { return cyui::tr((std::string("structure.") + value).c_str(), value); }
std::string label(const char* value) { return cyui::trLabel((std::string("structure.") + value).c_str(), value); }

struct BlockInfo { std::string_view type; const char* name; const char* meaning; };

constexpr std::array block_info{
    BlockInfo{"PNG signature", "PNG signature", "Identifies the file as PNG."},
    BlockInfo{"IHDR", "Image header", "Records dimensions, bit depth and pixel encoding."},
    BlockInfo{"PLTE", "Color palette", "Lists colors used by indexed pixels."},
    BlockInfo{"IDAT", "Compressed pixels", "Contains compressed image data. Consecutive IDAT chunks belong to the same stream."},
    BlockInfo{"IEND", "End of PNG", "Marks the end of the PNG stream."},
    BlockInfo{"tEXt", "Text metadata", "Contains text stored by the writing software."},
    BlockInfo{"iTXt", "International text metadata", "Can hold comments or XMP."},
    BlockInfo{"zTXt", "Compressed text metadata", "Contains a text field compressed by the writing software."},
    BlockInfo{"eXIf", "EXIF metadata", "May record camera settings or software. EXIF can be edited."},
    BlockInfo{"iCCP", "Color profile", "Describes how software should reproduce colors."},
    BlockInfo{"caBX", "C2PA container", "Contains a provenance manifest. Run C2PA verification to check its signature."},
    BlockInfo{"SOI", "Start of JPEG", "Marks the beginning of the JPEG stream."},
    BlockInfo{"APP0", "JPEG application data", "Commonly holds the JFIF header or a thumbnail."},
    BlockInfo{"APP1", "JPEG metadata", "Often contains EXIF or XMP. Those fields can be edited."},
    BlockInfo{"APP2", "JPEG extra metadata", "May carry an ICC profile or information on multiple images."},
    BlockInfo{"APP11", "JPEG application data", "Can carry a C2PA manifest. Verify it before interpreting its declarations."},
    BlockInfo{"FFC0", "Image frame (SOF0)", "Records the image dimensions and components for baseline JPEG."},
    BlockInfo{"FFC2", "Image frame (SOF2)", "Records the dimensions and components of a progressive JPEG."},
    BlockInfo{"DQT", "Quantization tables", "Stores the quantization values used for JPEG compression."},
    BlockInfo{"DHT", "Huffman tables", "Defines how compressed JPEG symbols are encoded."},
    BlockInfo{"DRI", "Restart interval", "Sets the interval between JPEG restart markers."},
    BlockInfo{"SOS", "Scan header", "Introduces a scan and identifies the components and coding tables."},
    BlockInfo{"JPEG scan data", "Compressed pixels", "Contains the encoded image samples for this scan."},
    BlockInfo{"COM", "JPEG comment", "Contains free-form text stored in the file."},
    BlockInfo{"EOI", "End of JPEG", "Marks the end of the JPEG stream."},
    BlockInfo{"WebP RIFF header", "WebP header", "Identifies WebP and records the expected container size."},
    BlockInfo{"VP8X", "Extended WebP header", "Records the canvas size and enabled WebP features."},
    BlockInfo{"VP8 ", "Lossy pixels", "Contains the lossy WebP image stream."},
    BlockInfo{"VP8L", "Lossless pixels", "Contains the lossless WebP image stream."},
    BlockInfo{"EXIF", "EXIF metadata", "May record camera settings or software. EXIF can be edited."},
    BlockInfo{"XMP ", "XMP metadata", "Contains metadata recorded by the writing software."},
    BlockInfo{"ANMF", "Animation frame", "Contains a frame record inside an animated WebP."},
    BlockInfo{"GIF header", "GIF header", "Identifies the GIF file version."},
    BlockInfo{"GIF screen descriptor", "Canvas descriptor", "Defines the dimensions of the GIF canvas."},
    BlockInfo{"GIF global palette", "Global palette", "Lists colors shared by GIF frames."},
    BlockInfo{"GIF local palette", "Frame palette", "Lists colors specific to a GIF frame."},
    BlockInfo{"GIF frame control", "Frame control", "May set delay, transparency or how the frame is replaced."},
    BlockInfo{"GIF comment", "GIF comment", "Contains free-form text stored in the GIF."},
    BlockInfo{"GIF application extension", "Application extension", "Holds application data such as animation loop information."},
    BlockInfo{"GIF image descriptor", "Frame descriptor", "Defines the location and dimensions of a GIF frame."},
    BlockInfo{"GIF image data", "Compressed pixels", "Contains the LZW-encoded pixels of a GIF frame."},
    BlockInfo{"GIF trailer", "End of GIF", "Marks the end of the GIF stream."}
};

const BlockInfo* info(std::string_view type) {
    const auto found = std::ranges::find(block_info, type, &BlockInfo::type);
    return found == block_info.end() ? nullptr : &*found;
}

std::string field_label(std::string_view key) {
    if (key.ends_with(".Width")) return tr("Width");
    if (key.ends_with(".Height")) return tr("Height");
    if (key.ends_with(".BitDepth") || key.ends_with(".Precision")) return tr("Bits per sample");
    if (key == "PNG.ColorType") return tr("PNG color type");
    if (key == "PNG.Comment" || key == "JPEG.Comment") return tr("Comment");
    if (key.ends_with(".Identifier")) return tr("Metadata identifier");
    if (key == "WebP.ContainerSize") return tr("Declared container size");
    return std::string(key);
}

std::string position(std::size_t offset) {
    char buffer[24]{};
    std::snprintf(buffer, sizeof buffer, "0x%08zX", offset);
    return buffer;
}

std::optional<std::size_t> parse_offset(std::string_view value) {
    int base = 10;
    if (value.starts_with("0x") || value.starts_with("0X")) {
        value.remove_prefix(2);
        base = 16;
    }
    if (value.empty()) return {};
    std::size_t number = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), number, base);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) return {};
    return number;
}

std::string localized_warning(const std::string& value) {
    constexpr std::array messages{
        "PNG chunk extends beyond the file.", "PNG does not start with IHDR.", "PNG has no complete IEND chunk.",
        "Unexpected byte outside JPEG scan data.", "Invalid or truncated JPEG marker.",
        "Invalid or truncated JPEG segment length.", "JPEG has no complete EOI marker.",
        "WebP RIFF size is smaller than its header.", "WebP RIFF container extends beyond the file.",
        "WebP chunk extends beyond the RIFF boundary.", "WebP has an incomplete chunk header.",
        "GIF has an incomplete logical screen descriptor.", "GIF color table extends beyond the file.",
        "GIF has an incomplete data block.", "Unexpected byte between GIF blocks.", "GIF has no trailer."
    };
    constexpr std::string_view crc = "PNG chunk CRC mismatch at ";
    if (value.starts_with(crc)) return tr("PNG checksum mismatch at byte") + " " + value.substr(crc.size());
    const auto found = std::ranges::find(messages, value);
    return found == messages.end() ? value : tr(*found);
}

void hex_window(std::span<const std::uint8_t> bytes, std::size_t first, std::size_t count, std::size_t columns) {
    const cyui::ScopedFont mono(cyui::monoFont());
    for (std::size_t row = 0; row < count; row += columns) {
        const auto length = std::min(columns, count - row);
        auto line = position(first + row) + "   ";
        std::string ascii;
        for (std::size_t i = 0; i < length; ++i) {
            const auto byte = bytes[first + row + i];
            constexpr std::string_view hex = "0123456789ABCDEF";
            line += hex[byte >> 4];
            line += hex[byte & 15];
            line += ' ';
            ascii += byte >= 32 && byte <= 126 ? static_cast<char>(byte) : '.';
        }
        line.append(3 * (columns - length) + 2, ' ');
        line += ascii;
        ImGui::TextUnformatted(line.c_str());
    }
}

} // namespace

void register_structure_translations() {
    cyui::registerTranslations("fr", {
        {"structure.File structure", "Structure du fichier"},
        {"structure.Select a block to see its purpose and original bytes.", "Sélectionne un bloc pour voir son rôle et ses octets d’origine."},
        {"structure.Open an image to inspect its file structure.", "Ouvre une image pour examiner la structure de son fichier."},
        {"structure.Blocks", "Blocs du fichier"}, {"structure.Format", "Format"},
        {"structure.Bytes after the image", "Octets après la fin"}, {"structure.Checks", "Contrôles du fichier"},
        {"structure.Block structure is available for PNG, JPEG, WebP and GIF. You can still read the bytes here.",
         "Les blocs sont détaillés pour PNG, JPEG, WebP et GIF. Tu peux lire les octets de ce fichier ici."},
        {"structure.Offset", "Adresse"}, {"structure.Size", "Taille"}, {"structure.bytes", "octets"},
        {"structure.PNG CRC matches", "CRC PNG conforme"}, {"structure.PNG CRC mismatch", "CRC PNG différent"},
        {"structure.A matching CRC checks the chunk’s integrity. It does not establish who made the file.",
         "Un CRC conforme indique que les octets concordent avec la somme stockée dans le bloc. Cette somme peut être recalculée."},
        {"structure.An unexpected CRC can come from corruption or an edit to the file.",
         "Un CRC différent peut venir d’un fichier endommagé ou d’une modification."},
        {"structure.Bytes beyond the format's end or declared boundary. They may be padding or appended data.",
         "Ces octets se trouvent après la fin définie par le format. Ils peuvent être du remplissage ou des données ajoutées."},
        {"structure.Original bytes", "Octets du fichier"}, {"structure.Whole file", "Fichier entier"},
        {"structure.Jump to", "Aller à l’adresse"}, {"structure.Go", "Aller"},
        {"structure.Previous bytes", "Précédents"}, {"structure.Next bytes", "Suivants"},
        {"structure.Offset outside the displayed range.", "Cette adresse est hors de la plage affichée."},
        {"structure.Export block", "Exporter ce bloc"}, {"structure.Fields", "Champs décodés dans ce bloc"},
        {"structure.Export displayed bytes", "Exporter la plage affichée"},
        {"structure.Hexadecimal and printable text", "Valeurs hexadécimales et texte imprimable"},
        {"structure.Exported data contains the selected bytes as stored.", "L’export reprend les octets stockés du bloc sélectionné."},
        {"structure.PNG signature", "Signature PNG"}, {"structure.Identifies the file as PNG.", "Identifie le format PNG."},
        {"structure.Image header", "En-tête de l’image"}, {"structure.Records dimensions, bit depth and pixel encoding.", "Indique les dimensions, la profondeur et l’encodage des pixels."},
        {"structure.Color palette", "Palette de couleurs"}, {"structure.Lists colors used by indexed pixels.", "Liste les couleurs utilisées par les pixels indexés."},
        {"structure.Compressed pixels", "Pixels compressés"}, {"structure.Contains compressed image data. Consecutive IDAT chunks belong to the same stream.", "Contient des pixels compressés. Les blocs IDAT consécutifs appartiennent au même flux."},
        {"structure.End of PNG", "Fin du PNG"}, {"structure.Marks the end of the PNG stream.", "Marque la fin du flux PNG."},
        {"structure.Text metadata", "Métadonnées textuelles"}, {"structure.Contains text stored by the writing software.", "Contient du texte enregistré par le logiciel d’écriture."},
        {"structure.International text metadata", "Métadonnées textuelles internationales"}, {"structure.Can hold comments or XMP.", "Peut contenir des commentaires ou des métadonnées XMP."},
        {"structure.Compressed text metadata", "Métadonnées textuelles compressées"}, {"structure.Contains a text field compressed by the writing software.", "Contient un champ texte compressé par le logiciel."},
        {"structure.EXIF metadata", "Métadonnées EXIF"}, {"structure.May record camera settings or software. EXIF can be edited.", "Peut indiquer le réglage de l’appareil ou le logiciel. Les EXIF peuvent être modifiés."},
        {"structure.Color profile", "Profil colorimétrique"}, {"structure.Describes how software should reproduce colors.", "Indique aux logiciels comment reproduire les couleurs."},
        {"structure.C2PA container", "Conteneur C2PA"}, {"structure.Contains a provenance manifest. Run C2PA verification to check its signature.", "Contient un manifeste de provenance. L’analyse C2PA vérifie sa signature."},
        {"structure.Image frame (SOF0)", "Définition de l’image (SOF0)"},
        {"structure.Image frame (SOF2)", "Définition de l’image (SOF2)"},
        {"structure.Records the image dimensions and components for baseline JPEG.", "Indique les dimensions et les composantes d’un JPEG séquentiel."},
        {"structure.Records the dimensions and components of a progressive JPEG.", "Indique les dimensions et les composantes d’un JPEG progressif."},
        {"structure.Width", "Largeur"}, {"structure.Height", "Hauteur"}, {"structure.Bits per sample", "Bits par échantillon"},
        {"structure.PNG color type", "Type de couleur PNG"}, {"structure.Comment", "Commentaire"},
        {"structure.Metadata identifier", "Identifiant des métadonnées"},
        {"structure.Declared container size", "Taille déclarée du conteneur"},
        {"structure.Start of JPEG", "Début du JPEG"}, {"structure.Marks the beginning of the JPEG stream.", "Marque le début du flux JPEG."},
        {"structure.JPEG application data", "Données d’application JPEG"}, {"structure.Commonly holds the JFIF header or a thumbnail.", "Contient souvent un en-tête JFIF ou une miniature."},
        {"structure.JPEG metadata", "Métadonnées JPEG"}, {"structure.Often contains EXIF or XMP. Those fields can be edited.", "Contient souvent les EXIF ou les XMP. Ces champs peuvent être modifiés."},
        {"structure.JPEG extra metadata", "Métadonnées JPEG complémentaires"}, {"structure.May carry an ICC profile or information on multiple images.", "Peut contenir un profil ICC ou des informations sur plusieurs images."},
        {"structure.Can carry a C2PA manifest. Verify it before interpreting its declarations.", "Peut contenir un manifeste C2PA. L’analyse de provenance vérifie ses déclarations."},
        {"structure.Quantization tables", "Tables de quantification"}, {"structure.Stores the quantization values used for JPEG compression.", "Contient les valeurs de quantification utilisées par la compression JPEG."},
        {"structure.Huffman tables", "Tables de Huffman"}, {"structure.Defines how compressed JPEG symbols are encoded.", "Décrit l’encodage des symboles JPEG compressés."},
        {"structure.Restart interval", "Intervalle de redémarrage"}, {"structure.Sets the interval between JPEG restart markers.", "Indique l’intervalle entre les marqueurs de redémarrage JPEG."},
        {"structure.Scan header", "En-tête du passage JPEG"}, {"structure.Introduces a scan and identifies the components and coding tables.", "Introduit un passage JPEG et identifie ses composantes et tables de codage."},
        {"structure.Contains the encoded image samples for this scan.", "Contient les échantillons d’image encodés pour ce passage."},
        {"structure.JPEG comment", "Commentaire JPEG"}, {"structure.Contains free-form text stored in the file.", "Contient un texte libre enregistré dans le fichier."},
        {"structure.End of JPEG", "Fin du JPEG"}, {"structure.Marks the end of the JPEG stream.", "Marque la fin du flux JPEG."},
        {"structure.WebP header", "En-tête WebP"}, {"structure.Identifies WebP and records the expected container size.", "Identifie le format WebP et indique la taille déclarée du conteneur."},
        {"structure.Extended WebP header", "En-tête WebP étendu"}, {"structure.Records the canvas size and enabled WebP features.", "Indique les dimensions et les fonctionnalités WebP utilisées."},
        {"structure.Lossy pixels", "Pixels compressés avec pertes"}, {"structure.Contains the lossy WebP image stream.", "Contient les pixels WebP compressés avec pertes."},
        {"structure.Lossless pixels", "Pixels compressés sans perte"}, {"structure.Contains the lossless WebP image stream.", "Contient les pixels WebP compressés sans perte."},
        {"structure.XMP metadata", "Métadonnées XMP"}, {"structure.Contains metadata recorded by the writing software.", "Contient des métadonnées enregistrées par le logiciel."},
        {"structure.Animation frame", "Image d’animation"}, {"structure.Contains a frame record inside an animated WebP.", "Contient une image d’un WebP animé."},
        {"structure.GIF header", "En-tête GIF"}, {"structure.Identifies the GIF file version.", "Identifie la version du GIF."},
        {"structure.Canvas descriptor", "Descripteur du canevas"}, {"structure.Defines the dimensions of the GIF canvas.", "Définit les dimensions du canevas GIF."},
        {"structure.Global palette", "Palette globale"}, {"structure.Lists colors shared by GIF frames.", "Liste les couleurs communes aux images du GIF."},
        {"structure.Frame palette", "Palette de l’image"}, {"structure.Lists colors specific to a GIF frame.", "Liste les couleurs propres à cette image du GIF."},
        {"structure.Frame control", "Contrôle de l’image GIF"}, {"structure.May set delay, transparency or how the frame is replaced.", "Peut indiquer une durée, la transparence ou le mode de remplacement de l’image."},
        {"structure.GIF comment", "Commentaire GIF"}, {"structure.Contains free-form text stored in the GIF.", "Contient un texte libre enregistré dans le GIF."},
        {"structure.Application extension", "Extension d’application"}, {"structure.Holds application data such as animation loop information.", "Peut indiquer comment l’animation boucle."},
        {"structure.Frame descriptor", "Descripteur d’image"}, {"structure.Defines the location and dimensions of a GIF frame.", "Définit la position et les dimensions d’une image du GIF."},
        {"structure.Contains the LZW-encoded pixels of a GIF frame.", "Contient les pixels d’une image GIF compressés en LZW."},
        {"structure.End of GIF", "Fin du GIF"}, {"structure.Marks the end of the GIF stream.", "Marque la fin du flux GIF."},
        {"structure.PNG checksum mismatch at byte", "CRC PNG différent à l’octet"},
        {"structure.PNG chunk extends beyond the file.", "Un bloc PNG dépasse la taille du fichier."},
        {"structure.PNG does not start with IHDR.", "Le premier bloc du PNG devrait être IHDR."},
        {"structure.PNG has no complete IEND chunk.", "Le PNG ne contient pas de bloc final IEND complet."},
        {"structure.Unexpected byte outside JPEG scan data.", "Octet inattendu en dehors des données d’un passage JPEG."},
        {"structure.Invalid or truncated JPEG marker.", "Un marqueur JPEG est invalide ou tronqué."},
        {"structure.Invalid or truncated JPEG segment length.", "La longueur d’un segment JPEG est invalide ou tronquée."},
        {"structure.JPEG has no complete EOI marker.", "Le marqueur de fin JPEG est absent ou incomplet."},
        {"structure.WebP RIFF size is smaller than its header.", "La taille déclarée du WebP est inférieure à celle de son en-tête."},
        {"structure.WebP RIFF container extends beyond the file.", "Le conteneur WebP dépasse la taille du fichier."},
        {"structure.WebP chunk extends beyond the RIFF boundary.", "Un bloc WebP dépasse la limite du conteneur."},
        {"structure.WebP has an incomplete chunk header.", "L’en-tête d’un bloc WebP est incomplet."},
        {"structure.GIF has an incomplete logical screen descriptor.", "Le descripteur du canevas GIF est incomplet."},
        {"structure.GIF color table extends beyond the file.", "Une palette GIF dépasse la taille du fichier."},
        {"structure.GIF has an incomplete data block.", "Un bloc de données GIF est incomplet."},
        {"structure.Unexpected byte between GIF blocks.", "Octet inattendu entre deux blocs GIF."},
        {"structure.GIF has no trailer.", "Le marqueur de fin du GIF est absent."}
    });
}

std::optional<ByteRange> StructureView::draw(const Image* image, const FileInspection* inspection,
                                              std::string_view diagnostic, std::uint64_t revision) {
    cyui::heading(tr("File structure").c_str(), 2);
    if (!image) {
        ImGui::TextWrapped("%s", tr("Open an image to inspect its file structure.").c_str());
        return {};
    }
    const auto bytes = image->bytes();
    cyui::textDim("%s · %.*s · %zu %s", image->name().c_str(), int(format_name(image->format()).size()),
                  format_name(image->format()).data(), bytes.size(), tr("bytes").c_str());
    if (revision_ != revision) {
        revision_ = revision;
        selected_ = cursor_ = 0;
        offset_.fill(0);
        invalid_offset_ = whole_file_ = false;
    }
    if (!inspection) {
        ImGui::TextWrapped("%s", diagnostic.empty()
            ? tr("Block structure is available for PNG, JPEG, WebP and GIF. You can still read the bytes here.").c_str()
            : std::string(diagnostic).c_str());
    } else {
        ImGui::TextWrapped("%s", tr("Select a block to see its purpose and original bytes.").c_str());
    }
    if (inspection && !inspection->warnings.empty()) {
        const auto title = tr("Checks") + " (" + std::to_string(inspection->warnings.size()) + ")###structure-checks";
        if (cyui::beginSection(title.c_str(), false)) {
            const auto max_warnings = std::min<std::size_t>(inspection->warnings.size(), 100);
            for (std::size_t i = 0; i < max_warnings; ++i)
                ImGui::BulletText("%s", localized_warning(inspection->warnings[i]).c_str());
            if (max_warnings < inspection->warnings.size()) cyui::textDim("…");
            cyui::endSection();
        }
    }
    const auto width = ImGui::GetContentRegionAvail().x;
    const bool side_by_side = inspection && width >= cyui::dp(730);
    std::optional<ByteRange> export_request;
    if (inspection) {
        const auto select = [&](std::size_t index, std::size_t offset) {
            selected_ = index;
            cursor_ = offset;
            whole_file_ = invalid_offset_ = false;
            offset_.fill(0);
        };
        if (ImGui::BeginChild("##blocks", {side_by_side ? cyui::dp(280) : 0,
                                            side_by_side ? 0 : cyui::dp(156)}, ImGuiChildFlags_Borders)) {
            cyui::sectionTitle(tr("Blocks").c_str());
            if (inspection->trailing && ImGui::Selectable(label("Bytes after the image").c_str(),
                    selected_ == inspection->segments.size())) select(inspection->segments.size(), inspection->trailing->offset);
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(inspection->segments.size()));
            while (clipper.Step()) {
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                    const cyui::ScopedID scope(i);
                    const auto& block = inspection->segments[static_cast<std::size_t>(i)];
                    const auto* entry = info(block.type);
                    auto caption = entry ? tr(entry->name) : block.type;
                    if (entry && block.type.size() <= 5 && !caption.ends_with(block.type + ")"))
                        caption += " · " + block.type;
                    if (block.checksum_valid == false) caption = "⚠ " + caption;
                    const auto offset = position(block.bytes.offset);
                    const auto start = ImGui::GetCursorScreenPos();
                    const auto row_width = ImGui::GetContentRegionAvail().x;
                    const bool chosen = selected_ == static_cast<std::size_t>(i);
                    if (ImGui::Selectable("##block", chosen))
                        select(static_cast<std::size_t>(i), block.bytes.offset);
                    const auto& palette = cyui::palette();
                    const auto label_width = std::max(1.0f, row_width - ImGui::CalcTextSize(offset.c_str()).x - cyui::dp(10));
                    auto* draw = ImGui::GetWindowDrawList();
                    cyui::clippedText(draw, start, label_width, palette.text, caption.c_str());
                    draw->AddText({start.x + label_width + cyui::dp(6), start.y}, palette.textDim, offset.c_str());
                    if (ImGui::IsItemHovered()) cyui::tooltip((caption + " · " + offset).c_str());
                }
            }
        }
        ImGui::EndChild();
        if (side_by_side) ImGui::SameLine();
    }
    if (ImGui::BeginChild("##byte-inspector", {0, 0}, ImGuiChildFlags_Borders)) {
        const Segment* block = inspection && selected_ < inspection->segments.size() ? &inspection->segments[selected_] : nullptr;
        const auto trailing = inspection && !block ? inspection->trailing : std::optional<ByteRange>{};
        const auto selection = block ? std::optional{block->bytes} : trailing;
        auto range = selection.value_or(ByteRange{0, bytes.size()});
        if (selection) {
            const auto* entry = block ? info(block->type) : nullptr;
            const auto name = entry ? tr(entry->name) : block ? block->type : tr("Bytes after the image");
            cyui::heading(name.c_str(), 3);
            if (block && entry && block->type != name) cyui::textDim("%s", block->type.c_str());
            const auto meaning = entry ? tr(entry->meaning) : trailing ?
                tr("Bytes beyond the format's end or declared boundary. They may be padding or appended data.") : std::string{};
            if (!meaning.empty()) ImGui::TextWrapped("%s", meaning.c_str());
            cyui::textDim("%s %s · %zu %s", tr("Offset").c_str(), position(range.offset).c_str(),
                         range.length, tr("bytes").c_str());
            if (block && block->checksum_valid.has_value()) {
                const bool ok = *block->checksum_valid;
                cyui::badge(tr(ok ? "PNG CRC matches" : "PNG CRC mismatch").c_str(),
                            ok ? cyui::Tone::success : cyui::Tone::warning);
                ImGui::TextWrapped("%s", tr(ok
                    ? "A matching CRC checks the chunk’s integrity. It does not establish who made the file."
                    : "An unexpected CRC can come from corruption or an edit to the file.").c_str());
            }
            if (cyui::button(label("Export block").c_str())) export_request = range;
            if (ImGui::IsItemHovered()) cyui::tooltip(tr("Exported data contains the selected bytes as stored.").c_str());
            ImGui::SameLine();
            if (ImGui::Checkbox(label("Whole file").c_str(), &whole_file_)) {
                offset_.fill(0);
                invalid_offset_ = false;
            }
        }
        if (whole_file_) range = {0, bytes.size()};
        if (range.length > 0 && range.offset <= bytes.size() && range.length <= bytes.size() - range.offset) {
            const auto end = range.offset + range.length;
            cursor_ = std::clamp(cursor_, range.offset, end - 1);
            cyui::divider(6);
            cyui::sectionTitle(tr("Original bytes").c_str());
            cyui::textDim("%s", tr("Hexadecimal and printable text").c_str());
            if (offset_.front() == '\0') std::snprintf(offset_.data(), offset_.size(), "%s", position(cursor_).c_str());
            ImGui::SetNextItemWidth(cyui::dp(145));
            const bool enter = ImGui::InputTextWithHint("##byte-address", "0x00000000",
                offset_.data(), offset_.size(), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine();
            const bool go = cyui::button(label("Go").c_str());
            if (enter || go) {
                const auto parsed = parse_offset(offset_.data());
                invalid_offset_ = !parsed || *parsed < range.offset || *parsed >= end;
                if (!invalid_offset_) cursor_ = *parsed;
            }
            if (invalid_offset_) cyui::textDim("%s", tr("Offset outside the displayed range.").c_str());
            const auto columns = ImGui::GetContentRegionAvail().x >= cyui::dp(580) ? std::size_t{16} : std::size_t{8};
            const auto page = columns * 16;
            const auto advance = [&](std::size_t next) {
                cursor_ = next;
                offset_.fill(0);
                invalid_offset_ = false;
            };
            cyui::textDim("%s – %s", position(cursor_).c_str(),
                          position(cursor_ + std::min(page, end - cursor_) - 1).c_str());
            {
                const cyui::ScopedDisabled disabled(cursor_ == range.offset);
                if (cyui::button(label("Previous bytes").c_str()))
                    advance(cursor_ - std::min(page, cursor_ - range.offset));
            }
            ImGui::SameLine();
            {
                const cyui::ScopedDisabled disabled(end - cursor_ <= page);
                if (cyui::button(label("Next bytes").c_str())) advance(cursor_ + page);
            }
            ImGui::SameLine();
            if (cyui::button(label("Export displayed bytes").c_str()))
                export_request = ByteRange{cursor_, std::min(page, end - cursor_)};
            hex_window(bytes, cursor_, std::min(page, end - cursor_), columns);
        }
        if (inspection && block) {
            bool heading = false;
            for (const auto& field : inspection->fields) {
                if (!field.bytes || field.bytes->offset < block->bytes.offset ||
                    field.bytes->offset - block->bytes.offset >= block->bytes.length) continue;
                if (!heading) {
                    cyui::divider(6);
                    cyui::sectionTitle(tr("Fields").c_str());
                    heading = true;
                }
                ImGui::TextWrapped("%s · %s", field_label(field.name).c_str(), field.value.c_str());
            }
        }
    }
    ImGui::EndChild();
    return export_request;
}

} // namespace cyimagelab::app
