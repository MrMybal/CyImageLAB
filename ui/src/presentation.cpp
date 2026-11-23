#include <cyimagelab/ui/workspace.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <type_traits>

namespace cyimagelab::ui {
namespace {

std::optional<std::size_t> channel(const Pixels& pixels, std::string_view name) {
    const auto found = std::ranges::find(pixels.channel_names, name);
    if (found == pixels.channel_names.end()) return {};
    return static_cast<std::size_t>(found - pixels.channel_names.begin());
}

std::size_t size_field(std::span<const Field> fields, std::string_view key) {
    const auto item = std::ranges::find(fields, key, &Field::name);
    if (item == fields.end() || item->value.empty()) return 0;
    const auto* first = item->value.data();
    const auto* last = first + item->value.size();
    std::size_t value = 0;
    const auto parsed = std::from_chars(first, last, value);
    return parsed.ec == std::errc{} && parsed.ptr == last ? value : 0;
}

} // namespace

RgbaPreview make_image_preview(const Pixels& pixels, std::size_t max_side) {
    if (!max_side || max_side > 8192 || !pixels.width || !pixels.height || !pixels.channels ||
        (!pixels.channel_names.empty() && pixels.channels != pixels.channel_names.size())) {
        throw Error(ErrorCode::invalid_argument, "Invalid preview dimensions or channel layout.");
    }
    RgbaPreview result{};
    const auto scale = std::min(1.0, static_cast<double>(max_side) / std::max(pixels.width, pixels.height));
    result.width = std::max<std::size_t>(1, static_cast<std::size_t>(std::round(pixels.width * scale)));
    result.height = std::max<std::size_t>(1, static_cast<std::size_t>(std::round(pixels.height * scale)));

    auto r = channel(pixels, "R"), g = channel(pixels, "G"), b = channel(pixels, "B");
    auto a = channel(pixels, "A");
    if (pixels.channel_names.empty()) {
        if (pixels.channels >= 3) { r = 0; g = 1; b = 2; }
        if (pixels.channels == 2 || pixels.channels == 4) a = pixels.channels - 1;
    }
    const auto gray = channel(pixels, "Y").value_or(0);
    const std::array color = r && g && b ? std::array{*r, *g, *b} : std::array{gray, gray, gray};
    std::visit([&](const auto& samples) {
        if (pixels.width > samples.size() / pixels.channels / pixels.height ||
            pixels.width * pixels.height * pixels.channels != samples.size()) {
            throw Error(ErrorCode::malformed, "Preview source sample count does not match the raster.");
        }
        using Value = typename std::decay_t<decltype(samples)>::value_type;
        const auto display = [](Value sample) -> std::uint8_t {
            auto value = static_cast<double>(sample);
            if constexpr (std::is_integral_v<Value>) value /= std::numeric_limits<Value>::max();
            if (!std::isfinite(value)) return 0;
            return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
        };
        result.rgba.resize(result.width * result.height * 4);
        for (std::size_t y = 0; y < result.height; ++y) {
            const auto dy = std::min(pixels.height - 1, static_cast<std::size_t>((y + 0.5) * pixels.height / result.height));
            for (std::size_t x = 0; x < result.width; ++x) {
                const auto dx = std::min(pixels.width - 1, static_cast<std::size_t>((x + 0.5) * pixels.width / result.width));
                const auto src = (dy * pixels.width + dx) * pixels.channels;
                const auto dst = (y * result.width + x) * 4;
                for (std::size_t c = 0; c < color.size(); ++c) result.rgba[dst + c] = display(samples[src + color[c]]);
                result.rgba[dst + 3] = a ? display(samples[src + *a]) : 255;
            }
        }
    }, pixels.samples);
    return result;
}

MapView map_view(const Map* map, std::size_t width, std::size_t height, std::uint64_t revision,
                 std::span<const Field> fields) {
    MapView result{map, {}, false, revision};
    if (!map) return result;
    const std::string_view name = map->name;
    result.categorical = name == "wam-message-labels" || name == "safire-source-partition";
    if (!width || !height || !map->width || !map->height) return result;
    constexpr std::array<std::string_view, 18> image_grid{
        "noise-residual", "reference-difference", "jpeg-error-levels", "gpu-noise-residual",
        "gpu-reference-difference", "gpu-jpeg-error-levels", "aligned-luminance-difference",
        "aligned-channel-difference", "aligned-reference-luminance", "aligned-overlap",
        "catnet-manipulation-score", "wam-detection-score", "wam-message-labels", "safire-source-partition",
        "safire-relative-score", "bit-plane", "jpeg-best-quality", "jpeg-error-spread"
    };
    const Region image{0, 0, width, height};
    if (width == map->width && height == map->height && std::ranges::find(image_grid, name) != image_grid.end()) {
        result.placement = image;
    } else if (name == "embedded-preview-difference" ||
               (name.starts_with("embedded.") && name.ends_with(".difference"))) {
        result.placement = image; // Both images were sampled on the same normalized grid.
    } else {
        std::size_t side = 0;
        if (name.starts_with("chromatic-") || name.starts_with("cfa-")) {
            side = size_field(fields, "sensor.tile_side");
        } else if (name.starts_with("gpu-tile-luminance-")) {
            side = size_field(fields, "gpu.tile_side");
            if (!side) side = size_field(fields, "tile.side");
        } else if (name == "jpeg-aligned-double-compression" || name == "jpeg-shifted-grid-support") {
            side = size_field(fields, "jpeg.dct.map_cell_pixels");
        }
        if (side && map->width == 1 + (width - 1) / side && map->height == 1 + (height - 1) / side) {
            result.placement = image;
            result.tile_side = side;
        }
    }
    return result;
}

void register_translations() {
    constexpr std::array translations{
        std::pair{"Image forensics", "Analyse forensique"},
        std::pair{"Open image", "Ouvrir une image"}, std::pair{"Open reference", "Ouvrir une référence"},
        std::pair{"Reference", "Référence"}, std::pair{"Remove reference", "Retirer la référence"},
        std::pair{"Analyze", "Analyser"}, std::pair{"Analysis running", "Analyse en cours"},
        std::pair{"Analysis tasks", "Analyses à lancer"}, std::pair{"Export report", "Exporter le rapport"},
        std::pair{"Viewer", "Visionneuse"}, std::pair{"Image", "Image"}, std::pair{"Map", "Carte"}, std::pair{"Overlay", "Superposition"},
        std::pair{"Fit image", "Ajuster à la vue"}, std::pair{"Annotations", "Annotations"},
        std::pair{"Opacity", "Opacité"}, std::pair{"No image", "Aucune image"},
        std::pair{"Visual comparison. The spectrum cells represent frequencies.",
                  "Comparaison visuelle. Les cellules du spectre représentent des fréquences."},
        std::pair{"Visual comparison. This map has no recorded alignment with the image.",
                  "Comparaison visuelle. L’alignement de cette carte sur l’image est inconnu."},
        std::pair{"Open an image to inspect it.", "Ouvrez une image pour l’examiner."},
        std::pair{"Preview unavailable", "Aperçu indisponible"},
        std::pair{"The application has not supplied an image texture.", "L’application n’a pas fourni de texture."},
        std::pair{"Pixel", "Pixel"}, std::pair{"Cell", "Cellule"}, std::pair{"Samples", "Échantillons"},
        std::pair{"Zoom", "Zoom"}, std::pair{"Labels", "Étiquettes"},
        std::pair{"Results", "Résultats"}, std::pair{"Filter results", "Filtrer les résultats"},
        std::pair{"No report", "Aucun rapport"},
        std::pair{"Analysis results will appear here.", "Les résultats d’analyse apparaîtront ici."},
        std::pair{"No matching results", "Aucun résultat correspondant"},
        std::pair{"Select a result", "Sélectionnez un résultat"},
        std::pair{"Evidence", "Constats"}, std::pair{"Details", "Détails"},
        std::pair{"Output map", "Carte de sortie"}, std::pair{"No map selected", "Aucune carte sélectionnée"},
        std::pair{"Maps", "Cartes"}, std::pair{"Findings", "Constats"}, std::pair{"Description", "Description"},
        std::pair{"No findings for this result.", "Aucun constat pour ce résultat."},
        std::pair{"No fields for this result.", "Aucun champ pour ce résultat."},
        std::pair{"Original file", "Fichier original"}, std::pair{"Format", "Format"}, std::pair{"File size", "Taille du fichier"},
        std::pair{"Bytes", "Octets"}, std::pair{"Score", "Score"}, std::pair{"Field", "Champ"}, std::pair{"Value", "Valeur"},
        std::pair{"Completed", "Terminé"}, std::pair{"Unavailable", "Indisponible"},
        std::pair{"Unsupported", "Non pris en charge"}, std::pair{"Inconclusive", "Non concluant"},
        std::pair{"Failed", "Échec"}, std::pair{"Metadata", "Métadonnées"}, std::pair{"Provenance", "Provenance"},
        std::pair{"Manipulation", "Retouches"}, std::pair{"Camera", "Appareil photo"}, std::pair{"Synthetic image", "Image de synthèse"},
        std::pair{"Hidden data", "Données cachées"}, std::pair{"Barcodes", "Codes-barres"},
        std::pair{"OCR", "OCR"}, std::pair{"Image description", "Description d’image"},
        std::pair{"Forensic signals", "Signaux forensiques"}, std::pair{"Structure", "Structure"},
        std::pair{"Pixel inspection", "Inspection des pixels"}, std::pair{"Advanced forensics", "Forensique avancée"},
        std::pair{"GPU analysis", "Analyse GPU"}, std::pair{"Image registration", "Recalage d’images"},
        std::pair{"JPEG coefficients", "Coefficients JPEG"}, std::pair{"Noise residual", "Résidu de bruit"},
        std::pair{"JPEG error levels", "Écarts de recompression JPEG"}, std::pair{"Reference difference", "Écart avec la référence"},
        std::pair{"No numeric values", "Aucune valeur numérique"}, std::pair{"Bit planes", "Plans de bits"},
        std::pair{"AI vision", "Vision IA"}, std::pair{"Settings", "Réglages"},
        std::pair{"Settings and availability", "Réglages et disponibilité"},
        std::pair{"Configure AI detection", "Configurer la détection IA"},
        std::pair{"AI generation detection", "Détection de génération IA"},
        std::pair{"C2PA credentials", "Certificat de provenance C2PA"}, std::pair{"EXIF metadata", "Métadonnées EXIF"},
        std::pair{"Sensor and lens", "Capteur et objectif"}, std::pair{"Embedded previews", "Aperçus intégrés"},
        std::pair{"Camera comparison", "Comparaison d’appareil photo"}, std::pair{"Text recognition", "Reconnaissance de texte"},
        std::pair{"AI origin undetermined", "Origine IA indéterminée"},
        std::pair{"AI generation declared by C2PA", "Génération IA déclarée par C2PA"},
        std::pair{"AI-assisted editing declared by C2PA", "Retouche assistée par IA déclarée par C2PA"},
        std::pair{"Model indicates possible AI generation", "Le modèle signale une génération IA possible"},
        std::pair{"AI detectors disagree", "Les détecteurs IA divergent"},
        std::pair{"C2PA not checked", "C2PA non vérifié"}, std::pair{"No embedded C2PA credential", "Aucun certificat C2PA intégré"},
        std::pair{"Unverified C2PA credential", "Certificat C2PA non vérifié"}, std::pair{"Invalid C2PA credential", "Certificat C2PA invalide"},
        std::pair{"Valid C2PA credential, untrusted signer", "Certificat C2PA valide, signataire sans confiance établie"},
        std::pair{"Trusted C2PA credential", "Certificat C2PA validé avec signataire de confiance"},
        std::pair{"No AI classifier result", "Aucun résultat de détecteur IA"},
        std::pair{"Raw model scores", "Scores bruts des détecteurs"}, std::pair{"Tool result", "Résultat de l’outil"},
        std::pair{"Extracted bits", "Bits extraits"}, std::pair{"Frequency spectrum", "Spectre fréquentiel"},
        std::pair{"Repeated blocks", "Blocs répétés"}, std::pair{"JPEG quality sweep", "Balayage des qualités JPEG"},
        std::pair{"GPU tile statistics", "Statistiques GPU par tuile"},
        std::pair{"File and provenance", "Fichier et provenance"}, std::pair{"Pixels and edits", "Pixels et retouches"},
        std::pair{"Data and text", "Données et texte"}, std::pair{"AI and description", "IA et description"},
        std::pair{"Reading this result", "Comment lire le résultat"},
        std::pair{"DDA · AI detector", "DDA · Détecteur IA"}, std::pair{"UnivFD · AI detector", "UnivFD · Détecteur IA"},
        std::pair{"Florence-2 · Description and objects", "Florence-2 · Description et objets"},
        std::pair{"Qwen · Description and objects (7B)", "Qwen · Description et objets (7B)"},
        std::pair{"Qwen · Description and objects (32B)", "Qwen · Description et objets (32B)"},
        std::pair{"Tesseract · Text recognition", "Tesseract · Reconnaissance de texte"},
        std::pair{"ZXing · Barcodes", "ZXing · Codes-barres"}, std::pair{"CAT-Net · JPEG regions", "CAT-Net · Régions JPEG"},
        std::pair{"WAM · Watermark search", "WAM · Recherche de filigrane"}, std::pair{"SAFIRE · Image regions", "SAFIRE · Régions de l’image"},
        std::pair{"Reads headers, blocks and available checksums. Format deviations can be caused by encoding or damage.",
                  "Lit les en-têtes, blocs et sommes de contrôle disponibles. Un écart peut venir de l’encodage ou d’un fichier endommagé."},
        std::pair{"Checks the embedded manifest and its signature. Read the validation state before relying on the declared origin.",
                  "Vérifie le manifeste intégré et sa signature. L’état de validation indique le niveau de confiance de l’origine déclarée."},
        std::pair{"Reads metadata recorded in the file. Camera and software fields can be edited.",
                  "Lit les métadonnées du fichier. Les champs de l’appareil et du logiciel peuvent être modifiés."},
        std::pair{"Maps local pixel differences. Lighting, detail, compression and editing can all influence them.",
                  "Cartographie les différences locales. L’éclairage, le détail, la compression et la retouche peuvent tous les influencer."},
        std::pair{"Measures patterns linked to compression and processing. Inspect the maps alongside the original image.",
                  "Mesure les motifs liés à la compression et aux traitements. Examine les cartes avec l’image originale."},
        std::pair{"Measures local color and sensor patterns. Compare supported areas and avoid inferring a specific camera model from these maps.",
                  "Mesure des motifs de couleur et de capteur. Compare les zones bien renseignées. L’identification d’un appareil demande une empreinte de référence."},
        std::pair{"Scores reflect the detector’s response on this image. They are not calibrated probabilities of AI generation.",
                  "Les scores reflètent la réponse du détecteur à cette image. Ce sont des indices à croiser avec les autres résultats."},
        std::pair{"Descriptions and boxes are estimates from a vision model. Select an annotation to locate it in the image.",
                  "La description et les cadres sont estimés par un modèle de vision. Sélectionne une annotation pour la localiser dans l’image."},
        std::pair{"Check whether the pattern or data is consistent across selections. Visible patterns may occur in ordinary encoding.",
                  "Vérifie si le motif ou les données se répètent d’une sélection à l’autre. L’encodage courant peut aussi produire des motifs."},
        std::pair{"This analysis needs a local component. See Settings and analysis availability.",
                  "Cette analyse nécessite un composant local. Consultez les réglages et la disponibilité des analyses."}
    };
    constexpr std::array workbench{
        std::pair{"File blocks, EXIF and embedded fields.", "Blocs du fichier, EXIF et champs intégrés."},
        std::pair{"C2PA content credentials and their signature.", "Certificats de contenu C2PA et leur signature."},
        std::pair{"Pixel maps that can reveal local edits.", "Cartes de pixels pouvant révéler des retouches locales."},
        std::pair{"Comparison with a reference camera fingerprint.", "Comparaison avec l’empreinte d’un appareil de référence."},
        std::pair{"Detectors trained on AI-generated images.", "Détecteurs entraînés sur des images générées par IA."},
        std::pair{"Bit planes and payloads hidden in the pixels.", "Plans de bits et données dissimulées dans les pixels."},
        std::pair{"Decode barcodes and QR codes.", "Décode les codes-barres et les QR codes."},
        std::pair{"Read the text visible in the image.", "Lit le texte visible dans l’image."},
        std::pair{"Describe the scene and locate objects with a local model.", "Décrit la scène et localise les objets avec un modèle local."},
        std::pair{"Compression, sensor and geometry measurements.", "Mesures de compression, de capteur et de géométrie."},
        std::pair{"Bit plane", "Plan de bits"}, std::pair{"Best JPEG quality", "Meilleure qualité JPEG"},
        std::pair{"JPEG error spread", "Dispersion des écarts JPEG"},
        std::pair{"Aligned double compression", "Double compression alignée"},
        std::pair{"Shifted JPEG grid", "Grille JPEG décalée"},
        std::pair{"Aligned luminance difference", "Écart de luminance après recalage"},
        std::pair{"Aligned color difference", "Écart de couleur après recalage"},
        std::pair{"Aligned reference", "Référence recalée"}, std::pair{"Registration overlap", "Recouvrement du recalage"},
        std::pair{"Aligned noise correlation", "Corrélation du bruit après recalage"},
        std::pair{"CAT-Net manipulation score", "Score de manipulation CAT-Net"},
        std::pair{"Watermark detection", "Détection de filigrane"}, std::pair{"Watermark messages", "Messages du filigrane"},
        std::pair{"Source partition", "Partition des sources"}, std::pair{"Source score", "Score des sources"},
        std::pair{"Embedded preview difference", "Écart avec l’aperçu intégré"},
        std::pair{"Chromatic support", "Support chromatique"}, std::pair{"Chromatic residual", "Résidu chromatique"},
        std::pair{"Red shift (X)", "Décalage du rouge (X)"}, std::pair{"Red shift (Y)", "Décalage du rouge (Y)"},
        std::pair{"Blue shift (X)", "Décalage du bleu (X)"}, std::pair{"Blue shift (Y)", "Décalage du bleu (Y)"},
        std::pair{"CFA support", "Support CFA"}, std::pair{"CFA green phase", "Phase verte CFA"},
        std::pair{"Tile mean", "Moyenne par tuile"}, std::pair{"Tile variance", "Variance par tuile"},
        std::pair{"Tile minimum", "Minimum par tuile"}, std::pair{"Tile maximum", "Maximum par tuile"},
        std::pair{"Model mask", "Masque du modèle"}, std::pair{"DCTR projection", "Projection DCTR"},
        std::pair{"Image, analysis map, map over the image, or reference", "Image, carte d’analyse, carte superposée ou référence"},
        std::pair{"Zoom out (-)", "Zoom arrière (-)"}, std::pair{"Zoom in (+)", "Zoom avant (+)"},
        std::pair{"Actual pixels (1)", "Pixels réels (1)"}, std::pair{"Fit image (F)", "Ajuster à la vue (F)"},
        std::pair{"Show annotations and findings", "Afficher les annotations et les constats"},
        std::pair{"Wheel: zoom   Middle drag: pan   Double click: fit", "Molette : zoom   Bouton du milieu : déplacer   Double-clic : ajuster"},
        std::pair{"Drag to resize. Double click restores the width.", "Glisser pour redimensionner. Double-clic pour rétablir la largeur."},
        std::pair{"No report yet", "Aucun rapport pour l’instant"},
        std::pair{"Run an analysis to list its results.", "Lancez une analyse pour afficher ses résultats."},
        std::pair{"maps", "cartes"}, std::pair{"findings", "constats"},
        std::pair{"Located in the image", "Localisé dans l’image"}, std::pair{"Located in the file", "Localisé dans le fichier"},
        std::pair{"Box", "Cadre"}, std::pair{"Mask", "Masque"}, std::pair{"Point", "Point"}, std::pair{"Label", "Étiquette"},
        std::pair{"Inspect its maps in the viewer.", "Examinez ses cartes dans la visionneuse."},
        std::pair{"Filter fields", "Filtrer les champs"}, std::pair{"No matching fields", "Aucun champ correspondant"},
        std::pair{"Copy value", "Copier la valeur"}, std::pair{"Copy field and value", "Copier le champ et la valeur"},
        std::pair{"Right click a row to copy its value.", "Clic droit sur un champ pour copier sa valeur."},
        std::pair{"Name", "Nom"}, std::pair{"bytes", "octets"}, std::pair{"Copy", "Copier"},
        std::pair{"Its findings, fields and maps appear here.", "Ses constats, champs et cartes s’affichent ici."},
        std::pair{"Fields", "Champs"}, std::pair{"File", "Fichier"},
        std::pair{"Analyses to run", "Analyses à lancer"}, std::pair{"All", "Toutes"},
        std::pair{"Recommended", "Recommandées"}, std::pair{"None", "Aucune"},
        std::pair{"Metadata, provenance, manipulation, AI detection and forensic signals.",
                  "Métadonnées, provenance, retouches, détection IA et signaux forensiques."},
        std::pair{"Setup needed", "À configurer"}, std::pair{"Signer", "Signataire"},
        std::pair{"AI detectors", "Détecteurs IA"},
        std::pair{"Raw detector scores, not calibrated probabilities.", "Scores bruts des détecteurs, non des probabilités calibrées."},
        std::pair{"No result yet", "Aucun résultat pour l’instant"},
        std::pair{"Compare", "Comparer"}, std::pair{"Side by side", "Côte à côte"}, std::pair{"Curtain", "Rideau"},
        std::pair{"Blink", "Clignotement"}, std::pair{"Layer compared with the image", "Calque comparé à l’image"},
        std::pair{"Image versus", "Image contre"}, std::pair{"Resume blinking", "Reprendre le clignotement"},
        std::pair{"Pause blinking", "Mettre le clignotement en pause"},
        std::pair{"The reference is stretched to the image size. Pixels do not correspond one to one.",
                  "La référence est étirée à la taille de l’image. Les pixels ne correspondent pas un à un."},
        std::pair{"Image, analysis map, map over the image, reference, or a comparison of two layers",
                  "Image, carte d’analyse, carte superposée, référence ou comparaison de deux calques"},
        std::pair{"Drag across the image to move the curtain.", "Glissez sur l’image pour déplacer le rideau."},
        std::pair{"Click the image to switch between A and B.", "Cliquez sur l’image pour passer de A à B."}
    };
    cyui::TranslationCatalog french;
    for (const auto& [en, fr] : translations) french.emplace(std::string{"cyimagelab."} + en, fr);
    for (const auto& [en, fr] : workbench) french.emplace(std::string{"cyimagelab."} + en, fr);
    cyui::registerTranslations("fr", french);
}

} // namespace cyimagelab::ui
