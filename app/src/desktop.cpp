#include "desktop.hpp"

#include "ai.hpp"
#include "case_file.hpp"
#include "html_report.hpp"
#include "overview.hpp"
#include "processing_lab.hpp"
#include "setup_assistant.hpp"
#include "settings.hpp"
#include "structure_view.hpp"
#include "toolbox.hpp"

#include <cyimagelab/ui/workspace.hpp>
#include <cyimagelab/version.hpp>
#include <cyui/Core.h>

#ifdef _WIN32
#include <commdlg.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wrl/client.h>
#else
#include <SDL_opengl.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cwctype>
#include <fstream>
#include <future>
#include <thread>
#include <utility>

namespace cyimagelab::app {
namespace fs = std::filesystem;
namespace {
#ifdef _WIN32
using Microsoft::WRL::ComPtr;
#endif

constexpr std::size_t max_recent_files = 8;

void register_translations() {
    cyui::registerTranslations("fr", {
        {"app.Processed image exported", "Image traitée exportée"}, {"app.Export processed image", "Exporter l’image traitée"},
        {"app.Open a shader", "Ouvrir un shader"}, {"app.Save the shader", "Enregistrer le shader"},
        {"app.Shader files", "Fichiers shader"}, {"app.PNG image", "Image PNG"}, {"app.Shader saved", "Shader enregistré"},
        {"app.The shader file is larger than 256 KB.", "Le fichier shader dépasse 256 Ko."},
        {"app.Could not read the shader file.", "Impossible de lire le fichier shader."},
        {"app.Could not write the shader file.", "Impossible d’écrire le fichier shader."},
        {"app.Processed", "Traité"}, {"app.Original", "Original"},
        {"app.AI vision", "Vision IA"}, {"app.View", "Affichage"}, {"app.Language", "Langue"},
        {"app.Theme", "Thème"}, {"app.Settings", "Paramètres"}, {"app.Configuration", "Configuration"},
        {"app.Help", "Aide"}, {"app.User manual", "Manuel utilisateur"},
        {"app.Check for updates", "Rechercher des mises à jour"},
        {"app.Checking for updates", "Recherche de mises à jour"},
        {"app.CyImageLab is up to date", "CyImageLab est à jour"},
        {"app.You previously skipped the available update.", "Vous avez déjà choisi d’ignorer la mise à jour disponible."},
        {"app.Updated CyImageLab from version", "CyImageLab a été mis à jour depuis la version"},
        {"app.CyInstaller could not complete the operation.", "CyInstaller n’a pas pu terminer l’opération."},
        {"app.Run the CyImageLab installer to repair this installation if the problem persists.", "Relancez l’installateur CyImageLab pour réparer cette installation si le problème persiste."},
        {"app.The update check could not reach the distribution feed.", "La recherche de mises à jour n’a pas pu accéder au dépôt de distribution."},
        {"app.Wait for the current operation to finish, then close CyImageLab.", "Attendez la fin de l’opération en cours, puis fermez CyImageLab."},
        {"app.Save the investigation before closing CyImageLab?", "Enregistrer l’enquête avant de fermer CyImageLab ?"},
        {"app.Could not open the user manual.", "Impossible d’ouvrir le manuel utilisateur."},
        {"app.Provider", "Fournisseur"}, {"app.Endpoint", "Adresse du service"}, {"app.Model", "Modèle"},
        {"app.Model ID", "Identifiant du modèle"}, {"app.Credential", "Variable de clé API"},
        {"app.Prompt", "Consigne"}, {"app.Optional question", "Question facultative"},
        {"app.Send preview", "Envoyer l’aperçu"}, {"app.Cancel", "Annuler"},
        {"app.Cancel AI request", "Annuler la requête IA"}, {"app.Close", "Fermer"},
        {"app.Open or drop an image.", "Ouvrez une image ou déposez-la dans la fenêtre."},
        {"app.Opening image", "Ouverture de l’image"}, {"app.Opening reference", "Ouverture de la référence"},
        {"app.Analyzing locally", "Analyse locale"}, {"app.Awaiting AI reply", "Réponse IA en cours"},
        {"app.Exporting report", "Export du rapport"}, {"app.Report exported", "Rapport exporté"},
        {"app.AI request cancelled", "Requête IA annulée"},
        {"app.The selected endpoint receives an image preview and your prompt.", "Le service sélectionné reçoit un aperçu de l’image et votre consigne."},
        {"app.Open an image", "Ouvrir une image"}, {"app.Choose a reference", "Choisir une référence"},
        {"app.Export report", "Exporter le rapport"}, {"app.Image files", "Fichiers image"},
        {"app.All files", "Tous les fichiers"},
        {"app.No reference", "Aucune référence"}, {"app.Frame", "Frame"},
        {"app.Frame number", "Numéro de frame"}, {"app.Go to frame", "Afficher la frame"},
        {"app.Remove reference", "Retirer la référence"},
        {"app.Configuring analysis", "Configuration de l’analyse"},
        {"app.Settings saved. Run a new analysis to use them.", "Réglages enregistrés. Relancez l’analyse pour les appliquer à l’image."},
        {"app.Downloading and verifying model files", "Téléchargement et vérification des fichiers du modèle"},
        {"app.File", "Fichier"}, {"app.Running tool", "Exécution de l’outil"},
        {"app.Block exported", "Bloc exporté"}, {"app.Exporting block", "Export du bloc"}, {"app.Export block", "Exporter le bloc"},
        // Shell
        {"app.Open image...", "Ouvrir une image…"}, {"app.Add reference...", "Ajouter une référence…"},
        {"app.Recent files", "Fichiers récents"}, {"app.No recent file", "Aucun fichier récent"},
        {"app.Clear the list", "Vider la liste"}, {"app.Go to frame...", "Choisir la frame…"},
        {"app.Export report...", "Exporter le rapport…"}, {"app.Quit", "Quitter"},
        {"app.Analysis", "Analyse"}, {"app.Analyze", "Analyser"}, {"app.Analyses to run", "Analyses à lancer"},
        {"app.AI vision...", "Vision IA…"}, {"app.Settings and availability...", "Réglages et disponibilité…"},
        {"app.Overview", "Vue d’ensemble"}, {"app.Investigation", "Investigation"},
        {"app.File structure", "Structure du fichier"}, {"app.Manual tools", "Outils manuels"}, {"app.Tools", "Outils"},
        {"app.Analysis settings...", "Réglages de l’analyse…"},
        {"app.Include map values in exports", "Inclure les valeurs des cartes dans les exports"},
        {"app.Keyboard shortcuts", "Raccourcis clavier"}, {"app.About CyImageLab", "À propos de CyImageLab"},
        {"app.Open an image (Ctrl+O)", "Ouvrir une image (Ctrl+O)"},
        {"app.Add a reference image to compare (Ctrl+R)", "Ajouter une image de référence à comparer (Ctrl+R)"},
        {"app.No image open", "Aucune image ouverte"}, {"app.Reference", "Référence"},
        {"app.Remove the reference", "Retirer la référence"},
        {"app.Analyses", "Analyses"}, {"app.Choose the analyses to run", "Choisir les analyses à lancer"},
        {"app.Analyze (F5)", "Analyser (F5)"}, {"app.Export the report as JSON (Ctrl+E)", "Exporter le rapport en JSON (Ctrl+E)"},
        {"app.Select at least one available analysis.", "Sélectionnez au moins une analyse disponible."},
        {"app.Analysis finished", "Analyse terminée"}, {"app.results", "résultats"},
        {"app.INVESTIGATION", "ENQUÊTE"}, {"app.ASSISTANCE", "ASSISTANCE"},
        {"app.Summary of the file, its origin and the points of attention", "Synthèse du fichier, de son origine et des points d’attention"},
        {"app.Choose a result on the left, read its maps in the viewer and its findings on the right.",
         "Choisissez un résultat à gauche, lisez ses cartes dans la visionneuse et ses constats à droite."},
        {"app.Blocks, checksums and original bytes of the file", "Blocs, sommes de contrôle et octets d’origine du fichier"},
        {"app.Open an image to start an investigation.", "Ouvrez une image pour commencer l’investigation."},
        {"app.No image", "Aucune image"}, {"app.Dismiss", "Masquer"}, {"app.Ready", "Prêt"},
        {"app.Decoder", "Décodeur"},
        {"app.Global", "Général"}, {"app.Viewer (pointer over the image)", "Visionneuse (pointeur sur l’image)"},
        {"app.Open an image", "Ouvrir une image"}, {"app.Add a reference", "Ajouter une référence"},
        {"app.Run the selected analyses", "Lancer les analyses sélectionnées"}, {"app.Export the report", "Exporter le rapport"},
        {"app.Switch page", "Changer de page"}, {"app.AI vision dialog", "Dialogue Vision IA"},
        {"app.Settings dialog", "Réglages"}, {"app.Fit the image", "Ajuster l’image"},
        {"app.Actual pixels", "Pixels réels"}, {"app.Zoom in or out", "Zoom avant ou arrière"},
        {"app.Pixel values tooltip", "Infobulle des valeurs du pixel"}, {"app.Pan", "Déplacer la vue"},
        {"app.Middle drag or Space + drag", "Bouton du milieu ou Espace + glisser"}, {"app.Wheel", "Molette"},
        {"app.Image forensics workbench", "Atelier d’analyse forensique d’images"},
        {"app.Version", "Version"}, {"app.License", "Licence"},
        {"app.The engine reads the original bytes and decoded pixels and records every measurement in a structured report. Scores and maps are clues to cross-check, not verdicts.",
         "Le moteur lit les octets d’origine et les pixels décodés, et consigne chaque mesure dans un rapport structuré. Scores et cartes sont des indices à recouper, pas des verdicts."},
        {"app.Describe the image with a multimodal model. The answer and its boxes appear in Investigation.",
         "Décrit l’image avec un modèle multimodal. La réponse et ses cadres apparaissent dans Investigation."},
        {"app.Open an image first.", "Ouvrez d’abord une image."},
        {"app.Investigation file", "Dossier d’enquête"}, {"app.New investigation", "Nouvelle enquête"},
        {"app.Open investigation...", "Ouvrir une enquête…"}, {"app.Save investigation", "Enregistrer l’enquête"},
        {"app.Save investigation as...", "Enregistrer l’enquête sous…"},
        {"app.Export HTML report...", "Exporter le rapport HTML…"}, {"app.Export JSON data...", "Exporter les données JSON…"},
        {"app.Open the HTML report after export", "Ouvrir le rapport HTML après l’export"},
        {"app.Readable report with maps, findings, notes and journal. Print it or save it as PDF from the browser.",
         "Rapport lisible avec cartes, constats, notes et journal. Imprimez-le ou enregistrez-le en PDF depuis le navigateur."},
        {"app.Complete machine-readable results.", "Résultats complets lisibles par un programme."},
        {"app.Export", "Exporter"}, {"app.Setup assistant...", "Assistant de configuration…"},
        {"app.Evidence, notes and timestamped journal of the investigation", "Pièces, notes et journal horodaté de l’enquête"},
        {"app.Discard the current investigation?", "Abandonner l’enquête en cours ?"},
        {"app.The current investigation has not been saved. Its journal and notes will be lost.",
         "L’enquête en cours n’a pas été enregistrée. Son journal et ses notes seront perdus."},
        {"app.Discard", "Abandonner"}, {"app.Investigation saved", "Enquête enregistrée"},
        {"app.Investigation opened", "Enquête ouverte"}, {"app.Reference added", "Référence ajoutée"},
        {"app.Reference removed", "Référence retirée"}, {"app.Frame shown", "Frame affichée"},
        {"app.Analysis run", "Analyse lancée"}, {"app.Tool run", "Outil exécuté"},
        {"app.AI vision description", "Description par la vision IA"}, {"app.JSON report exported", "Rapport JSON exporté"},
        {"app.HTML report exported", "Rapport HTML exporté"}, {"app.Bytes exported", "Octets exportés"},
        {"app.Models downloaded", "Modèles téléchargés"},
        {"app.The bytes of this file differ from the piece recorded in the investigation. The difference is in the journal.",
         "Les octets de ce fichier diffèrent de la pièce enregistrée dans l’enquête. L’écart est consigné dans le journal."},
        {"app.Investigation files", "Dossiers d’enquête"}, {"app.HTML report", "Rapport HTML"},
        {"app.quality", "qualité"}, {"app.channel", "canal"}, {"app.bit", "bit"}, {"app.block", "bloc"},
        {"app.matches", "correspondances"}, {"app.qualities", "qualités"}, {"app.tile", "tuile"},
        {"app.start pixel", "pixel de départ"}, {"app.bytes", "octets"},
        {"app.Set the parameters on the left, then run the tool. Its map and findings appear here.",
         "Réglez les paramètres à gauche puis exécutez l’outil. Sa carte et ses constats s’affichent ici."}
    });
}

std::string tr(const char* text) { return cyui::tr((std::string("app.") + text).c_str(), text); }
std::string label(const char* text) { return cyui::trLabel((std::string("app.") + text).c_str(), text); }
std::wstring wide(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())).wstring(); }

template<std::size_t Size>
void set_input(std::array<char, Size>& destination, std::string_view text) {
    destination.fill(0);
    std::ranges::copy(text.substr(0, Size - 1), destination.begin());
}

std::string json_string(const Json& object, const char* key, std::string fallback = {}) {
    const auto found = object.is_object() ? object.find(key) : object.end();
    return found != object.end() && found->is_string() ? found->get<std::string>() : fallback;
}

enum class FileDialog { open, json, binary, html, case_save, case_open, png, shader_open, shader_save };

fs::path pick_file(NativeWindow owner, const char* title, FileDialog purpose = FileDialog::open, std::wstring_view name = {}) {
#ifdef _WIN32
    std::wstring path(32768, L'\0');
    const bool save = purpose != FileDialog::open && purpose != FileDialog::case_open && purpose != FileDialog::shader_open;
    if (!name.empty() && name.size() < 256) path.replace(0, name.size(), name);
    if (purpose == FileDialog::json) path.replace(0, 11, L"report.json");
    if (purpose == FileDialog::binary) path.replace(0, 9, L"block.bin");
    if (purpose == FileDialog::html) path.replace(0, 11, L"report.html");
    if (purpose == FileDialog::case_save) path.replace(0, 20, L"investigation.cycase");
    std::wstring filter;
    const auto append = [&](std::wstring_view name, std::wstring_view pattern) {
        filter += name;
        filter += L'\0';
        filter += pattern;
        filter += L'\0';
    };
    if (purpose == FileDialog::json) append(L"JSON (*.json)", L"*.json");
    else if (purpose == FileDialog::binary) append(L"BIN (*.bin)", L"*.bin");
    else if (purpose == FileDialog::html) append(wide(tr("HTML report") + " (*.html)"), L"*.html");
    else if (purpose == FileDialog::case_save || purpose == FileDialog::case_open)
        append(wide(tr("Investigation files") + " (*.cycase)"), L"*.cycase");
    else if (purpose == FileDialog::png) append(wide(tr("PNG image") + " (*.png)"), L"*.png");
    else if (purpose == FileDialog::shader_open || purpose == FileDialog::shader_save)
        append(wide(tr("Shader files") + " (*.glsl;*.hlsl;*.comp;*.txt)"), L"*.glsl;*.hlsl;*.comp;*.txt");
    else append(wide(tr("Image files")),
                L"*.png;*.jpg;*.jpeg;*.jpe;*.bmp;*.gif;*.tif;*.tiff;*.webp;*.avif;*.heic;*.heif;"
                L"*.ico;*.tga;*.psd;*.hdr;*.exr;*.jp2;*.jxl;*.ppm;*.pgm;*.pnm;*.dds;*.svg;*.dng;"
                L"*.cr2;*.cr3;*.nef;*.arw;*.raf;*.rw2;*.orf");
    append(wide(tr("All files")), L"*.*");
    const auto caption = wide(tr(title));
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = filter.c_str();
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.lpstrTitle = caption.c_str();
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                   (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    dialog.lpstrDefExt = purpose == FileDialog::json ? L"json" : purpose == FileDialog::html ? L"html" :
                         purpose == FileDialog::case_save ? L"cycase" : purpose == FileDialog::png ? L"png" :
                         purpose == FileDialog::shader_save ? L"glsl" : save ? L"bin" : nullptr;
    if ((save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))) return fs::path(path.c_str());
    if (CommDlgExtendedError()) throw std::runtime_error("The file dialog could not be opened.");
    return {};
#else
    (void)owner;
    const bool save = purpose != FileDialog::open && purpose != FileDialog::case_open && purpose != FileDialog::shader_open;
    const auto executable = tool_path(load_config(), "zenity", "zenity");
    if (executable.empty()) throw std::runtime_error("Install zenity to use file selection dialogs.");
    ProcessRequest request;
    request.executable = executable;
    request.arguments = {"--file-selection", "--title=" + tr(title)};
    if (save) request.arguments.insert(request.arguments.end(), {"--save", "--confirm-overwrite"});
    const char* default_name = purpose == FileDialog::json ? "report.json" : purpose == FileDialog::html ? "report.html" :
        purpose == FileDialog::case_save ? "investigation.cycase" : purpose == FileDialog::binary ? "block.bin" : nullptr;
    if (!name.empty()) request.arguments.emplace_back("--filename=" + path_utf8(fs::path(name)));
    else if (default_name) request.arguments.emplace_back(std::string("--filename=") + default_name);
    request.timeout = std::chrono::hours(24);
    request.max_output_bytes = 64 * 1024;
    const auto result = native_process_runner()(request);
    if (result.exit_code == 1) return {};
    if (result.exit_code != 0) throw std::runtime_error("The file dialog could not be opened: " + result.diagnostic);
    auto path = std::string(result.output.begin(), result.output.end());
    if (!path.empty() && path.back() == '\n') path.pop_back();
    return utf8_path(path);
#endif
}

struct Decoded {
    std::shared_ptr<const Image> file;
    std::optional<Pixels> pixels;
    std::optional<ui::RgbaPreview> preview;
    std::string warning;
    std::optional<FileInspection> inspection;
    std::string structure_warning;
};

Decoded decode(const Engine& engine, std::shared_ptr<const Image> file, std::size_t frame, bool inspect = false) {
    Decoded result;
    result.file = std::move(file);
    if (inspect) {
        try { result.inspection = inspect_file(*result.file); }
        catch (const Error& error) {
            if (error.code() != ErrorCode::unsupported) result.structure_warning = error.what();
        }
    }
    try {
        DecodeOptions options;
        options.frame = frame;
        result.pixels = engine.decode(*result.file, options);
        result.preview = ui::make_image_preview(*result.pixels);
    } catch (const Error& error) {
        result.warning = error.what();
    }
    return result;
}

PreviewTexture upload(NativeRenderer* device, const ui::RgbaPreview& preview) {
#ifdef _WIN32
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(preview.width);
    desc.Height = static_cast<UINT>(preview.height);
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA initial{preview.rgba.data(), desc.Width * 4, 0};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateTexture2D(&desc, &initial, &texture))
        || FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &view))) {
        throw std::runtime_error("Could not upload the image preview.");
    }
    return view;
#else
    (void)device;
    GLuint texture = 0;
    glGenTextures(1, &texture);
    if (!texture) throw std::runtime_error("Could not allocate the image preview texture.");
    PreviewTexture result(texture);
    GLint previous = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(preview.width), static_cast<GLsizei>(preview.height),
                 0, GL_RGBA, GL_UNSIGNED_BYTE, preview.rgba.data());
    const auto error = glGetError();
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous));
    if (error != GL_NO_ERROR) throw std::runtime_error("Could not upload the image preview.");
    return result;
#endif
}

struct Document {
    std::shared_ptr<const Image> file;
    std::shared_ptr<const Pixels> pixels;
    PreviewTexture texture;
    std::string warning;
    std::optional<FileInspection> inspection;
    std::string structure_warning;
    std::uint64_t revision = 0;

    [[nodiscard]] cyui::ImageData image() const {
        if (!pixels || !texture) return {};
        return {static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture.Get())),
                static_cast<int>(pixels->width), static_cast<int>(pixels->height)};
    }

    [[nodiscard]] ui::ImageView view() const {
        ui::ImageView result;
        if (!file) return result;
        result.name = file->name();
        result.pixels = pixels.get();
        result.texture = image();
        result.revision = revision;
        return result;
    }
};

struct Loaded { Decoded image; std::optional<Decoded> reference; std::size_t frame; fs::path path; };
struct ReferenceLoaded { Decoded image; };
struct Exported { fs::path path; bool html = false; bool png = false; std::string detail; };
struct Reconfigured { AppConfig config; WorkspaceEngine runtime; };
struct ManualResult { Report report; Tool tool; };
using Completion = std::variant<Loaded, ReferenceLoaded, Report, AnalysisResult, Exported, Reconfigured, ManualResult>;
enum class Job { none, open, reference, analyze, vision, save, save_bytes, configure, manual };
enum class Page { overview, investigation, structure, tool, case_file };

const char* caption(Job job) {
    switch (job) {
    case Job::open: return "Opening image";
    case Job::reference: return "Opening reference";
    case Job::analyze: return "Analyzing locally";
    case Job::vision: return "Awaiting AI reply";
    case Job::save: return "Exporting report";
    case Job::save_bytes: return "Exporting block";
    case Job::configure: return "Configuring analysis";
    case Job::manual: return "Running tool";
    default: return "";
    }
}

bool pressed(ImGuiKey key) { return ImGui::IsKeyPressed(key, false); }

// A one-line summary of a manual tool run for the investigation journal.
std::string describe_tool(const ToolRequest& request, const Image* reference) {
    const auto tools = tool_entries();
    const auto found = std::ranges::find(tools, request.tool, &ToolEntry::tool);
    std::string text = found == tools.end() ? std::string("tool") : found->name;
    const auto add = [&](const char* name, auto value) { text += " · " + tr(name) + " " + std::to_string(value); };
    switch (request.tool) {
    case Tool::ela: add("quality", request.quality); break;
    case Tool::difference: if (reference) text += " · " + reference->name(); break;
    case Tool::bit_plane: add("channel", request.channel); add("bit", request.bit); break;
    case Tool::extract_bits: add("channel", request.channel); add("bit", request.bit); add("start pixel", request.offset);
        add("bytes", request.byte_limit); break;
    case Tool::spectrum: text += " · FFT " + std::to_string(request.fft_side); break;
    case Tool::repeated_blocks: add("block", request.block_side); add("matches", request.match_limit); break;
    case Tool::jpeg_sweep: {
        std::string list;
        for (const auto quality : request.qualities) list += (list.empty() ? "" : ", ") + std::to_string(quality);
        text += " · " + tr("qualities") + " " + list;
        break;
    }
    case Tool::gpu_tiles: add("tile", request.tile_side); break;
    case Tool::installed: text += " · " + ui::analyzer_label(request.analyzer); break;
    case Tool::noise:
    case Tool::filters:
    case Tool::shader: break;
    }
    if (request.use_gpu) text += " · GPU";
    return text;
}
} // namespace

struct Desktop::Impl {
    NativeWindow window;
    NativeRenderer* device;
    AppConfig configuration;
    WorkspaceEngine runtime;
    std::future<WorkspaceEngine> model_refresh;
    std::uint64_t config_revision = 0, refresh_revision = 0;
    Installer& installer;
    std::optional<Installer::Reply> startup_reply;
    std::string updated_from;
    std::optional<Settings> settings;
    std::string settings_feedback;
    ui::WorkspaceState workspace;
    ui::WorkspaceState workbench;
    Toolbox toolbox;
    ProcessingLab lab;
    PreviewTexture lab_texture;
    std::uint64_t lab_texture_revision = 0;
    ui::ViewerState lab_viewer;
    StructureView structures;
    Page page = Page::overview;
    Document source, reference;
    std::shared_ptr<Report> report;
    std::shared_ptr<Report> tool_report;
    Tool report_tool = Tool::ela;
    std::uint64_t revision = 0, report_revision = 0, tool_revision = 0;
    std::size_t frame = 0;
    int requested_frame = 0;
    std::string error;
    fs::path queued_source;
    Job job = Job::none;
    VisionCancellation cancellation;
    std::future<Completion> pending;
    std::vector<VisionProvider> providers;
    std::string vision_error;
    std::size_t provider = 0;
    std::array<char, 512> model{}, credential_override{};
    std::array<char, 2048> endpoint{};
    std::array<char, 4096> prompt{};
    bool show_ai = false, show_configuration = false, show_frame = false, remove_reference = false;
    bool show_shortcuts = false, show_about = false, show_setup = false, show_discard = false;
    bool open_html_after = true;
    CaseFile case_file;
    CaseView case_view;
    std::optional<SetupAssistant> setup;
    std::string last_tasks, last_tool, last_vision;
    enum class Discard { none, new_case, open_case } discard_next = Discard::none;
    bool export_map_samples = false;
    std::vector<std::string> recent;
    std::vector<ui::TaskAvailability> availability;
    OriginSummary origin;
    const Report* origin_report = nullptr;
    std::uint64_t origin_revision = 0;
    // Requests collected during the frame and handled once it is drawn (file dialogs block).
    bool want_open = false, want_reference = false, want_analyze = false, want_export = false, want_tasks = false;
    std::optional<fs::path> want_path;
    bool want_html = false, want_case_open = false, want_case_save = false, want_case_save_as = false, want_case_new = false;
    bool want_png = false, want_shader_open = false, want_shader_save = false;

    Impl(NativeWindow handle, NativeRenderer* renderer, const AppConfig& config, Installer& installed,
         std::optional<Installer::Reply> startup, std::string previous_version)
        : window(handle), device(renderer), configuration(config), runtime(config), installer(installed),
          startup_reply(std::move(startup)), updated_from(std::move(previous_version)) {
        register_translations();
        register_settings_translations();
        register_toolbox_translations();
        register_processing_translations();
        register_structure_translations();
        register_overview_translations();
        register_case_translations();
        register_report_translations();
        register_setup_translations();
        workspace.tasks = {true, true, true, false, true, false, true, true, true, true};
        if (const auto found = config.data.find("recent_files"); found != config.data.end() && found->is_array()) {
            for (const auto& item : *found) {
                if (item.is_string() && recent.size() < max_recent_files) recent.push_back(item.get<std::string>());
            }
        }
        case_file.start();
        if (const auto done = config.data.find("setup_done"); done == config.data.end() || !done->is_boolean() || !done->get<bool>()) {
            try {
                setup.emplace(config);
                show_setup = true;
            } catch (const std::exception&) {}
        }
        try { providers = vision_providers(); }
        catch (const std::exception& failure) { vision_error = failure.what(); }
        const auto ai = config.data.contains("ai") && config.data["ai"].is_object() ? config.data["ai"] : Json::object();
        (void)cyui::setLocale(json_string(config.data, "language", "en").c_str());
        (void)cyui::setTheme(json_string(config.data, "theme", "mid-grey").c_str());
        const auto selected_models = config.data.find("model_profiles");
        if (show_setup || selected_models == config.data.end() || !selected_models->is_array() ||
            !selected_models->empty()) refresh_model_hub();
        if (providers.empty()) return;
        const auto choice = json_string(ai, "provider", "ollama");
        const auto found = std::ranges::find(providers, choice, &VisionProvider::id);
        if (found != providers.end()) provider = static_cast<std::size_t>(found - providers.begin());
        set_input(model, json_string(ai, "model"));
        set_input(endpoint, json_string(ai, "endpoint", providers[provider].endpoint));
        set_input(prompt, json_string(ai, "prompt"));
        set_input(credential_override, json_string(ai, "credential_env"));
    }

    ~Impl() { cancellation.cancel(); }

    [[nodiscard]] bool busy() const { return pending.valid(); }
    [[nodiscard]] bool can_describe() const { return source.pixels && !busy() && !providers.empty(); }

    // ---- Jobs ------------------------------------------------------------------------------------

    void refresh_model_hub() {
        if (model_refresh.valid()) return;
        refresh_revision = config_revision;
        std::packaged_task<WorkspaceEngine()> task([config = configuration] {
            return WorkspaceEngine(config, query_model_hub(config));
        });
        auto result = task.get_future();
        // The task owns its configuration. Closing the UI does not wait for a read-only probe.
        std::thread(std::move(task)).detach();
        model_refresh = std::move(result);
    }

    void poll_model_hub() {
        if (busy() || !model_refresh.valid() ||
            model_refresh.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        try {
            auto updated = model_refresh.get();
            if (refresh_revision == config_revision) runtime = std::move(updated);
        } catch (const std::exception& failure) {
            if (refresh_revision == config_revision) runtime.model_hub.error = failure.what();
        }
    }

    void open_settings() {
        try {
            if (!settings) settings.emplace(configuration, runtime.model_hub);
            show_configuration = true;
            if (!runtime.model_hub.total && runtime.model_hub.error.empty()) refresh_model_hub();
        } catch (const std::exception& failure) {
            error = failure.what();
        }
    }

    void apply_settings(SettingsRequest request) {
        if (request.refresh_models) {
            refresh_model_hub();
            return;
        }
        request.config.data["language"] = cyui::locale();
        request.config.data["theme"] = cyui::currentThemeKey();
        request.config.data["recent_files"] = recent;
        if (configuration.data.contains("setup_done")) request.config.data["setup_done"] = configuration.data["setup_done"];
        settings_feedback = tr(request.download_profile.empty() ? "Configuring analysis" : "Downloading and verifying model files");
        start(Job::configure, [request = std::move(request)]() mutable {
            if (!request.download_profile.empty()) install_model(request.config, request.download_profile);
            WorkspaceEngine updated(request.config, query_model_hub(request.config));
            save_config(request.config);
            return Reconfigured{std::move(request.config), std::move(updated)};
        });
    }

    template<class Work> void start(Job kind, Work work) {
        if (busy()) return;
        pending = std::async(std::launch::async, [work = std::move(work)]() mutable -> Completion { return work(); });
        error.clear();
        job = kind;
    }

    Document received(Decoded decoded) {
        Document result;
        result.file = std::move(decoded.file);
        if (decoded.pixels) result.pixels = std::make_shared<Pixels>(std::move(*decoded.pixels));
        if (decoded.preview) result.texture = upload(device, *decoded.preview);
        result.warning = std::move(decoded.warning);
        result.inspection = std::move(decoded.inspection);
        result.structure_warning = std::move(decoded.structure_warning);
        result.revision = ++revision;
        return result;
    }

    void reset_report() {
        report.reset();
        tool_report.reset();
        ++report_revision;
        ++tool_revision;
        workspace.viewer.mode = ui::ViewMode::original;
        workspace.viewer.fit();
        workbench.viewer.mode = ui::ViewMode::original;
        workbench.viewer.fit();
    }

    void remember(const fs::path& path) {
        if (path.empty()) return;
        const auto text = path_utf8(fs::absolute(path));
        std::erase(recent, text);
        recent.insert(recent.begin(), text);
        if (recent.size() > max_recent_files) recent.resize(max_recent_files);
        store_recent();
    }

    void store_recent() {
        configuration.data["recent_files"] = recent;
        try { save_config(configuration); }
        catch (const std::exception&) {} // The list is a convenience; a read-only profile keeps it in memory.
    }

    void open(fs::path path) {
        if (busy()) {
            queued_source = std::move(path);
            return;
        }
        start(Job::open, [this, path = std::move(path)] {
            return Loaded{decode(runtime.engine, std::make_shared<Image>(Image::open(path)), 0, true), {}, 0, path};
        });
    }

    void open_frame(std::size_t number) {
        start(Job::open, [this, image = source.file, ref = reference.file, number] {
            auto decoded = decode(runtime.engine, image, number, true);
            if (!decoded.pixels) throw std::runtime_error(decoded.warning);
            return Loaded{std::move(decoded), ref ? std::optional{decode(runtime.engine, ref, number)} : std::nullopt,
                          number, {}};
        });
    }

    void open_reference(fs::path path) {
        start(Job::reference, [this, path = std::move(path), index = frame] {
            return ReferenceLoaded{decode(runtime.engine, std::make_shared<Image>(Image::open(path)), index)};
        });
    }

    void analyze() {
        if (!source.file || busy()) return;
        auto tasks = ui::selected_tasks(workspace.tasks, availability);
        if (tasks.empty()) {
            cyui::notify(tr("Select at least one available analysis.").c_str(), cyui::Tone::warning);
            return;
        }
        last_tasks.clear();
        for (const auto task : tasks) last_tasks += (last_tasks.empty() ? "" : ", ") + ui::task_label(task);
        start(Job::analyze, [this, image = source.file, ref = reference.file, tasks = std::move(tasks), index = frame] {
            AnalysisOptions options;
            options.decode.frame = index;
            options.tasks = tasks;
            options.reference = ref.get();
            options.models = runtime.model_store ? &*runtime.model_store : nullptr;
            return runtime.engine.analyze(*image, options);
        });
    }

    void export_result(std::shared_ptr<const Report> current) {
        if (!current || busy()) return;
        const auto path = pick_file(window, "Export report", FileDialog::json);
        if (!path.empty()) start(Job::save, [path, current = std::move(current), include_maps = export_map_samples] {
            save_report(path, *current, include_maps);
            return Exported{path, false};
        });
    }

    void export_html() {
        if (!source.file || busy()) return;
        HtmlReportSources sources;
        sources.file = source.file;
        sources.pixels = source.pixels;
        sources.frame = frame;
        sources.reference = reference.file.get();
        sources.report = report;
        sources.tool_report = shown_tool_report();
        sources.case_file = &case_file;
        if (const auto* shown = lab.preview(); shown && source.pixels) {
            HtmlProcessing processing;
            processing.description = lab.describe();
            processing.width = shown->width;
            processing.height = shown->height;
            processing.rgba = shown->rgba;
            processing.code = lab.shown_shader_code();
            if (!processing.code.empty())
                processing.language = lab.shown_shader_language() == ShaderLanguage::hlsl ? "HLSL" : "GLSL";
            sources.processing = std::move(processing);
        }
        auto document = make_html_document(sources);
        const auto path = pick_file(window, "Export HTML report...", FileDialog::html);
        if (!path.empty()) start(Job::save, [path, document = std::move(document)] {
            write_html_report(path, document);
            return Exported{path, true};
        });
    }

    // ---- Investigation file ------------------------------------------------------------------------

    [[nodiscard]] bool case_at_risk() const { return case_file.file.empty() && (!case_file.items.empty() || !case_file.notes.empty()); }

    void new_case() {
        case_file = CaseFile{};
        case_file.start();
        if (source.file) case_file.add_item(*source.file, {}, nullptr);
    }

    void open_case_dialog() {
        const auto path = pick_file(window, "Open investigation...", FileDialog::case_open);
        if (path.empty()) return;
        case_file = load_case(path);
        case_file.log(tr("Investigation opened"), path_utf8(path));
        page = Page::case_file;
        cyui::notify(tr("Investigation opened").c_str(), cyui::Tone::success);
    }

    void save_case_as() {
        const auto path = pick_file(window, "Save investigation as...", FileDialog::case_save);
        if (path.empty()) return;
        save_case(case_file, path);
        cyui::notify(tr("Investigation saved").c_str(), cyui::Tone::success);
    }

    void save_current_case() {
        if (case_file.file.empty()) save_case_as();
        else {
            save_case(case_file, case_file.file);
            cyui::notify(tr("Investigation saved").c_str(), cyui::Tone::success);
        }
    }

    void installer_error(const char* heading, const std::string& detail, bool repair = false) {
        error = tr(heading);
        if (!detail.empty()) error += " " + detail;
        if (repair) error += " " + tr("Run the CyImageLab installer to repair this installation if the problem persists.");
    }

    void poll_installer() {
        const auto reply = startup_reply ? std::exchange(startup_reply, std::nullopt) : installer.poll();
        if (!reply) return;
        using Operation = Installer::Operation;
        switch (reply->operation) {
        case Operation::startup:
            if (reply->code == 0) {
                installer.start(Operation::confirm);
            } else {
                installer_error("CyInstaller could not complete the operation.", reply->message, true);
            }
            break;
        case Operation::confirm:
            if (reply->code != 0) {
                installer_error("CyInstaller could not complete the operation.", reply->message, true);
                break;
            }
            if (!updated_from.empty()) {
                const auto text = tr("Updated CyImageLab from version") + " " + updated_from;
                updated_from.clear();
                cyui::notify(text.c_str(), cyui::Tone::success);
            }
            installer.start(Operation::automatic_check);
            break;
        case Operation::automatic_check:
        case Operation::manual_check:
            if (reply->code == 100 || reply->code == 102) {
                std::string failure;
                if (!installer.show_window(false, failure))
                    installer_error("CyInstaller could not complete the operation.", failure, true);
            } else if (reply->operation == Operation::manual_check) {
                if (reply->code == 0 && reply->status == "up_to_date" && !reply->offline)
                    cyui::notify(tr("CyImageLab is up to date").c_str(), cyui::Tone::success);
                else if (reply->code == 0 && reply->skipped)
                    cyui::notify(tr("You previously skipped the available update.").c_str());
                else
                    installer_error("The update check could not reach the distribution feed.",
                                    reply->offline ? std::string{} : reply->message);
            }
            break;
        }
    }

    bool prepare_close() {
        if (!installer.managed()) return true;
        poll();
        if (busy()) {
            cyui::notify(tr("Wait for the current operation to finish, then close CyImageLab.").c_str(), cyui::Tone::warning);
            return false;
        }
        try {
            if (case_file.file.empty() && (case_at_risk() || !case_file.title.empty() || !case_file.examiner.empty())) {
                const auto answer = confirm_save(window, tr("Save the investigation before closing CyImageLab?"));
                if (answer == 1) save_case_as();
                if (answer != 0 && case_file.file.empty()) return false;
            } else if (!case_file.file.empty() && case_file.unsaved) {
                save_current_case();
            }
        } catch (const std::exception& failure) {
            error = failure.what();
            return false;
        }
        return true;
    }

    [[nodiscard]] std::shared_ptr<const Report> shown_tool_report() const {
        return report_tool == toolbox.selected() ? tool_report : nullptr;
    }

    [[nodiscard]] std::shared_ptr<const Report> exportable() const {
        return page == Page::tool ? shown_tool_report() : report;
    }

    void set_vision(AnalysisResult result) {
        if (!report) report = std::make_shared<Report>(Report{source.file->name(), source.file->digest(),
            source.file->format(), source.file->bytes().size(), {}});
        std::erase_if(report->results, [](const AnalysisResult& item) {
            return item.analyzer == "cymcp-vision" || (item.analyzer == "vision" && item.status == Status::unavailable);
        });
        report->results.push_back(std::move(result));
        ui::select_report_item(workspace.report, *report, ++report_revision, report->results.size() - 1);
        workspace.viewer.mode = ui::ViewMode::original;
        workspace.viewer.fit();
    }

    void poll() {
        if (!busy() || pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        const auto finished = job;
        try {
            auto completed = pending.get();
            if (finished == Job::vision && cancellation.cancelled()) {
                cyui::notify(tr("AI request cancelled").c_str());
            } else if (auto* loaded = std::get_if<Loaded>(&completed)) {
                auto image = received(std::move(loaded->image));
                auto pair = loaded->reference ? received(std::move(*loaded->reference)) : Document{};
                source = std::move(image);
                reference = std::move(pair);
                frame = loaded->frame;
                reset_report();
                remember(loaded->path);
                if (!loaded->path.empty()) {
                    bool mismatch = false;
                    (void)case_file.add_item(*source.file, fs::absolute(loaded->path), &mismatch);
                    if (mismatch) {
                        cyui::notify(tr("The bytes of this file differ from the piece recorded in the investigation. The difference is in the journal.").c_str(),
                                     cyui::Tone::error, 8.0f);
                    }
                } else {
                    case_file.log(tr("Frame shown"), source.file->name() + " · " + tr("Frame") + " " + std::to_string(frame),
                                  source.file->digest());
                }
                if (page == Page::structure && !source.inspection) page = Page::overview;
            } else if (auto* ref = std::get_if<ReferenceLoaded>(&completed)) {
                reference = received(std::move(ref->image));
                case_file.log(tr("Reference added"), reference.file->name(), reference.file->digest());
                reset_report();
            } else if (auto* analysis = std::get_if<Report>(&completed)) {
                auto previous = std::exchange(report, std::make_shared<Report>(std::move(*analysis)));
                ++report_revision;
                if (previous) {
                    const auto kept = std::ranges::find(previous->results, std::string_view("cymcp-vision"),
                                                        &AnalysisResult::analyzer);
                    if (kept != previous->results.end()) set_vision(std::move(*kept));
                }
                const auto message = tr("Analysis finished") + " · " + std::to_string(report->results.size()) + " " + tr("results");
                case_file.log(tr("Analysis run"), last_tasks + " · " + std::to_string(report->results.size()) + " " + tr("results"),
                              report->sha256);
                cyui::notify(message.c_str(), cyui::Tone::success);
            } else if (auto* vision = std::get_if<AnalysisResult>(&completed)) {
                set_vision(std::move(*vision));
                case_file.log(tr("AI vision description"), last_vision, source.file ? source.file->digest() : std::string{});
                page = Page::investigation;
            } else if (auto* manual = std::get_if<ManualResult>(&completed)) {
                tool_report = std::make_shared<Report>(std::move(manual->report));
                report_tool = manual->tool;
                case_file.log(tr("Tool run"), last_tool, tool_report->sha256);
                ++tool_revision;
                const auto& result = tool_report->results.front();
                workbench.viewer.mode = ui::ViewMode::original;
                if (!result.maps.empty()) {
                    workbench.viewer.mode = ui::ViewMode::map;
                    if (source.pixels && ui::map_view(&result.maps.front(), source.pixels->width,
                            source.pixels->height, tool_revision, result.fields).placement) {
                        workbench.viewer.mode = ui::ViewMode::overlay;
                    }
                }
                workbench.viewer.fit();
            } else if (auto* configured = std::get_if<Reconfigured>(&completed)) {
                ++config_revision;
                configuration = std::move(configured->config);
                runtime = std::move(configured->runtime);
                if (show_configuration) settings.emplace(configuration, runtime.model_hub);
                else settings.reset();
                settings_feedback = tr("Settings saved. Run a new analysis to use them.");
                cyui::notify(settings_feedback.c_str(), cyui::Tone::success);
            } else {
                const auto& exported = std::get<Exported>(completed);
                const auto sha = source.file ? source.file->digest() : std::string{};
                if (finished == Job::save_bytes) {
                    cyui::notify(tr("Block exported").c_str(), cyui::Tone::success);
                    case_file.log(tr("Bytes exported"), path_utf8(exported.path), sha);
                } else if (exported.png) {
                    cyui::notify(tr("Processed image exported").c_str(), cyui::Tone::success);
                    case_file.log(tr("Processed image exported"), exported.detail + " · " + path_utf8(exported.path), sha);
                } else {
                    cyui::notify(tr("Report exported").c_str(), cyui::Tone::success);
                    case_file.log(tr(exported.html ? "HTML report exported" : "JSON report exported"), path_utf8(exported.path), sha);
                    if (exported.html && open_html_after)
                        (void)open_external(exported.path);
                }
            }
        } catch (const std::exception& failure) {
            if (finished == Job::configure) settings_feedback = failure.what();
            else if (finished == Job::vision && cancellation.cancelled()) cyui::notify(tr("AI request cancelled").c_str());
            else {
                error = failure.what();
                cyui::notify(error.c_str(), cyui::Tone::error, 6.0f);
            }
        }
        job = Job::none;
        if (!queued_source.empty()) open(std::exchange(queued_source, {}));
    }

    void clear_reference() {
        if (reference.file) case_file.log(tr("Reference removed"), reference.file->name(), reference.file->digest());
        reference = {};
        reset_report();
    }

    void open_manual() {
        const auto manual = executable_directory() / "Documentation/Documentation.html";
#ifdef _WIN32
        std::error_code failure;
        std::wstring url(32768, L'\0');
        auto length = static_cast<DWORD>(url.size());
        if (fs::is_regular_file(manual, failure) && SUCCEEDED(UrlCreateFromPathW(manual.c_str(), url.data(), &length, 0))) {
            url.resize(std::char_traits<wchar_t>::length(url.c_str()));
            url += cyui::locale() == "fr" ? L"#/fr/overview" : L"#/en/overview";
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32)
                return;
        }
#else
        std::string url = "file://";
        constexpr char hex[] = "0123456789ABCDEF";
        for (const unsigned char byte : path_utf8(manual)) {
            if ((byte < 128 && std::isalnum(byte)) || byte == '/' || byte == '-' || byte == '_' || byte == '.' || byte == '~') url += char(byte);
            else { url += '%'; url += hex[byte >> 4]; url += hex[byte & 15]; }
        }
        url += cyui::locale() == "fr" ? "#/fr/overview" : "#/en/overview";
        if (fs::is_regular_file(manual) && open_external(std::string_view(url))) return;
#endif
        cyui::notify(tr("Could not open the user manual.").c_str());
    }

    // ---- Requests ----------------------------------------------------------------------------------

    void handle_requests() {
        if (remove_reference && !busy()) {
            clear_reference();
            remove_reference = false;
        }
        if (want_path && !busy()) open(*std::exchange(want_path, std::nullopt));
        if (std::exchange(want_analyze, false)) analyze();
        if (std::exchange(want_export, false)) export_result(exportable());
        if (std::exchange(want_html, false)) export_html();
        if (std::exchange(want_png, false)) export_processed();
        if (std::exchange(want_shader_open, false)) open_shader();
        if (std::exchange(want_shader_save, false)) save_shader();
        if (std::exchange(want_case_save, false)) save_current_case();
        if (std::exchange(want_case_save_as, false)) save_case_as();
        if (std::exchange(want_case_new, false)) {
            if (case_at_risk()) { discard_next = Discard::new_case; show_discard = true; }
            else new_case();
        }
        if (std::exchange(want_case_open, false)) {
            if (case_at_risk()) { discard_next = Discard::open_case; show_discard = true; }
            else open_case_dialog();
        }
        const auto choose_image = std::exchange(want_open, false);
        const auto choose_reference = std::exchange(want_reference, false);
        if (busy()) return;
        if (choose_image) {
            if (auto path = pick_file(window, "Open an image"); !path.empty()) open(std::move(path));
        } else if (choose_reference && source.file) {
            if (auto path = pick_file(window, "Choose a reference"); !path.empty()) open_reference(std::move(path));
        }
    }

    void shortcuts() {
        const auto& io = ImGui::GetIO();
        if (pressed(ImGuiKey_F1)) open_manual();
        if (io.WantTextInput || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return;
        if (pressed(ImGuiKey_F5)) want_analyze = true;
        if (!io.KeyCtrl) return;
        if (pressed(ImGuiKey_O)) want_open = true;
        if (pressed(ImGuiKey_R)) want_reference = true;
        if (pressed(ImGuiKey_E)) (io.KeyShift ? want_html : want_export) = true;
        if (pressed(ImGuiKey_S)) (io.KeyShift ? want_case_save_as : want_case_save) = true;
        if (pressed(ImGuiKey_I) && can_describe()) show_ai = true;
        if (pressed(ImGuiKey_Comma)) open_settings();
        if (pressed(ImGuiKey_1) || pressed(ImGuiKey_Keypad1)) page = Page::overview;
        if (pressed(ImGuiKey_2) || pressed(ImGuiKey_Keypad2)) page = Page::investigation;
        if (pressed(ImGuiKey_3) || pressed(ImGuiKey_Keypad3)) page = Page::structure;
        if (pressed(ImGuiKey_4) || pressed(ImGuiKey_Keypad4)) page = Page::tool;
        if (pressed(ImGuiKey_5) || pressed(ImGuiKey_Keypad5)) page = Page::case_file;
    }

    // ---- Shell -------------------------------------------------------------------------------------

    void menu() {
        if (!ImGui::BeginMainMenuBar()) return;
        if (ImGui::BeginMenu(label("File").c_str())) {
            if (ImGui::MenuItem(label("Open image...").c_str(), "Ctrl+O", false, !busy())) want_open = true;
            if (ImGui::MenuItem(label("Add reference...").c_str(), "Ctrl+R", false, source.file && !busy())) want_reference = true;
            if (ImGui::MenuItem(label("Remove reference").c_str(), nullptr, false, reference.file && !busy())) remove_reference = true;
            if (ImGui::BeginMenu(label("Recent files").c_str(), !busy())) {
                if (recent.empty()) ImGui::MenuItem(label("No recent file").c_str(), nullptr, false, false);
                for (std::size_t i = 0; i < recent.size(); ++i) {
                    const cyui::ScopedID scope(static_cast<int>(i));
                    const auto name = path_utf8(utf8_path(recent[i]).filename());
                    if (ImGui::MenuItem(name.c_str())) want_path = utf8_path(recent[i]);
                    if (ImGui::IsItemHovered()) cyui::tooltip(recent[i].c_str());
                }
                if (!recent.empty()) {
                    ImGui::Separator();
                    if (ImGui::MenuItem(label("Clear the list").c_str())) {
                        recent.clear();
                        store_recent();
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem(label("Go to frame...").c_str(), nullptr, false, source.file && !busy())) {
                requested_frame = static_cast<int>(frame);
                show_frame = true;
            }
            ImGui::Separator();
            if (ImGui::MenuItem(label("New investigation").c_str(), nullptr, false, !busy())) want_case_new = true;
            if (ImGui::MenuItem(label("Open investigation...").c_str(), nullptr, false, !busy())) want_case_open = true;
            if (ImGui::MenuItem(label("Save investigation").c_str(), "Ctrl+S")) want_case_save = true;
            if (ImGui::MenuItem(label("Save investigation as...").c_str(), "Ctrl+Shift+S")) want_case_save_as = true;
            ImGui::Separator();
            if (ImGui::MenuItem(label("Export HTML report...").c_str(), "Ctrl+Shift+E", false, source.file && !busy())) want_html = true;
            if (ImGui::MenuItem(label("Export JSON data...").c_str(), "Ctrl+E", false, exportable() && !busy())) want_export = true;
            ImGui::MenuItem(label("Open the HTML report after export").c_str(), nullptr, &open_html_after);
            ImGui::MenuItem(label("Include map values in exports").c_str(), nullptr, &export_map_samples);
            ImGui::Separator();
            if (ImGui::MenuItem(label("Quit").c_str(), "Alt+F4")) request_window_close(window);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Analysis").c_str())) {
            if (ImGui::MenuItem(label("Analyze").c_str(), "F5", false, source.file && !busy())) want_analyze = true;
            if (ImGui::BeginMenu(label("Analyses to run").c_str())) {
                (void)ui::draw_task_selection(workspace.tasks, availability);
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (job == Job::vision) {
                if (ImGui::MenuItem(label("Cancel AI request").c_str(), nullptr, false, !cancellation.cancelled())) cancellation.cancel();
            } else if (ImGui::MenuItem(label("AI vision...").c_str(), "Ctrl+I", false, can_describe())) {
                show_ai = true;
            }
            if (!vision_error.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                cyui::tooltip(vision_error.c_str());
            ImGui::Separator();
            if (ImGui::MenuItem(label("Settings and availability...").c_str(), "Ctrl+,")) open_settings();
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Tools").c_str())) {
            const auto tools = tool_entries();
            int family = -1;
            for (const auto& tool : tools) {
                if (tool.family != family) {
                    if (family >= 0) ImGui::Separator();
                    family = tool.family;
                    ImGui::TextDisabled("%s", tool_family_label(family).c_str());
                }
                if (ImGui::MenuItem(tool.name.c_str(), nullptr, page == Page::tool && toolbox.selected() == tool.tool)) {
                    toolbox.select(tool.tool);
                    page = Page::tool;
                }
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("View").c_str())) {
            if (ImGui::MenuItem(label("Overview").c_str(), "Ctrl+1", page == Page::overview)) page = Page::overview;
            if (ImGui::MenuItem(label("Investigation").c_str(), "Ctrl+2", page == Page::investigation)) page = Page::investigation;
            if (ImGui::MenuItem(label("File structure").c_str(), "Ctrl+3", page == Page::structure)) page = Page::structure;
            if (ImGui::MenuItem(label("Manual tools").c_str(), "Ctrl+4", page == Page::tool)) page = Page::tool;
            if (ImGui::MenuItem(label("Investigation file").c_str(), "Ctrl+5", page == Page::case_file)) page = Page::case_file;
            ImGui::Separator();
            if (ImGui::BeginMenu(label("Language").c_str())) {
                if (ImGui::MenuItem("English", nullptr, cyui::locale() == "en")) (void)cyui::setLocale("en");
                if (ImGui::MenuItem("Français", nullptr, cyui::locale() == "fr")) (void)cyui::setLocale("fr");
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu(label("Theme").c_str())) {
                for (const auto& theme : cyui::builtInThemes()) {
                    if (ImGui::MenuItem(theme.name.c_str(), nullptr, cyui::currentThemeKey() == theme.key)) {
                        (void)cyui::setTheme(theme.key.c_str());
                    }
                }
                ImGui::EndMenu();
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Help").c_str())) {
            if (ImGui::MenuItem(label("User manual").c_str(), "F1")) open_manual();
            if (installer.managed() && ImGui::MenuItem(label("Check for updates").c_str(), nullptr,
                                                      false, installer.ready() && !startup_reply)) {
                installer.start(Installer::Operation::manual_check);
                cyui::notify(tr("Checking for updates").c_str());
            }
            if (ImGui::MenuItem(label("Keyboard shortcuts").c_str())) show_shortcuts = true;
            if (ImGui::MenuItem(label("Setup assistant...").c_str())) {
                try {
                    setup.emplace(configuration);
                    show_setup = true;
                    if (!runtime.model_hub.total && runtime.model_hub.error.empty()) refresh_model_hub();
                } catch (const std::exception& failure) {
                    error = failure.what();
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem(label("About CyImageLab").c_str())) show_about = true;
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    void top_bar() {
        if (cyui::beginTopBar("##file-bar")) {
            {
                const cyui::ScopedDisabled disabled(busy());
                if (cyui::iconButton(cyui::icon::openFile, tr("Open an image (Ctrl+O)").c_str())) want_open = true;
                ImGui::SameLine(0, cyui::dp(2));
                const cyui::ScopedDisabled no_file(!source.file);
                if (cyui::iconButton(cyui::icon::add, tr("Add a reference image to compare (Ctrl+R)").c_str())) want_reference = true;
            }
            ImGui::SameLine();
            cyui::toolbarSeparator();
            ImGui::SameLine();

            const auto tasks = ui::selected_tasks(workspace.tasks, availability).size();
            const auto tasks_label = tr("Analyses") + " (" + std::to_string(tasks) + ")###tasks";
            const auto analyze_label = label("Analyze (F5)");
            const auto spacing = ImGui::GetStyle().ItemSpacing.x;
            auto right = cyui::buttonWidth(tasks_label.c_str()) + cyui::buttonWidth(analyze_label.c_str()) +
                         ImGui::GetFrameHeight() + spacing * 3;
            const auto status = busy() ? tr(caption(job)) : std::string{};
            if (busy()) right += ImGui::CalcTextSize(status.c_str()).x + cyui::dp(24) + spacing * 2;
            const auto room = ImGui::GetContentRegionAvail().x - right - spacing;

            const auto start = ImGui::GetCursorScreenPos();
            auto* draw = ImGui::GetWindowDrawList();
            const auto& p = cyui::palette();
            const auto y = start.y + (ImGui::GetFrameHeight() - ImGui::GetFontSize()) * 0.5f;
            if (source.file) {
                std::string format(format_name(source.file->format()));
                std::ranges::transform(format, format.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
                std::string details = format;
                if (source.pixels) details += "  ·  " + std::to_string(source.pixels->width) + " x " + std::to_string(source.pixels->height);
                details += "  ·  " + ui::format_bytes(source.file->bytes().size());
                if (frame) details += "  ·  " + tr("Frame") + " " + std::to_string(frame);
                auto name_width = 0.0f;
                {
                    const cyui::ScopedFont bold(cyui::boldFont());
                    name_width = std::min(ImGui::CalcTextSize(source.file->name().c_str()).x, std::max(0.0f, room * 0.5f));
                    cyui::clippedText(draw, {start.x, y}, name_width, p.text, source.file->name().c_str());
                }
                auto x = start.x + name_width + cyui::dp(12);
                const auto details_width = std::min(ImGui::CalcTextSize(details.c_str()).x, std::max(0.0f, start.x + room - x));
                cyui::clippedText(draw, {x, y}, details_width, p.textDim, details.c_str());
                x += details_width + cyui::dp(14);
                auto used = x - start.x;
                if (reference.file && start.x + room - x > cyui::dp(90)) {
                    const auto reference_text = tr("Reference") + ": " + reference.file->name();
                    const auto width = std::min(ImGui::CalcTextSize(reference_text.c_str()).x, start.x + room - x - ImGui::GetFrameHeight() - cyui::dp(6));
                    cyui::clippedText(draw, {x, y}, width, p.info, reference_text.c_str());
                    ImGui::Dummy({x + width + cyui::dp(4) - start.x, ImGui::GetFrameHeight()});
                    ImGui::SameLine(0, 0);
                    const cyui::ScopedDisabled disabled(busy());
                    if (cyui::iconButton(cyui::icon::close, tr("Remove the reference").c_str())) remove_reference = true;
                    used = -1;
                }
                if (used >= 0) ImGui::Dummy({std::max(1.0f, used), ImGui::GetFrameHeight()});
            } else {
                cyui::clippedText(draw, {start.x, y}, std::max(0.0f, room), p.textFaint, tr("No image open").c_str());
                ImGui::Dummy({1, ImGui::GetFrameHeight()});
            }

            ImGui::SameLine();
            cyui::alignRight(right);
            if (busy()) {
                cyui::spinner("##busy");
                ImGui::SameLine();
                cyui::textDim("%s", status.c_str());
                ImGui::SameLine();
            }
            if (cyui::button(tasks_label.c_str()) || std::exchange(want_tasks, false)) ImGui::OpenPopup("##tasks-popup");
            if (ImGui::IsItemHovered()) cyui::tooltip(tr("Choose the analyses to run").c_str());
            ImGui::SameLine();
            {
                const cyui::ScopedDisabled disabled(!source.file || busy() || !tasks);
                if (cyui::primaryButton(analyze_label.c_str())) want_analyze = true;
            }
            ImGui::SameLine();
            {
                const cyui::ScopedDisabled disabled(!source.file || busy());
                if (cyui::iconButton(cyui::icon::exportFile, tr("Export").c_str())) ImGui::OpenPopup("##export-popup");
            }
            if (ImGui::BeginPopup("##export-popup")) {
                if (ImGui::MenuItem(label("Export HTML report...").c_str(), "Ctrl+Shift+E")) want_html = true;
                cyui::textFaint("%s", tr("Readable report with maps, findings, notes and journal. Print it or save it as PDF from the browser.").c_str());
                ImGui::Separator();
                if (ImGui::MenuItem(label("Export JSON data...").c_str(), "Ctrl+E", false, static_cast<bool>(exportable()))) want_export = true;
                cyui::textFaint("%s", tr("Complete machine-readable results.").c_str());
                ImGui::EndPopup();
            }
            if (ImGui::BeginPopup("##tasks-popup")) {
                (void)ui::draw_task_selection(workspace.tasks, availability);
                cyui::divider();
                if (cyui::ghostButton(label("Settings and availability...").c_str())) {
                    ImGui::CloseCurrentPopup();
                    open_settings();
                }
                ImGui::EndPopup();
            }
        }
        cyui::endTopBar();
    }

    void status() {
        if (cyui::beginStatusBar("##app-status")) {
            if (busy()) {
                cyui::statusText(cyui::Tone::accent, "%s", tr(caption(job)).c_str());
            } else if (!source.file) {
                cyui::statusText(cyui::Tone::neutral, "%s", tr("Open or drop an image.").c_str());
            } else if (!source.warning.empty() || !reference.warning.empty()) {
                cyui::statusText(cyui::Tone::warning, "%s", (source.warning.empty() ? reference.warning : source.warning).c_str());
            } else {
                cyui::statusText(cyui::Tone::neutral, "%s", tr("Ready").c_str());
            }
            if (source.pixels) {
                ImGui::SameLine(0, cyui::dp(18));
                cyui::statusText(cyui::Tone::neutral, "%s %s   %s %zu   %s", tr("Decoder").c_str(), source.pixels->decoder.c_str(),
                                 tr("Frame").c_str(), frame,
                                 reference.file ? (tr("Reference") + " " + reference.file->name()).c_str() : tr("No reference").c_str());
            }
            if (report) {
                ImGui::SameLine(0, cyui::dp(18));
                cyui::statusText(cyui::Tone::neutral, "%zu %s", report->results.size(), tr("results").c_str());
            }
        }
        cyui::endStatusBar();
    }

    bool nav_item(const char* icon, const std::string& name, bool active, bool compact, const char* badge = nullptr) {
        if (compact) {
            const auto tip = badge ? name + " (" + badge + ")" : name;
            return cyui::iconButton(icon, tip.c_str(), active, 0,
                                    {ImGui::GetContentRegionAvail().x, ImGui::GetFrameHeight() + cyui::dp(6)});
        }
        return cyui::sidebarItem(icon, name.c_str(), active, badge);
    }

    void sidebar() {
        const bool compact = ImGui::GetMainViewport()->WorkSize.x < cyui::dp(1080);
        if (cyui::beginSidebar("##navigation", compact ? 58.0f : 226.0f)) {
            if (!compact) cyui::sidebarHeader("CyImageLab");
            else cyui::space(4);
            if (!compact) cyui::sidebarGroup(tr("INVESTIGATION").c_str());
            const auto results = report ? std::to_string(report->results.size()) : std::string{};
            const auto warnings = source.inspection && !source.inspection->warnings.empty()
                ? std::to_string(source.inspection->warnings.size()) : std::string{};
            if (nav_item(cyui::icon::home, tr("Overview") + (compact ? " (Ctrl+1)" : ""), page == Page::overview, compact))
                page = Page::overview;
            if (nav_item(cyui::icon::search, tr("Investigation") + (compact ? " (Ctrl+2)" : ""), page == Page::investigation, compact,
                         results.empty() ? nullptr : results.c_str()))
                page = Page::investigation;
            if (nav_item(cyui::icon::code, tr("File structure") + (compact ? " (Ctrl+3)" : ""), page == Page::structure, compact,
                         warnings.empty() ? nullptr : warnings.c_str()))
                page = Page::structure;
            const auto pieces = case_file.items.empty() ? std::string{} : std::to_string(case_file.items.size());
            if (nav_item(cyui::icon::library, tr("Investigation file") + (compact ? " (Ctrl+5)" : ""), page == Page::case_file, compact,
                         pieces.empty() ? nullptr : pieces.c_str()))
                page = Page::case_file;
            if (toolbox.draw_navigation(page == Page::tool, compact)) page = Page::tool;
            if (compact) cyui::divider(4);
            else cyui::sidebarGroup(tr("ASSISTANCE").c_str());
            {
                const cyui::ScopedDisabled disabled(!can_describe());
                if (nav_item(cyui::icon::camera, tr("AI vision") + (compact ? " (Ctrl+I)" : ""), show_ai, compact)) show_ai = true;
            }
            if (!vision_error.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) cyui::tooltip(vision_error.c_str());
            if (nav_item(cyui::icon::settings, tr("Settings") + (compact ? " (Ctrl+,)" : ""), show_configuration, compact))
                open_settings();
        }
        cyui::endSidebar();
    }

    void page_header(const char* title, const std::string& subtitle) {
        cyui::heading(tr(title).c_str(), 2);
        if (!subtitle.empty()) {
            ImGui::SameLine(0, cyui::dp(12));
            const auto avail = ImGui::GetContentRegionAvail().x;
            const auto pos = ImGui::GetCursorScreenPos();
            const auto offset = (ImGui::GetTextLineHeight() * 1.2f - ImGui::GetTextLineHeight()) * 0.5f;
            cyui::clippedText(ImGui::GetWindowDrawList(), {pos.x, pos.y + offset + cyui::dp(2)}, avail,
                              cyui::palette().textFaint, subtitle.c_str());
            ImGui::NewLine();
        }
        cyui::space(4);
    }

    // ---- Pages -------------------------------------------------------------------------------------

    ui::WorkspaceInput workspace_input() const {
        ui::WorkspaceInput input;
        input.viewer.image = source.view();
        input.viewer.reference = reference.view();
        input.can_analyze = static_cast<bool>(source.file);
        input.actions_enabled = !busy();
        input.show_header = false;
        input.show_actions = false;
        input.show_origin = false;
        input.show_settings = true;
        input.show_file_actions = false;
        input.availability = availability;
        return input;
    }

    void draw_overview_page() {
        page_header("Overview", source.file ? tr("Summary of the file, its origin and the points of attention") : std::string{});
        if (report && (origin_report != report.get() || origin_revision != report_revision)) {
            origin = summarize_origin(*report);
            origin_report = report.get();
            origin_revision = report_revision;
        }
        OverviewInput input;
        input.file = source.file.get();
        input.pixels = source.pixels.get();
        input.texture = source.image();
        input.decode_warning = source.warning;
        input.reference = reference.file.get();
        input.inspection = source.inspection ? &*source.inspection : nullptr;
        input.report = report.get();
        input.origin = report ? &origin : nullptr;
        input.selected_tasks = ui::selected_tasks(workspace.tasks, availability).size();
        input.frame = frame;
        input.busy = busy();
        input.analyzing = job == Job::analyze;
        input.has_vision = !providers.empty() && source.pixels;
        input.recent = recent;
        const auto actions = draw_overview(input);
        want_open |= actions.open_image;
        want_reference |= actions.open_reference;
        want_analyze |= actions.analyze;
        want_tasks |= actions.choose_tasks;
        if (actions.clear_reference) remove_reference = true;
        if (actions.open_structure) page = Page::structure;
        if (actions.open_investigation) page = Page::investigation;
        if (actions.open_vision && can_describe()) show_ai = true;
        if (actions.open_recent && !busy()) want_path = utf8_path(*actions.open_recent);
        if (actions.open_tool) {
            toolbox.select(*actions.open_tool);
            page = Page::tool;
        }
        if (actions.show_result && report) {
            ui::select_report_item(workspace.report, *report, report_revision, actions.show_result->first,
                                   actions.show_result->second);
            page = Page::investigation;
        }
    }

    void draw_investigation_page() {
        page_header("Investigation", tr("Choose a result on the left, read its maps in the viewer and its findings on the right."));
        if (!source.file) {
            cyui::emptyState(tr("No image").c_str(), tr("Open an image to start an investigation.").c_str(), cyui::icon::search);
            const auto caption_text = tr("Open an image (Ctrl+O)");
            ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetContentRegionAvail().x - cyui::buttonWidth(caption_text.c_str())) * 0.5f));
            if (cyui::primaryButton(caption_text.c_str())) want_open = true;
            return;
        }
        auto input = workspace_input();
        input.report = report.get();
        input.report_revision = report_revision;
        input.running = job == Job::analyze || job == Job::vision;
        const auto actions = ui::draw_workspace("##analysis-workspace", workspace, input);
        if (actions.analyze) want_analyze = true;
        if (actions.open_settings) open_settings();
    }

    void draw_structure_page() {
        std::string subtitle = tr("Blocks, checksums and original bytes of the file");
        if (source.file) subtitle = source.file->name() + "  ·  " + subtitle;
        page_header("File structure", subtitle);
        const auto selection = structures.draw(source.file.get(), source.inspection ? &*source.inspection : nullptr,
                                               source.structure_warning, source.revision);
        if (!selection || busy()) return;
        const auto path = pick_file(window, "Export block", FileDialog::binary);
        if (!path.empty()) start(Job::save_bytes, [path, image = source.file, range = *selection] {
            save_byte_range(path, *image, range);
            return Exported{path, false};
        });
    }

    void export_processed() {
        if (!source.pixels || busy()) return;
        auto render = lab.renderer();
        if (!render) return;
        const auto path = pick_file(window, "Export processed image", FileDialog::png, L"processed.png");
        if (path.empty()) return;
        start(Job::save, [path, render = std::move(render), pixels = source.pixels, detail = lab.describe()] {
            const auto image = render(*pixels);
            const auto bytes = to_rgba8(image);
            save_png(path, image.width, image.height, bytes);
            return Exported{path, false, true, detail};
        });
    }

    void open_shader() {
        const auto path = pick_file(window, "Open a shader", FileDialog::shader_open);
        if (path.empty()) return;
        std::error_code failure;
        const auto size = fs::file_size(path, failure);
        if (failure) throw std::runtime_error(tr("Could not read the shader file."));
        if (size > max_shader_source) throw std::runtime_error(tr("The shader file is larger than 256 KB."));
        std::ifstream stream(path, std::ios::binary);
        std::string code((std::istreambuf_iterator<char>(stream)), {});
        if (stream.bad()) throw std::runtime_error(tr("Could not read the shader file."));
        if (code.starts_with("\xEF\xBB\xBF")) code.erase(0, 3);
        auto extension = path.extension().wstring();
        std::ranges::transform(extension, extension.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        const auto language = extension == L".hlsl" || extension == L".fx" ? ShaderLanguage::hlsl :
                              extension == L".glsl" || extension == L".comp" ? ShaderLanguage::glsl : lab.shader_language();
        lab.set_shader(std::move(code), language);
    }

    void save_shader() {
        const auto hlsl = lab.shader_language() == ShaderLanguage::hlsl;
        const auto path = pick_file(window, "Save the shader", FileDialog::shader_save, hlsl ? L"shader.hlsl" : L"shader.glsl");
        if (path.empty()) return;
        auto temporary = path;
        temporary += L".tmp";
        {
            std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
            stream.write(lab.shader_code().data(), static_cast<std::streamsize>(lab.shader_code().size()));
            if (!stream) throw std::runtime_error(tr("Could not write the shader file."));
        }
        std::error_code failure;
        fs::rename(temporary, path, failure);
        if (failure) {
            fs::remove(temporary, failure);
            throw std::runtime_error(tr("Could not write the shader file."));
        }
        cyui::notify(tr("Shader saved").c_str(), cyui::Tone::success);
    }

    void draw_processing_page(LabMode mode) {
        const auto room = ImGui::GetContentRegionAvail();
        const auto column = mode == LabMode::shader ? std::clamp(room.x * 0.4f, cyui::dp(340), cyui::dp(640))
                                                    : std::clamp(room.x * 0.28f, cyui::dp(280), cyui::dp(380));
        LabActions actions;
        if (ImGui::BeginChild("##lab-panel", {column, 0}, ImGuiChildFlags_Borders)) {
            actions = lab.draw_panel(runtime, source.pixels, source.revision, mode, busy());
        }
        ImGui::EndChild();
        want_png |= actions.export_png;
        want_shader_open |= actions.open_shader;
        want_shader_save |= actions.save_shader;
        if (actions.open_settings) open_settings();
        ImGui::SameLine();
        if (lab_texture_revision != lab.preview_revision()) {
            lab_texture_revision = lab.preview_revision();
            lab_texture.Reset();
            if (const auto* shown = lab.preview()) lab_texture = upload(device, *shown);
        }
        if (ImGui::BeginChild("##lab-result", {0, 0})) {
            if (!source.file) {
                cyui::emptyState(tr("No image").c_str(), tr("Open an image first.").c_str(), cyui::icon::photo);
            } else {
                ui::ViewerInput input;
                input.image = source.view();
                const auto processed = tr("Processed"), original = tr("Original");
                if (lab_texture && source.pixels) {
                    input.reference = source.view();
                    input.image.texture = {static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(lab_texture.Get())),
                                           static_cast<int>(source.pixels->width), static_cast<int>(source.pixels->height)};
                    input.image.pixels = lab.result_pixels();
                    input.image.revision = source.revision;
                    input.image_label = processed;
                    input.reference_label = original;
                }
                const auto histogram = cyui::dp(96);
                const auto height = std::max(cyui::dp(160), ImGui::GetContentRegionAvail().y - histogram - cyui::dp(8));
                (void)ui::draw_viewer("##lab-viewer", lab_viewer, input, {0, height});
                lab.draw_histogram(histogram);
            }
        }
        ImGui::EndChild();
    }

    void draw_tool_page() {
        if (toolbox.selected() == Tool::filters || toolbox.selected() == Tool::shader) {
            draw_processing_page(toolbox.selected() == Tool::shader ? LabMode::shader : LabMode::filters);
            return;
        }
        const auto shown = shown_tool_report();
        const auto room = ImGui::GetContentRegionAvail();
        const auto column = std::clamp(room.x * 0.27f, cyui::dp(270), cyui::dp(360));
        ToolPanelActions commands;
        if (ImGui::BeginChild("##tool-panel", {column, 0}, ImGuiChildFlags_Borders)) {
            commands = toolbox.draw(runtime, static_cast<bool>(source.file), source.pixels.get(),
                                    reference.pixels.get(), static_cast<bool>(shown), busy());
        }
        ImGui::EndChild();
        ImGui::SameLine();
        if (commands.run && source.file) {
            last_tool = describe_tool(*commands.run, reference.file.get());
            start(Job::manual, [this, request = *commands.run, image = source.file, pixels = source.pixels,
                               ref = reference.file, ref_pixels = reference.pixels] {
                return ManualResult{run_tool(runtime, request, *image, pixels.get(), ref.get(), ref_pixels.get()), request.tool};
            });
        }
        if (commands.export_report && shown) want_export = true;
        want_reference |= commands.open_reference;
        if (ImGui::BeginChild("##tool-result-area", {0, 0})) {
            if (!source.file) {
                cyui::emptyState(tr("No image").c_str(), tr("Open an image first.").c_str(), cyui::icon::photo);
            } else {
                auto input = workspace_input();
                input.report = shown.get();
                input.report_revision = tool_revision;
                input.show_result_list = false;
                input.running = job == Job::manual;
                const auto hint = tr("Set the parameters on the left, then run the tool. Its map and findings appear here.");
                input.empty_message = hint;
                (void)ui::draw_workspace("##tool-result", workbench, input);
            }
        }
        ImGui::EndChild();
    }

    void draw_case_page() {
        page_header("Investigation file", tr("Evidence, notes and timestamped journal of the investigation"));
        const auto actions = case_view.draw(case_file, source.file ? std::string_view(source.file->digest()) : std::string_view{}, busy());
        want_case_new |= actions.new_case;
        want_case_open |= actions.open_case;
        want_case_save |= actions.save;
        want_case_save_as |= actions.save_as;
        if (actions.open_item && !busy()) want_path = utf8_path(*actions.open_item);
    }

    void finish_setup() {
        configuration.data["setup_done"] = true;
        try { save_config(configuration); }
        catch (const std::exception&) {}
    }

    void download_models(std::vector<std::string> profiles) {
        auto config = configuration;
        auto enabled = config.data.contains("model_profiles") && config.data["model_profiles"].is_array()
            ? config.data["model_profiles"] : Json::array();
        for (const auto& id : profiles) {
            if (std::ranges::find(enabled, Json(id)) == enabled.end()) enabled.push_back(id);
        }
        config.data["model_profiles"] = enabled;
        config.data["recent_files"] = recent;
        settings_feedback = tr("Downloading and verifying model files");
        start(Job::configure, [config = std::move(config), profiles = std::move(profiles)]() mutable {
            for (const auto& id : profiles) install_model(config, id);
            WorkspaceEngine updated(config, query_model_hub(config));
            save_config(config);
            return Reconfigured{std::move(config), std::move(updated)};
        });
        case_file.log(tr("Models downloaded"), [&] {
            std::string list;
            for (const auto& id : profiles) list += (list.empty() ? "" : ", ") + id;
            return list;
        }());
    }

    // ---- Dialogs -----------------------------------------------------------------------------------

    void dialogs() {
        if (show_ai && !providers.empty() && cyui::beginModal(label("AI vision").c_str(), &show_ai, 560)) {
            {
                const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
                ImGui::TextWrapped("%s", tr("Describe the image with a multimodal model. The answer and its boxes appear in Investigation.").c_str());
            }
            cyui::space(4);
            if (cyui::beginProperties("##vision-options", 130)) {
                cyui::property(tr("Provider").c_str());
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##provider", providers[provider].label.c_str())) {
                    for (std::size_t i = 0; i < providers.size(); ++i) {
                        const bool selected = i == provider;
                        if (ImGui::Selectable(providers[i].label.c_str(), selected) && !selected) {
                            provider = i;
                            set_input(endpoint, providers[i].endpoint);
                            credential_override.fill(0);
                            model.fill(0);
                        }
                        if (selected) ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                cyui::property(tr("Endpoint").c_str());
                ImGui::SetNextItemWidth(-1);
                ImGui::InputText("##endpoint", endpoint.data(), endpoint.size());
                cyui::property(tr("Model").c_str());
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##model", tr("Model ID").c_str(), model.data(), model.size());
                cyui::property(tr("Credential").c_str());
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##credential", providers[provider].credential_env.c_str(),
                    credential_override.data(), credential_override.size());
                cyui::property(tr("Prompt").c_str());
                ImGui::SetNextItemWidth(-1);
                ImGui::InputTextWithHint("##prompt", tr("Optional question").c_str(), prompt.data(), prompt.size());
                cyui::endProperties();
            }
            cyui::callout(cyui::Tone::info, tr("The selected endpoint receives an image preview and your prompt.").c_str());
            const bool ready = !busy() && source.pixels && std::string_view(model.data()).find_first_not_of(" \t")
                != std::string_view::npos && endpoint.front();
            {
                const cyui::ScopedDisabled disabled(!ready);
                if (cyui::primaryButton(label("Send preview").c_str())) {
                    const VisionSettings vision_settings{providers[provider], model.data(), endpoint.data(), prompt.data(),
                                                 credential_override.data(), cyui::locale() == "fr"};
                    cancellation = {};
                    last_vision = providers[provider].label + " · " + std::string(model.data());
                    start(Job::vision, [config = configuration, pixels = source.pixels,
                                        vision_settings, cancel = cancellation] {
                        return describe_image(config, *pixels, vision_settings, cancel);
                    });
                    ImGui::CloseCurrentPopup();
                    show_ai = false;
                }
            }
            ImGui::SameLine();
            if (cyui::ghostButton(label("Cancel").c_str()) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                ImGui::CloseCurrentPopup();
                show_ai = false;
            }
            cyui::endModal();
        }
        if (show_frame && cyui::beginModal(label("Go to frame").c_str(), &show_frame, 360)) {
            if (cyui::beginProperties("##frame-options")) {
                cyui::property(tr("Frame number").c_str());
                ImGui::SetNextItemWidth(-1);
                ImGui::InputInt("##frame", &requested_frame);
                cyui::endProperties();
            }
            bool changed = false;
            {
                const cyui::ScopedDisabled disabled(requested_frame < 0 || requested_frame > 100000 || busy());
                changed = cyui::primaryButton(label("Go to frame").c_str());
            }
            ImGui::SameLine();
            if (changed || cyui::ghostButton(label("Cancel").c_str()) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                ImGui::CloseCurrentPopup();
                show_frame = false;
            }
            cyui::endModal();
            if (changed && source.file && static_cast<std::size_t>(requested_frame) != frame) {
                open_frame(static_cast<std::size_t>(requested_frame));
            }
        }
        if (show_shortcuts && cyui::beginModal(label("Keyboard shortcuts").c_str(), &show_shortcuts, 520)) {
            const auto group = [](const char* title, std::initializer_list<std::pair<const char*, const char*>> rows) {
                cyui::sectionTitle(tr(title).c_str());
                if (ImGui::BeginTable(title, 2, ImGuiTableFlags_SizingStretchProp)) {
                    for (const auto& [keys, action] : rows) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        cyui::kbd(keys);
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(tr(action).c_str());
                    }
                    ImGui::EndTable();
                }
                cyui::space(4);
            };
            group("Global", {{"Ctrl+O", "Open an image"}, {"Ctrl+R", "Add a reference"}, {"F5", "Run the selected analyses"},
                             {"Ctrl+E", "Export JSON data..."}, {"Ctrl+Shift+E", "Export HTML report..."}, {"Ctrl+S", "Save investigation"},
                             {"Ctrl+1 - 5", "Switch page"}, {"Ctrl+I", "AI vision dialog"},
                             {"Ctrl+,", "Settings dialog"}, {"F1", "User manual"}});
            group("Viewer (pointer over the image)", {{"F", "Fit the image"}, {"1", "Actual pixels"}, {"+  -", "Zoom in or out"},
                             {"Wheel", "Zoom in or out"}, {"Middle drag or Space + drag", "Pan"}, {"Alt", "Pixel values tooltip"}});
            if (cyui::modalButtons(tr("Close").c_str(), nullptr) != 0) show_shortcuts = false;
            cyui::endModal();
        }
        if (show_about && cyui::beginModal(label("About CyImageLab").c_str(), &show_about, 480)) {
            cyui::heading("CyImageLab", 1);
            cyui::textDim("%s", tr("Image forensics workbench").c_str());
            cyui::space(6);
            if (cyui::beginProperties("##about", 110)) {
                cyui::property(tr("Version").c_str());
                ImGui::TextUnformatted(CYIMAGELAB_VERSION);
                cyui::property(tr("License").c_str());
                ImGui::TextUnformatted("MIT");
                cyui::endProperties();
            }
            {
                const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
                ImGui::TextWrapped("%s", tr("The engine reads the original bytes and decoded pixels and records every measurement in a structured report. Scores and maps are clues to cross-check, not verdicts.").c_str());
            }
            cyui::space(6);
            if (cyui::linkText(tr("User manual").c_str())) open_manual();
            if (cyui::modalButtons(tr("Close").c_str(), nullptr) != 0) show_about = false;
            cyui::endModal();
        }
        if (show_setup && setup) {
            if (auto request = setup->draw(&show_setup, runtime, availability, busy(), settings_feedback)) {
                if (!request->download_profiles.empty()) download_models(std::move(request->download_profiles));
                if (request->finished) finish_setup();
                if (request->open_settings) open_settings();
            }
            if (!show_setup) setup.reset();
        }
        if (show_discard && cyui::beginModal(label("Discard the current investigation?").c_str(), &show_discard, 440)) {
            ImGui::TextWrapped("%s", tr("The current investigation has not been saved. Its journal and notes will be lost.").c_str());
            if (cyui::modalButtons(tr("Discard").c_str(), tr("Cancel").c_str(), true) == 1) {
                const auto next = std::exchange(discard_next, Discard::none);
                case_file.file.clear();
                case_file.items.clear();
                case_file.notes.clear();
                if (next == Discard::new_case) new_case();
                else if (next == Discard::open_case) want_case_open = true;
            }
            cyui::endModal();
        }
        if (show_configuration && settings) {
            if (auto request = settings->draw(&show_configuration, busy(), settings_feedback, runtime,
                                              model_refresh.valid())) {
                apply_settings(std::move(*request));
            }
            if (!show_configuration && job != Job::configure) settings.reset();
        }
    }

    void draw() {
        poll();
        poll_model_hub();
        availability = task_availability(runtime);
        shortcuts();
        menu();
        top_bar();
        status();
        sidebar();
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        const auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
                         | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus;
        const bool visible = [&] {
            const cyui::ScopedVar padding(ImGuiStyleVar_WindowPadding, cyui::dp(14, 10));
            return ImGui::Begin("##cyimagelab-desktop", nullptr, flags);
        }();
        if (visible) {
            try {
                if (!error.empty()) {
                    cyui::callout(cyui::Tone::error, error.c_str());
                    if (cyui::ghostButton(label("Dismiss").c_str())) error.clear();
                }
                switch (page) {
                case Page::overview: draw_overview_page(); break;
                case Page::investigation: draw_investigation_page(); break;
                case Page::structure: draw_structure_page(); break;
                case Page::tool: draw_tool_page(); break;
                case Page::case_file: draw_case_page(); break;
                }
            } catch (const std::exception& failure) {
                error = failure.what();
            }
        }
        ImGui::End();
        try {
            dialogs();
            handle_requests();
        } catch (const std::exception& failure) {
            error = failure.what();
        }
    }
};

Desktop::Desktop(NativeWindow window, NativeRenderer* device, const AppConfig& config, Installer& installer,
                 std::optional<Installer::Reply> startup, std::string updated_from)
    : impl_(std::make_unique<Impl>(window, device, config, installer, std::move(startup), std::move(updated_from))) {}
Desktop::~Desktop() = default;
void Desktop::open(const fs::path& path) { impl_->open(path); }
void Desktop::draw() { impl_->draw(); }
void Desktop::poll_installer() { impl_->poll_installer(); }
bool Desktop::prepare_close() { return impl_->prepare_close(); }

} // namespace cyimagelab::app
