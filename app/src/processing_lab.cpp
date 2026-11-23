#include "processing_lab.hpp"

#include <cyui/Core.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <future>

namespace cyimagelab::app {
namespace {

constexpr std::size_t preview_side = 4096;

std::string tr(const char* value) { return cyui::tr((std::string("proc.") + value).c_str(), value); }
std::string label(const char* value) { return cyui::trLabel((std::string("proc.") + value).c_str(), value); }

struct Request {
    LabMode mode = LabMode::filters;
    std::vector<FilterStep> steps;
    std::shared_ptr<const CompiledShader> shader;
    std::vector<float> values;
    bool after_filters = false;
    std::uint64_t source_revision = 0;

    bool operator==(const Request&) const = default;
};

struct Outcome {
    Request request;
    std::shared_ptr<const RgbaImage> source;
    std::optional<ui::RgbaPreview> preview;
    std::shared_ptr<const Pixels> pixels;
    Histogram histogram;
    bool reduced = false, shader_reduced = false;
    double milliseconds = 0;
    std::string error;
};

struct Compiled {
    std::shared_ptr<const CompiledShader> shader;
    std::string error;
};

bool any_enabled(std::span<const FilterStep> steps) {
    return std::ranges::any_of(steps, &FilterStep::enabled);
}

RgbaImage process(const Request& request, RgbaImage image) {
    if (request.mode == LabMode::filters || request.after_filters) apply_filters(image, request.steps);
    if (request.mode == LabMode::shader) return run_user_shader(*request.shader, image, request.values).image;
    return image;
}

Outcome run(Request request, std::shared_ptr<const Pixels> pixels, std::shared_ptr<const RgbaImage> cache) {
    Outcome outcome;
    try {
        const auto start = std::chrono::steady_clock::now();
        if (!cache) cache = std::make_shared<const RgbaImage>(to_rgba(*pixels, preview_side));
        outcome.source = cache;
        auto image = *cache;
        if (request.mode == LabMode::filters || request.after_filters) apply_filters(image, request.steps);
        if (request.mode == LabMode::shader) {
            auto shaded = run_user_shader(*request.shader, image, request.values);
            image = std::move(shaded.image);
            outcome.shader_reduced = shaded.reduced;
        }
        outcome.reduced = image.width != pixels->width || image.height != pixels->height;
        outcome.histogram = histogram(image);
        ui::RgbaPreview preview{image.width, image.height, to_rgba8(image)};
        if (!outcome.reduced) {
            Pixels exact;
            exact.width = image.width;
            exact.height = image.height;
            exact.channels = 4;
            exact.channel_names = {"R", "G", "B", "A"};
            exact.samples = preview.rgba;
            exact.decoder = "processing";
            exact.format = "rgba8";
            outcome.pixels = std::make_shared<const Pixels>(std::move(exact));
        }
        outcome.preview = std::move(preview);
        outcome.milliseconds = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    } catch (const std::exception& error) {
        outcome.error = error.what();
        outcome.preview.reset();
    }
    outcome.request = std::move(request);
    return outcome;
}

int resize_string(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* text = static_cast<std::string*>(data->UserData);
        text->resize(static_cast<std::size_t>(data->BufTextLen));
        data->Buf = text->data();
    }
    return 0;
}

std::string number(float value, const char* format) {
    char buffer[48]{};
    std::snprintf(buffer, sizeof buffer, format, value);
    return buffer;
}

std::string describe_step(const FilterStep& step) {
    const auto& info = filter_info(step.kind);
    std::string text = tr(info.name);
    std::vector<std::string> parts;
    if (info.option_count) parts.push_back(tr(info.options[static_cast<std::size_t>(std::clamp(step.option, 0, static_cast<int>(info.option_count) - 1))]));
    for (std::size_t i = 0; i < info.parameter_count; ++i) {
        const auto& parameter = info.parameters[i];
        std::string format = parameter.format;
        if (const auto unit = format.find(' '); unit != std::string::npos) format.resize(unit);
        parts.push_back(tr(parameter.name) + " " + number(step.values[i], format.c_str()));
    }
    if (info.flag_name && step.flag) parts.push_back(tr(info.flag_name));
    if (!parts.empty()) {
        text += " (";
        for (std::size_t i = 0; i < parts.size(); ++i) text += (i ? ", " : "") + parts[i];
        text += ")";
    }
    return text;
}

std::string describe_chain(std::span<const FilterStep> steps) {
    std::string text;
    for (const auto& step : steps) {
        if (!step.enabled) continue;
        if (!text.empty()) text += " → ";
        text += describe_step(step);
    }
    return text;
}

std::string short_digest(const std::string& code) {
    return Image(std::vector<std::uint8_t>(code.begin(), code.end()), "shader").digest().substr(0, 16);
}

} // namespace

void register_processing_translations() {
    cyui::registerTranslations("fr", {
        // Filters.
        {"proc.Levels", "Niveaux"}, {"proc.Set the black point, white point and midtones.", "Règle le point noir, le point blanc et les tons moyens."},
        {"proc.Raising the black point or lowering the white point stretches the remaining range. Shadows and highlights reveal detail that a flat display hides.",
         "Relever le point noir ou abaisser le point blanc étire la plage restante. Les ombres et les hautes lumières révèlent des détails qu’un affichage normal masque."},
        {"proc.Black point", "Point noir"}, {"proc.White point", "Point blanc"}, {"proc.Gamma", "Gamma"},
        {"proc.Above 1 brightens the midtones.", "Au-dessus de 1, les tons moyens s’éclaircissent."},
        {"proc.Brightness and contrast", "Luminosité et contraste"},
        {"proc.Adjust brightness, contrast and color saturation.", "Ajuste la luminosité, le contraste et la saturation des couleurs."},
        {"proc.Strong contrast separates close tones. It also amplifies compression noise, so compare with the original.",
         "Un fort contraste sépare des tons proches. Il amplifie aussi le bruit de compression : compare avec l’original."},
        {"proc.Brightness", "Luminosité"}, {"proc.Contrast", "Contraste"}, {"proc.Saturation", "Saturation"},
        {"proc.Invert", "Inverser"}, {"proc.Replace each value by its complement.", "Remplace chaque valeur par son complément."},
        {"proc.Inverted tones can make faint dark structures easier to see.", "Les tons inversés rendent parfois plus visibles des structures sombres et ténues."},
        {"proc.Histogram equalization", "Égalisation d’histogramme"},
        {"proc.Spread the luminance over the full range, globally or by region (CLAHE).", "Répartit la luminance sur toute la plage, globalement ou par région (CLAHE)."},
        {"proc.Equalization reveals texture in flat areas. Adaptive mode works by tile, so compare neighboring regions of similar content only.",
         "L’égalisation révèle la texture des zones uniformes. Le mode adaptatif travaille par tuile : ne compare que des régions voisines de contenu semblable."},
        {"proc.Tiles", "Tuiles"}, {"proc.Number of regions per side in adaptive mode.", "Nombre de régions par côté en mode adaptatif."},
        {"proc.Clip limit", "Limite d’écrêtage"}, {"proc.Lower values limit noise amplification in adaptive mode.", "Une valeur basse limite l’amplification du bruit en mode adaptatif."},
        {"proc.Mode", "Mode"}, {"proc.Global", "Global"}, {"proc.Adaptive (CLAHE)", "Adaptatif (CLAHE)"},
        {"proc.Channel isolation", "Isolation de canal"},
        {"proc.Show a single channel of an RGB, YCbCr, HSV or Lab decomposition.", "Affiche un seul canal d’une décomposition RVB, YCbCr, TSV ou Lab."},
        {"proc.Edits often survive in one channel only: chroma channels show color retouching, and alpha shows hidden transparency.",
         "Une retouche se voit souvent dans un seul canal : les canaux de chrominance montrent les retouches de couleur, l’alpha une transparence cachée."},
        {"proc.Channel", "Canal"}, {"proc.Red", "Rouge"}, {"proc.Green", "Vert"}, {"proc.Blue", "Bleu"}, {"proc.Alpha", "Alpha"},
        {"proc.Luma (Y)", "Luminance (Y)"}, {"proc.Blue chroma (Cb)", "Chrominance bleue (Cb)"}, {"proc.Red chroma (Cr)", "Chrominance rouge (Cr)"},
        {"proc.Hue", "Teinte"}, {"proc.Value", "Valeur"}, {"proc.Lightness (L*)", "Clarté (L*)"},
        {"proc.Green–red (a*)", "Vert–rouge (a*)"}, {"proc.Blue–yellow (b*)", "Bleu–jaune (b*)"}, {"proc.Stretch contrast", "Étirer le contraste"},
        {"proc.Edge detection", "Détection de contours"}, {"proc.Highlight luminance edges with a derivative operator.", "Fait ressortir les contours de luminance avec un opérateur de dérivée."},
        {"proc.Pasted objects can show edges that are sharper, softer or doubled compared with the rest of the scene.",
         "Un objet collé peut avoir des contours plus nets, plus doux ou doublés que le reste de la scène."},
        {"proc.Gain", "Gain"}, {"proc.Operator", "Opérateur"}, {"proc.Laplacian", "Laplacien"},
        {"proc.Luminance gradient", "Gradient de luminance"},
        {"proc.Color each pixel by the direction and strength of the luminance change.", "Colore chaque pixel selon la direction et la force de la variation de luminance."},
        {"proc.Red and green encode the horizontal and vertical direction, blue the strength. Light from one source gives a consistent pattern across the scene.",
         "Le rouge et le vert codent la direction horizontale et verticale, le bleu la force. Une seule source de lumière donne un motif cohérent sur toute la scène."},
        {"proc.Gaussian blur", "Flou gaussien"}, {"proc.Smooth the image with a Gaussian kernel.", "Lisse l’image avec un noyau gaussien."},
        {"proc.Blurring removes fine noise. Combined with Sharpen or Noise it isolates a frequency band.",
         "Le flou supprime le bruit fin. Combiné à Accentuer ou Bruit, il isole une bande de fréquences."},
        {"proc.Radius", "Rayon"},
        {"proc.Median filter", "Filtre médian"}, {"proc.Replace each value by the median of its neighborhood.", "Remplace chaque valeur par la médiane de son voisinage."},
        {"proc.The median removes isolated noise while keeping edges.", "La médiane supprime le bruit isolé tout en gardant les contours."},
        {"proc.Noise extraction", "Extraction du bruit"},
        {"proc.Subtract a median-filtered copy and amplify the remainder.", "Soustrait une copie filtrée par médiane et amplifie le reste."},
        {"proc.The remainder is the sensor and compression noise. A region with different noise, smoother or coarser, may come from another source or was retouched.",
         "Le reste est le bruit du capteur et de la compression. Une région au bruit différent, plus lisse ou plus grossier, peut venir d’une autre source ou avoir été retouchée."},
        {"proc.Luminance only", "Luminance seule"},
        {"proc.Sharpen", "Accentuer"}, {"proc.Increase local contrast with an unsharp mask.", "Augmente le contraste local avec un masque flou."},
        {"proc.Sharpening makes fine detail visible. It also creates halos along edges.", "L’accentuation rend visibles les détails fins. Elle crée aussi des halos le long des contours."},
        {"proc.Amount", "Intensité"},
        {"proc.Principal components", "Composantes principales"},
        {"proc.Project colors on a principal axis of the image's color distribution.", "Projette les couleurs sur un axe principal de leur distribution dans l’image."},
        {"proc.The first component carries most of the brightness. The others concentrate subtle color differences, where retouched areas often stand out.",
         "La première composante porte l’essentiel de la luminosité. Les autres concentrent les faibles écarts de couleur, où les zones retouchées ressortent souvent."},
        {"proc.Component", "Composante"}, {"proc.First", "Première"}, {"proc.Second", "Deuxième"}, {"proc.Third", "Troisième"},
        {"proc.Absolute value", "Valeur absolue"},
        {"proc.False color", "Fausses couleurs"}, {"proc.Map luminance to a color scale.", "Associe la luminance à une échelle de couleurs."},
        {"proc.The eye separates hues better than grays: near-identical levels become distinct colors.",
         "L’œil distingue mieux les teintes que les gris : des niveaux presque identiques deviennent des couleurs distinctes."},
        {"proc.Minimum", "Minimum"}, {"proc.Maximum", "Maximum"}, {"proc.Palette", "Palette"}, {"proc.Rainbow", "Arc-en-ciel"},
        {"proc.Heat", "Chaleur"}, {"proc.Blue–red", "Bleu–rouge"},
        {"proc.Posterize", "Isohélie"}, {"proc.Reduce each channel to a few levels.", "Réduit chaque canal à quelques niveaux."},
        {"proc.Contours between levels follow smooth gradients. A broken contour can reveal a local edit or a seam.",
         "Les contours entre niveaux suivent les dégradés. Un contour brisé peut révéler une retouche locale ou un raccord."},
        {"proc.Threshold", "Seuil"}, {"proc.Turn the luminance into black and white at a chosen level.", "Convertit la luminance en noir et blanc au niveau choisi."},
        {"proc.A threshold isolates shapes such as text, stamps or a mask.", "Un seuil isole des formes comme un texte, un tampon ou un masque."},
        {"proc.Level", "Niveau"},
        // Presets.
        {"proc.Reveal shadows", "Révéler les ombres"}, {"proc.Brighten dark areas strongly to show what they contain.", "Éclaircit fortement les zones sombres pour montrer leur contenu."},
        {"proc.Reveal highlights", "Révéler les hautes lumières"}, {"proc.Darken bright areas to show detail in light zones.", "Assombrit les zones claires pour montrer leurs détails."},
        {"proc.Local contrast", "Contraste local"}, {"proc.Adaptive equalization for texture in flat areas.", "Égalisation adaptative pour la texture des zones uniformes."},
        {"proc.Noise analysis", "Analyse du bruit"}, {"proc.Isolate the noise and compare its texture across regions.", "Isole le bruit pour comparer sa texture d’une région à l’autre."},
        {"proc.Edges", "Contours"}, {"proc.Compare the sharpness of object outlines.", "Compare la netteté des contours des objets."},
        {"proc.Check that light direction is consistent.", "Vérifie la cohérence de la direction de la lumière."},
        {"proc.Color components", "Composantes de couleur"}, {"proc.Second principal component, for subtle color differences.", "Deuxième composante principale, pour les faibles écarts de couleur."},
        {"proc.Red chroma in false color", "Chrominance rouge en fausses couleurs"},
        {"proc.Chroma channel stretched and shown on a color scale.", "Canal de chrominance étiré et affiché sur une échelle de couleurs."},
        {"proc.Smooth gradients", "Dégradés"}, {"proc.Posterized luminance: contours should follow gradients without breaks.",
         "Luminance en isohélie : les contours doivent suivre les dégradés sans rupture."},
        // Shader templates.
        {"proc.Sobel edges", "Contours de Sobel"}, {"proc.Edge strength of the luminance.", "Force des contours de la luminance."},
        {"proc.Black point, white point and gamma.", "Point noir, point blanc et gamma."},
        {"proc.Noise residual", "Résidu de bruit"}, {"proc.Difference between each pixel and the mean of its neighborhood.", "Écart entre chaque pixel et la moyenne de son voisinage."},
        {"proc.Color amplification", "Amplification des couleurs"}, {"proc.Amplify the distance of each color from its gray level.", "Amplifie l’écart de chaque couleur à son niveau de gris."},
        {"proc.JPEG 8x8 grid", "Grille JPEG 8×8"}, {"proc.Draw the JPEG block grid over the image to check its alignment.", "Trace la grille des blocs JPEG sur l’image pour vérifier son alignement."},
        {"proc.Minimal example: the complement of each color.", "Exemple minimal : le complément de chaque couleur."},
        // Interface.
        {"proc.Presets", "Préréglages"}, {"proc.Apply a preset", "Appliquer un préréglage"}, {"proc.Filter chain", "Chaîne de filtres"},
        {"proc.Add a filter", "Ajouter un filtre"}, {"proc.Clear", "Tout retirer"}, {"proc.Move up", "Monter"}, {"proc.Move down", "Descendre"},
        {"proc.Remove", "Retirer"}, {"proc.Enabled", "Activé"},
        {"proc.Filters run from top to bottom. Add one, or start from a preset.", "Les filtres s’appliquent de haut en bas. Ajoutez-en un ou partez d’un préréglage."},
        {"proc.Export processed image (PNG)", "Exporter l’image traitée (PNG)"},
        {"proc.How to read the result", "Comment lire le résultat"},
        {"proc.Open an image to process it.", "Ouvrez une image pour la traiter."},
        {"proc.Processing", "Traitement en cours"}, {"proc.Processed", "Traité"}, {"proc.Original", "Original"},
        {"proc.Preview reduced to", "Aperçu réduit à"}, {"proc.The PNG export is computed at full resolution.", "L’export PNG est calculé en pleine résolution."},
        {"proc.The GPU could not hold the image: the shader ran on a reduced copy.", "Le GPU ne pouvait pas contenir l’image : le shader a été exécuté sur une copie réduite."},
        {"proc.No processing result yet.", "Aucun résultat de traitement pour l’instant."},
        {"proc.Mean luma", "Luminance moyenne"}, {"proc.clipped black", "noirs écrêtés"}, {"proc.clipped white", "blancs écrêtés"},
        {"proc.Filters", "Filtres"}, {"proc.Shader", "Shader"}, {"proc.after the filters", "après les filtres"},
        {"proc.Language", "Langage"}, {"proc.Template", "Modèle"}, {"proc.Load a template", "Charger un modèle"},
        {"proc.Open…", "Ouvrir…"}, {"proc.Save…", "Enregistrer…"}, {"proc.Compile and run (Ctrl+B)", "Compiler et exécuter (Ctrl+B)"},
        {"proc.Compiling", "Compilation"}, {"proc.Modified since the last compilation", "Modifié depuis la dernière compilation"},
        {"proc.Parameters", "Paramètres"}, {"proc.Declare sliders with // @param name minimum maximum default.",
                                          "Déclarez des curseurs avec // @param nom minimum maximum défaut."},
        {"proc.Apply after the filter chain", "Appliquer après la chaîne de filtres"},
        {"proc.The shader receives the result of the filter chain instead of the original.", "Le shader reçoit le résultat de la chaîne de filtres au lieu de l’original."},
        {"proc.Compiler", "Compilateur"},
        {"proc.Custom shaders need Vulkan compute and glslang. Set the glslang path in Settings.",
         "Les shaders personnalisés nécessitent le calcul Vulkan et glslang. Indiquez le chemin de glslang dans les réglages."},
        {"proc.Open settings", "Ouvrir les réglages"},
        {"proc.The code was kept as is: check it uses the syntax of the chosen language.",
         "Le code a été conservé tel quel : vérifiez qu’il utilise la syntaxe du langage choisi."},
        {"proc.Writing a shader", "Écrire un shader"},
        {"proc.Define process(p), which returns the RGBA color of pixel p, with values from 0 to 1. load(p) reads the source pixel, clamped at the borders. luma(c), image_width() and image_height() are also available.",
         "Définissez process(p), qui renvoie la couleur RVBA du pixel p, avec des valeurs de 0 à 1. load(p) lit le pixel source, borné aux bords. luma(c), image_width() et image_height() sont aussi disponibles."},
        {"proc.Each // @param line adds a slider. Moving a slider reruns the shader without recompiling it.",
         "Chaque ligne // @param ajoute un curseur. Déplacer un curseur relance le shader sans le recompiler."},
        {"proc.Compile the shader to see its result.", "Compilez le shader pour voir son résultat."},
        {"proc.The shader ran on", "Le shader a été exécuté sur"},
        {"proc.Compiled", "Compilé"}, {"proc.IMAGE PROCESSING", "TRAITEMENT D’IMAGE"},
        {"proc.Examination filters", "Filtres d’examen"}, {"proc.Custom shader", "Shader personnalisé"},
        {"proc.Chain adjustable filters. The result updates as you move a setting.",
         "Enchaînez des filtres réglables. Le résultat se met à jour quand vous bougez un réglage."},
        {"proc.Write a compute shader in GLSL or HLSL. It runs on the GPU for each pixel.",
         "Écrivez un shader de calcul en GLSL ou en HLSL. Il s’exécute sur le GPU pour chaque pixel."},
    });
}

struct ProcessingLab::Impl {
    std::vector<FilterStep> steps;
    std::string code;
    ShaderLanguage language = ShaderLanguage::glsl;
    std::size_t template_index = 0;
    bool language_note = false;
    std::shared_ptr<const CompiledShader> compiled;
    std::vector<float> values;
    bool after_filters = false;
    std::future<Compiled> compiling;
    std::string compile_error;
    bool language_initialized = false;

    std::future<Outcome> job;
    std::optional<Request> attempted;
    std::shared_ptr<const RgbaImage> cache;
    std::uint64_t cache_revision = 0;
    std::optional<Outcome> shown;
    std::string error;
    std::uint64_t revision = 0;

    void collect() {
        if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto outcome = job.get();
            if (outcome.source) {
                cache = outcome.source;
                cache_revision = outcome.request.source_revision;
            }
            error = outcome.error;
            if (outcome.error.empty()) shown = std::move(outcome);
            else shown.reset();
            ++revision;
        }
        if (compiling.valid() && compiling.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto result = compiling.get();
            compile_error = result.error;
            if (result.shader) {
                std::vector<float> next;
                for (const auto& parameter : result.shader->parameters) {
                    float value = parameter.initial;
                    if (compiled) {
                        const auto& old = compiled->parameters;
                        const auto found = std::ranges::find(old, parameter.name, &ShaderParameter::name);
                        if (found != old.end() && static_cast<std::size_t>(found - old.begin()) < values.size())
                            value = std::clamp(values[static_cast<std::size_t>(found - old.begin())], parameter.minimum, parameter.maximum);
                    }
                    next.push_back(value);
                }
                compiled = std::move(result.shader);
                values = std::move(next);
            }
        }
    }

    void clear_shown() {
        if (shown || !error.empty()) {
            shown.reset();
            error.clear();
            ++revision;
        }
    }

    // Starts the next run when the requested processing differs from the last one started.
    void schedule(const std::shared_ptr<const Pixels>& source, std::uint64_t source_revision, LabMode mode) {
        if (!source) {
            attempted.reset();
            clear_shown();
            return;
        }
        if (shown && shown->request.source_revision != source_revision) clear_shown();
        Request request{mode, steps, mode == LabMode::shader ? compiled : nullptr,
                        mode == LabMode::shader ? values : std::vector<float>{}, mode == LabMode::shader && after_filters,
                        source_revision};
        if (mode == LabMode::filters && !any_enabled(steps)) {
            attempted.reset();
            clear_shown();
            return;
        }
        if (mode == LabMode::shader && !compiled) {
            attempted.reset();
            clear_shown();
            return;
        }
        if (mode == LabMode::shader && !request.after_filters) request.steps.clear();
        if (job.valid() || (attempted && *attempted == request)) return;
        attempted = request;
        auto reuse = cache_revision == source_revision ? cache : nullptr;
        job = std::async(std::launch::async, run, std::move(request), source, std::move(reuse));
    }

    void draw_filters(const std::shared_ptr<const Pixels>& source, LabActions& actions, bool busy);
    void draw_shader(const WorkspaceEngine& runtime, LabActions& actions, bool busy);
    void draw_status(const std::shared_ptr<const Pixels>& source, LabMode mode);
};

ProcessingLab::ProcessingLab() : impl_(std::make_unique<Impl>()) {
    impl_->code = shader_templates().front().glsl;
}

ProcessingLab::~ProcessingLab() {
    if (impl_->job.valid()) impl_->job.wait();
    if (impl_->compiling.valid()) impl_->compiling.wait();
}

void ProcessingLab::Impl::draw_filters(const std::shared_ptr<const Pixels>& source, LabActions& actions, bool busy) {
    const auto presets = filter_presets();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##preset", tr("Apply a preset").c_str())) {
        for (std::size_t i = 0; i < presets.size(); ++i) {
            const cyui::ScopedID id(static_cast<int>(i));
            if (ImGui::Selectable(tr(presets[i].name).c_str())) steps = presets[i].steps;
            if (ImGui::IsItemHovered()) cyui::tooltip(tr(presets[i].help).c_str());
        }
        ImGui::EndCombo();
    }
    cyui::space(4);
    cyui::overline(tr("Filter chain").c_str());
    if (steps.empty()) {
        const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
        ImGui::TextWrapped("%s", tr("Filters run from top to bottom. Add one, or start from a preset.").c_str());
    }
    std::optional<std::size_t> remove, up, down;
    for (std::size_t i = 0; i < steps.size(); ++i) {
        auto& step = steps[i];
        const auto& info = filter_info(step.kind);
        const cyui::ScopedID id(static_cast<int>(i));
        if (cyui::beginCard("##step")) {
            const auto row_end = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
            ImGui::Checkbox("##enabled", &step.enabled);
            if (ImGui::IsItemHovered()) cyui::tooltip(tr("Enabled").c_str());
            ImGui::SameLine();
            {
                const cyui::ScopedFont bold(cyui::boldFont());
                const cyui::ScopedColor colour(ImGuiCol_Text, step.enabled ? cyui::palette().text : cyui::palette().textFaint);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted((std::to_string(i + 1) + ". " + tr(info.name)).c_str());
            }
            if (ImGui::IsItemHovered()) cyui::tooltip(tr(info.help).c_str());
            const auto buttons = 3 * ImGui::GetFrameHeight() + 2 * cyui::dp(2);
            ImGui::SameLine(std::max(ImGui::GetCursorPosX(), row_end - buttons));
            {
                const cyui::ScopedDisabled first(i == 0);
                if (cyui::iconButton(cyui::icon::chevronUp, tr("Move up").c_str())) up = i;
            }
            ImGui::SameLine(0, cyui::dp(2));
            {
                const cyui::ScopedDisabled last(i + 1 == steps.size());
                if (cyui::iconButton(cyui::icon::chevronDown, tr("Move down").c_str())) down = i;
            }
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::trash, tr("Remove").c_str())) remove = i;

            if (step.enabled && (info.option_count || info.parameter_count || info.flag_name) &&
                cyui::beginProperties("##parameters", 104)) {
                if (info.option_count) {
                    cyui::property(tr(info.option_name).c_str());
                    std::vector<std::string> names;
                    std::vector<const char*> labels;
                    for (std::size_t k = 0; k < info.option_count; ++k) names.push_back(tr(info.options[k]));
                    for (const auto& name : names) labels.push_back(name.c_str());
                    ImGui::SetNextItemWidth(-1);
                    cyui::combo("##option", &step.option, labels.data(), static_cast<int>(labels.size()));
                }
                for (std::size_t k = 0; k < info.parameter_count; ++k) {
                    const auto& parameter = info.parameters[k];
                    const auto help = parameter.help ? tr(parameter.help) : std::string{};
                    cyui::property(tr(parameter.name).c_str(), parameter.help ? help.c_str() : nullptr);
                    ImGui::SetNextItemWidth(-1);
                    const cyui::ScopedID slider(static_cast<int>(k));
                    cyui::sliderBar("##value", &step.values[k], parameter.minimum, parameter.maximum, parameter.format);
                    if (std::string_view(parameter.format).find(".0f") != std::string_view::npos) step.values[k] = std::round(step.values[k]);
                    step.values[k] = std::clamp(step.values[k], parameter.minimum, parameter.maximum);
                }
                if (info.flag_name) {
                    cyui::property(tr(info.flag_name).c_str());
                    cyui::toggleSwitch("##flag", &step.flag);
                }
                cyui::endProperties();
            }
        }
        cyui::endCard();
    }
    if (remove) steps.erase(steps.begin() + static_cast<std::ptrdiff_t>(*remove));
    if (up) std::swap(steps[*up], steps[*up - 1]);
    if (down) std::swap(steps[*down], steps[*down + 1]);

    const auto half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (cyui::iconTextButton(cyui::icon::add, label("Add a filter").c_str(), cyui::Variant::secondary, {half, 0}))
        ImGui::OpenPopup("##add-filter");
    ImGui::SameLine();
    {
        const cyui::ScopedDisabled empty(steps.empty());
        if (cyui::iconTextButton(cyui::icon::close, label("Clear").c_str(), cyui::Variant::ghost, {-1, 0})) steps.clear();
    }
    if (ImGui::BeginPopup("##add-filter")) {
        for (const auto& info : filter_catalog()) {
            const cyui::ScopedID id(static_cast<int>(info.kind));
            if (ImGui::Selectable(tr(info.name).c_str())) steps.push_back(make_filter_step(info.kind));
            if (ImGui::IsItemHovered()) cyui::tooltip(tr(info.help).c_str());
        }
        ImGui::EndPopup();
    }

    cyui::space(6);
    draw_status(source, LabMode::filters);
    {
        const cyui::ScopedDisabled disabled(busy || !shown || shown->request.mode != LabMode::filters);
        actions.export_png = cyui::primaryButton(label("Export processed image (PNG)").c_str(), {-1, 0});
    }
    if (any_enabled(steps)) {
        cyui::space(6);
        if (cyui::beginSection(label("How to read the result").c_str())) {
            std::vector<FilterKind> seen;
            for (const auto& step : steps) {
                if (!step.enabled || std::ranges::find(seen, step.kind) != seen.end()) continue;
                seen.push_back(step.kind);
                const auto& info = filter_info(step.kind);
                {
                    const cyui::ScopedFont bold(cyui::boldFont());
                    ImGui::TextUnformatted(tr(info.name).c_str());
                }
                const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
                ImGui::TextWrapped("%s", tr(info.read).c_str());
            }
            cyui::endSection();
        }
    }
}

void ProcessingLab::Impl::draw_shader(const WorkspaceEngine& runtime, LabActions& actions, bool busy) {
    if (!language_initialized) {
        language_initialized = true;
        if (runtime.shader_language != language && code == shader_templates()[template_index].glsl) {
            language = runtime.shader_language;
            code = language == ShaderLanguage::hlsl ? shader_templates()[template_index].hlsl : shader_templates()[template_index].glsl;
        }
    }
    const bool available = runtime.gpu_device && runtime.shader_compiler;
    if (!available) {
        cyui::callout(cyui::Tone::warning, tr("Custom shaders need Vulkan compute and glslang. Set the glslang path in Settings.").c_str());
        actions.open_settings = cyui::button(label("Open settings").c_str(), cyui::Variant::secondary, {-1, 0});
        cyui::space(4);
    }
    if (cyui::beginProperties("##shader-source", 96)) {
        cyui::property(tr("Language").c_str());
        const char* languages[]{"GLSL", "HLSL"};
        int selected = language == ShaderLanguage::hlsl ? 1 : 0;
        if (cyui::segmented("##language", languages, 2, &selected, ImGui::GetContentRegionAvail().x)) {
            const auto next = selected == 1 ? ShaderLanguage::hlsl : ShaderLanguage::glsl;
            if (next != language) {
                const auto& item = shader_templates()[template_index];
                const std::string_view current = language == ShaderLanguage::hlsl ? item.hlsl : item.glsl;
                language_note = code != current;
                if (!language_note) code = next == ShaderLanguage::hlsl ? item.hlsl : item.glsl;
                language = next;
            }
        }
        cyui::property(tr("Template").c_str());
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##template", tr("Load a template").c_str())) {
            const auto items = shader_templates();
            for (std::size_t i = 0; i < items.size(); ++i) {
                const cyui::ScopedID id(static_cast<int>(i));
                if (ImGui::Selectable(tr(items[i].name).c_str())) {
                    template_index = i;
                    code = language == ShaderLanguage::hlsl ? items[i].hlsl : items[i].glsl;
                    language_note = false;
                }
                if (ImGui::IsItemHovered()) cyui::tooltip(tr(items[i].help).c_str());
            }
            ImGui::EndCombo();
        }
        cyui::endProperties();
    }
    if (language_note) cyui::callout(cyui::Tone::neutral, tr("The code was kept as is: check it uses the syntax of the chosen language.").c_str());
    {
        const auto half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        actions.open_shader = cyui::iconTextButton(cyui::icon::openFile, label("Open…").c_str(), cyui::Variant::secondary, {half, 0});
        ImGui::SameLine();
        actions.save_shader = cyui::iconTextButton(cyui::icon::save, label("Save…").c_str(), cyui::Variant::secondary, {-1, 0});
    }
    {
        const cyui::ScopedFont mono(cyui::monoFont());
        const auto height = std::clamp(ImGui::GetContentRegionAvail().y * 0.45f, cyui::dp(180), cyui::dp(420));
        ImGui::InputTextMultiline("##code", code.data(), code.capacity() + 1, {-1, height},
                                  ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_AllowTabInput, resize_string, &code);
    }
    if (code.size() > max_shader_source) code.resize(max_shader_source);
    const bool modified = compiled && (compiled->code != code || compiled->language != language);
    const bool compile_now = cyui::primaryButton(label("Compile and run (Ctrl+B)").c_str(), {-1, 0}) ||
        ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_B);
    if (compile_now && available && !compiling.valid() && !busy) {
        compiling = std::async(std::launch::async, [device = runtime.gpu_device, compiler = *runtime.shader_compiler,
                                                    source = code, chosen = language]() -> Compiled {
            try {
                return {std::make_shared<const CompiledShader>(compile_user_shader(device, compiler, source, chosen)), {}};
            } catch (const std::exception& error) {
                return {nullptr, error.what()};
            }
        });
    }
    if (compiling.valid()) {
        cyui::spinner("##compiling");
        ImGui::SameLine();
        cyui::textDim("%s…", tr("Compiling").c_str());
    } else if (modified) {
        cyui::badge(tr("Modified since the last compilation").c_str(), cyui::Tone::warning);
    } else if (compiled && compile_error.empty()) {
        cyui::badge(tr("Compiled").c_str(), cyui::Tone::success);
    }
    if (!compile_error.empty()) {
        cyui::callout(cyui::Tone::error, tr("Compiler").c_str());
        const cyui::ScopedFont mono(cyui::monoFont(), 0.9f);
        ImGui::PushTextWrapPos();
        ImGui::TextUnformatted(compile_error.c_str());
        ImGui::PopTextWrapPos();
    }

    cyui::space(4);
    if (cyui::beginCard("##shader-parameters", tr("Parameters").c_str())) {
        if (!compiled || compiled->parameters.empty()) {
            const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
            ImGui::TextWrapped("%s", tr("Declare sliders with // @param name minimum maximum default.").c_str());
        } else if (cyui::beginProperties("##values", 104)) {
            for (std::size_t i = 0; i < compiled->parameters.size() && i < values.size(); ++i) {
                const auto& parameter = compiled->parameters[i];
                cyui::property(parameter.name.c_str());
                ImGui::SetNextItemWidth(-1);
                const cyui::ScopedID id(static_cast<int>(i));
                cyui::sliderBar("##value", &values[i], parameter.minimum, parameter.maximum, "%.3f");
            }
            cyui::endProperties();
        }
        if (cyui::beginProperties("##input", 0)) {
            cyui::property(tr("Apply after the filter chain").c_str(),
                           tr("The shader receives the result of the filter chain instead of the original.").c_str());
            cyui::toggleSwitch("##after", &after_filters);
            cyui::endProperties();
        }
    }
    cyui::endCard();
}

void ProcessingLab::Impl::draw_status(const std::shared_ptr<const Pixels>& source, LabMode mode) {
    if (!source) return;
    if (job.valid()) {
        cyui::spinner("##processing");
        ImGui::SameLine();
        cyui::textDim("%s…", tr("Processing").c_str());
    } else if (shown && shown->request.mode == mode) {
        cyui::textFaint("%zu × %zu   %.0f ms", shown->preview->width, shown->preview->height, shown->milliseconds);
    }
    if (!error.empty()) cyui::callout(cyui::Tone::error, error.c_str());
    if (shown && shown->request.mode == mode && shown->reduced) {
        const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
        if (shown->shader_reduced) ImGui::TextWrapped("%s", tr("The GPU could not hold the image: the shader ran on a reduced copy.").c_str());
        else ImGui::TextWrapped("%s %zu × %zu. %s", tr("Preview reduced to").c_str(), shown->preview->width, shown->preview->height,
                                tr("The PNG export is computed at full resolution.").c_str());
    }
}

LabActions ProcessingLab::draw_panel(const WorkspaceEngine& runtime, const std::shared_ptr<const Pixels>& source,
                                     std::uint64_t source_revision, LabMode mode, bool busy) {
    LabActions actions;
    auto& d = *impl_;
    d.collect();
    cyui::overline(tr("IMAGE PROCESSING").c_str());
    cyui::heading(tr(mode == LabMode::filters ? "Examination filters" : "Custom shader").c_str(), 2);
    {
        const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
        ImGui::TextWrapped("%s", tr(mode == LabMode::filters
            ? "Chain adjustable filters. The result updates as you move a setting."
            : "Write a compute shader in GLSL or HLSL. It runs on the GPU for each pixel.").c_str());
    }
    cyui::space(6);
    if (!source) cyui::callout(cyui::Tone::neutral, tr("Open an image to process it.").c_str());
    if (mode == LabMode::filters) {
        d.draw_filters(source, actions, busy);
    } else {
        d.draw_shader(runtime, actions, busy);
        cyui::space(6);
        d.draw_status(source, mode);
        {
            const cyui::ScopedDisabled disabled(busy || !d.shown || d.shown->request.mode != LabMode::shader);
            actions.export_png = cyui::primaryButton(label("Export processed image (PNG)").c_str(), {-1, 0});
        }
        cyui::space(6);
        if (cyui::beginSection(label("Writing a shader").c_str())) {
            const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
            ImGui::TextWrapped("%s", tr("Define process(p), which returns the RGBA color of pixel p, with values from 0 to 1. load(p) reads the source pixel, clamped at the borders. luma(c), image_width() and image_height() are also available.").c_str());
            ImGui::TextWrapped("%s", tr("Each // @param line adds a slider. Moving a slider reruns the shader without recompiling it.").c_str());
            cyui::endSection();
        }
    }
    d.schedule(source, source_revision, mode);
    return actions;
}

void ProcessingLab::draw_histogram(float height) const {
    const auto& d = *impl_;
    const auto& p = cyui::palette();
    if (!d.shown) {
        cyui::textFaint("%s", tr(d.job.valid() ? "Processing" : "No processing result yet.").c_str());
        return;
    }
    const auto& h = d.shown->histogram;
    const auto line = ImGui::GetTextLineHeightWithSpacing();
    const auto origin = ImGui::GetCursorScreenPos();
    const auto width = ImGui::GetContentRegionAvail().x;
    const auto plot = std::max(cyui::dp(24), height - line - cyui::dp(4));
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, {origin.x + width, origin.y + plot}, p.bg0, cyui::dp(3));
    std::uint32_t peak = 1;
    for (const auto& bins : h.bins) for (std::size_t k = 1; k < 255; ++k) peak = std::max(peak, bins[k]);
    const std::array colours{IM_COL32(235, 87, 87, 200), IM_COL32(80, 200, 120, 200), IM_COL32(90, 140, 255, 200), p.text};
    for (std::size_t c = 0; c < 4; ++c) {
        std::array<ImVec2, 256> points{};
        for (std::size_t k = 0; k < 256; ++k) {
            const auto value = std::min(1.0f, static_cast<float>(h.bins[c][k]) / static_cast<float>(peak));
            points[k] = {origin.x + width * static_cast<float>(k) / 255, origin.y + plot - value * (plot - cyui::dp(3))};
        }
        draw->AddPolyline(points.data(), static_cast<int>(points.size()), colours[c], 0, cyui::dp(c == 3 ? 1.5f : 1.0f));
    }
    ImGui::Dummy({width, plot});
    const auto total = static_cast<double>(d.shown->preview->width * d.shown->preview->height);
    cyui::textDim("%s %.3f   ·   %s %.2f %%   ·   %s %.2f %%", tr("Mean luma").c_str(), h.mean[3],
                  tr("clipped black").c_str(), total ? 100.0 * h.clipped_low / total : 0.0,
                  tr("clipped white").c_str(), total ? 100.0 * h.clipped_high / total : 0.0);
}

const ui::RgbaPreview* ProcessingLab::preview() const noexcept {
    return impl_->shown && impl_->shown->preview ? &*impl_->shown->preview : nullptr;
}
std::uint64_t ProcessingLab::preview_revision() const noexcept { return impl_->revision; }
const Pixels* ProcessingLab::result_pixels() const noexcept { return impl_->shown ? impl_->shown->pixels.get() : nullptr; }
bool ProcessingLab::running() const noexcept { return impl_->job.valid() || impl_->compiling.valid(); }
bool ProcessingLab::shader_shown() const noexcept { return impl_->shown && impl_->shown->request.mode == LabMode::shader; }

std::string ProcessingLab::shown_shader_code() const {
    return shader_shown() ? impl_->shown->request.shader->code : std::string{};
}

ShaderLanguage ProcessingLab::shown_shader_language() const noexcept {
    return shader_shown() ? impl_->shown->request.shader->language : ShaderLanguage::glsl;
}

std::string ProcessingLab::describe() const {
    if (!impl_->shown) return {};
    const auto& request = impl_->shown->request;
    if (request.mode == LabMode::filters) return tr("Filters") + " : " + describe_chain(request.steps);
    std::string text = tr("Shader") + " " + (request.shader->language == ShaderLanguage::hlsl ? "HLSL" : "GLSL") +
                       " · SHA-256 " + short_digest(request.shader->code);
    for (std::size_t i = 0; i < request.shader->parameters.size() && i < request.values.size(); ++i)
        text += " · " + request.shader->parameters[i].name + " " + number(request.values[i], "%.3f");
    if (request.after_filters && any_enabled(request.steps)) text += " · " + tr("after the filters") + " (" + describe_chain(request.steps) + ")";
    return text;
}

LabRender ProcessingLab::renderer() const {
    if (!impl_->shown) return {};
    return [request = impl_->shown->request](const Pixels& pixels) { return process(request, to_rgba(pixels)); };
}

void ProcessingLab::set_filters(std::vector<FilterStep> steps) { impl_->steps = std::move(steps); }

void ProcessingLab::set_shader(std::string code, ShaderLanguage language) {
    if (code.size() > max_shader_source) code.resize(max_shader_source);
    impl_->code = std::move(code);
    impl_->language = language;
    impl_->language_note = false;
    impl_->language_initialized = true;
}

const std::string& ProcessingLab::shader_code() const noexcept { return impl_->code; }
ShaderLanguage ProcessingLab::shader_language() const noexcept { return impl_->language; }

} // namespace cyimagelab::app
