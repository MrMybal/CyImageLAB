#include "desktop.hpp"

#include "ai.hpp"
#include "overview.hpp"
#include "settings.hpp"
#include "structure_view.hpp"
#include "toolbox.hpp"

#include <cyimagelab/ui/workspace.hpp>
#include <cyui/Core.h>

#include <commdlg.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <future>
#include <utility>

namespace cyimagelab::app {
namespace fs = std::filesystem;
namespace {
using Microsoft::WRL::ComPtr;

constexpr std::size_t max_recent_files = 8;

void register_translations() {
    cyui::registerTranslations("fr", {
        {"app.AI vision", "Vision IA"}, {"app.View", "Affichage"}, {"app.Language", "Langue"},
        {"app.Theme", "Thème"}, {"app.Settings", "Paramètres"}, {"app.Configuration", "Configuration"},
        {"app.Help", "Aide"}, {"app.User manual", "Manuel utilisateur"},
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

enum class FileDialog { open, json, binary };

fs::path pick_file(HWND owner, const char* title, FileDialog purpose = FileDialog::open) {
    std::wstring path(32768, L'\0');
    const bool save = purpose != FileDialog::open;
    if (purpose == FileDialog::json) path.replace(0, 11, L"report.json");
    if (purpose == FileDialog::binary) path.replace(0, 9, L"block.bin");
    std::wstring filter;
    const auto append = [&](std::wstring_view name, std::wstring_view pattern) {
        filter += name;
        filter += L'\0';
        filter += pattern;
        filter += L'\0';
    };
    if (purpose == FileDialog::json) append(L"JSON (*.json)", L"*.json");
    else if (purpose == FileDialog::binary) append(L"BIN (*.bin)", L"*.bin");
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
    dialog.lpstrDefExt = purpose == FileDialog::json ? L"json" : save ? L"bin" : nullptr;
    if ((save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog))) return fs::path(path.c_str());
    if (CommDlgExtendedError()) throw std::runtime_error("The file dialog could not be opened.");
    return {};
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

ComPtr<ID3D11ShaderResourceView> upload(ID3D11Device* device, const ui::RgbaPreview& preview) {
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
}

struct Document {
    std::shared_ptr<const Image> file;
    std::shared_ptr<const Pixels> pixels;
    ComPtr<ID3D11ShaderResourceView> texture;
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
struct Exported {};
struct Reconfigured { AppConfig config; WorkspaceEngine runtime; };
struct ManualResult { Report report; Tool tool; };
using Completion = std::variant<Loaded, ReferenceLoaded, Report, AnalysisResult, Exported, Reconfigured, ManualResult>;
enum class Job { none, open, reference, analyze, vision, save, save_bytes, configure, manual };
enum class Page { overview, investigation, structure, tool };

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
} // namespace

struct Desktop::Impl {
    HWND window;
    ID3D11Device* device;
    AppConfig configuration;
    WorkspaceEngine runtime;
    std::optional<Settings> settings;
    std::string settings_feedback;
    ui::WorkspaceState workspace;
    ui::WorkspaceState workbench;
    Toolbox toolbox;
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
    bool show_shortcuts = false, show_about = false;
    bool export_map_samples = false;
    std::vector<std::string> recent;
    std::vector<ui::TaskAvailability> availability;
    OriginSummary origin;
    const Report* origin_report = nullptr;
    std::uint64_t origin_revision = 0;
    // Requests collected during the frame and handled once it is drawn (file dialogs block).
    bool want_open = false, want_reference = false, want_analyze = false, want_export = false, want_tasks = false;
    std::optional<fs::path> want_path;

    Impl(HWND handle, ID3D11Device* renderer, const AppConfig& config)
        : window(handle), device(renderer), configuration(config), runtime(config) {
        register_translations();
        register_settings_translations();
        register_toolbox_translations();
        register_structure_translations();
        register_overview_translations();
        workspace.tasks = {true, true, true, false, true, false, true, true, true, true};
        if (const auto found = config.data.find("recent_files"); found != config.data.end() && found->is_array()) {
            for (const auto& item : *found) {
                if (item.is_string() && recent.size() < max_recent_files) recent.push_back(item.get<std::string>());
            }
        }
        try { providers = vision_providers(); }
        catch (const std::exception& failure) { vision_error = failure.what(); }
        const auto ai = config.data.contains("ai") && config.data["ai"].is_object() ? config.data["ai"] : Json::object();
        (void)cyui::setLocale(json_string(config.data, "language", "en").c_str());
        (void)cyui::setTheme(json_string(config.data, "theme", "mid-grey").c_str());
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

    void open_settings() {
        try {
            if (!settings) settings.emplace(configuration);
            show_configuration = true;
        } catch (const std::exception& failure) {
            error = failure.what();
        }
    }

    void apply_settings(SettingsRequest request) {
        request.config.data["language"] = cyui::locale();
        request.config.data["theme"] = cyui::currentThemeKey();
        request.config.data["recent_files"] = recent;
        settings_feedback = tr(request.download_profile.empty() ? "Configuring analysis" : "Downloading and verifying model files");
        start(Job::configure, [request = std::move(request)]() mutable {
            if (!request.download_profile.empty()) install_model(request.config, request.download_profile);
            WorkspaceEngine updated(request.config);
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
            return Exported{};
        });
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
                if (page == Page::structure && !source.inspection) page = Page::overview;
            } else if (auto* ref = std::get_if<ReferenceLoaded>(&completed)) {
                reference = received(std::move(ref->image));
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
                cyui::notify(message.c_str(), cyui::Tone::success);
            } else if (auto* vision = std::get_if<AnalysisResult>(&completed)) {
                set_vision(std::move(*vision));
                page = Page::investigation;
            } else if (auto* manual = std::get_if<ManualResult>(&completed)) {
                tool_report = std::make_shared<Report>(std::move(manual->report));
                report_tool = manual->tool;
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
                configuration = std::move(configured->config);
                runtime = std::move(configured->runtime);
                if (show_configuration) settings.emplace(configuration);
                else settings.reset();
                settings_feedback = tr("Settings saved. Run a new analysis to use them.");
                cyui::notify(settings_feedback.c_str(), cyui::Tone::success);
            } else {
                cyui::notify(tr(finished == Job::save_bytes ? "Block exported" : "Report exported").c_str(), cyui::Tone::success);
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
        reference = {};
        reset_report();
    }

    void open_manual() {
        const auto manual = executable_directory() / "Documentation/Documentation.html";
        std::error_code failure;
        std::wstring url(32768, L'\0');
        auto length = static_cast<DWORD>(url.size());
        if (fs::is_regular_file(manual, failure) && SUCCEEDED(UrlCreateFromPathW(manual.c_str(), url.data(), &length, 0))) {
            url.resize(std::char_traits<wchar_t>::length(url.c_str()));
            url += cyui::locale() == "fr" ? L"#/fr/overview" : L"#/en/overview";
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32)
                return;
        }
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
        if (pressed(ImGuiKey_E)) want_export = true;
        if (pressed(ImGuiKey_I) && can_describe()) show_ai = true;
        if (pressed(ImGuiKey_Comma)) open_settings();
        if (pressed(ImGuiKey_1) || pressed(ImGuiKey_Keypad1)) page = Page::overview;
        if (pressed(ImGuiKey_2) || pressed(ImGuiKey_Keypad2)) page = Page::investigation;
        if (pressed(ImGuiKey_3) || pressed(ImGuiKey_Keypad3)) page = Page::structure;
        if (pressed(ImGuiKey_4) || pressed(ImGuiKey_Keypad4)) page = Page::tool;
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
            if (ImGui::MenuItem(label("Export report...").c_str(), "Ctrl+E", false, exportable() && !busy())) want_export = true;
            ImGui::MenuItem(label("Include map values in exports").c_str(), nullptr, &export_map_samples);
            ImGui::Separator();
            if (ImGui::MenuItem(label("Quit").c_str(), "Alt+F4")) PostMessageW(window, WM_CLOSE, 0, 0);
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
            if (ImGui::MenuItem(label("Keyboard shortcuts").c_str())) show_shortcuts = true;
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
                const cyui::ScopedDisabled disabled(!exportable() || busy());
                if (cyui::iconButton(cyui::icon::exportFile, tr("Export the report as JSON (Ctrl+E)").c_str())) want_export = true;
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
            return Exported{};
        });
    }

    void draw_tool_page() {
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
                             {"Ctrl+E", "Export the report"}, {"Ctrl+1 - 4", "Switch page"}, {"Ctrl+I", "AI vision dialog"},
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
                ImGui::TextUnformatted("0.5.0");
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
        if (show_configuration && settings) {
            if (auto request = settings->draw(&show_configuration, busy(), settings_feedback, runtime)) {
                apply_settings(std::move(*request));
            }
            if (!show_configuration && job != Job::configure) settings.reset();
        }
    }

    void draw() {
        poll();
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

Desktop::Desktop(HWND window, ID3D11Device* device, const AppConfig& config)
    : impl_(std::make_unique<Impl>(window, device, config)) {}
Desktop::~Desktop() = default;
void Desktop::open(const fs::path& path) { impl_->open(path); }
void Desktop::draw() { impl_->draw(); }

} // namespace cyimagelab::app
