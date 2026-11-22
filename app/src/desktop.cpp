#include "desktop.hpp"

#include "ai.hpp"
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
#include <future>
#include <utility>

namespace cyimagelab::app {
namespace fs = std::filesystem;
namespace {
using Microsoft::WRL::ComPtr;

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
        {"app.Remove reference", "Retirer la référence"}, {"app.Export map samples", "Exporter les valeurs des cartes"},
        {"app.Configuring analysis", "Configuration de l’analyse"},
        {"app.Settings saved. Run a new analysis to use them.", "Réglages enregistrés. Relancez l’analyse pour les appliquer à l’image."},
        {"app.Downloading and verifying model files", "Téléchargement et vérification des fichiers du modèle"},
        {"app.Overview", "Synthèse et rapport"}, {"app.File", "Fichier"},
        {"app.File structure", "Structure du fichier"}, {"app.Open file", "Ouvrir une image"},
        {"app.Add reference", "Ajouter une référence"},
        {"app.Running tool", "Exécution de l’outil"}, {"app.Export block", "Exporter le bloc sélectionné"},
        {"app.Block exported", "Bloc exporté"}, {"app.Exporting block", "Export du bloc"}
    });
}

std::string tr(const char* text) { return cyui::tr((std::string("app.") + text).c_str(), text); }
std::string label(const char* text) { return cyui::trLabel((std::string("app.") + text).c_str(), text); }
std::wstring wide(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())).wstring(); }

template<std::size_t Size>
void set_input(std::array<char, Size>& destination, std::string_view text) {
    if (text.size() >= Size) throw std::runtime_error("A configured vision field is too long.");
    destination.fill(0);
    std::ranges::copy(text, destination.begin());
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

    [[nodiscard]] ui::ImageView view() const {
        ui::ImageView result;
        if (!file) return result;
        result.name = file->name();
        result.pixels = pixels.get();
        if (pixels && texture) {
            result.texture = {static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(texture.Get())),
                              static_cast<int>(pixels->width), static_cast<int>(pixels->height)};
        }
        result.revision = revision;
        return result;
    }
};

struct Loaded { Decoded image; std::optional<Decoded> reference; std::size_t frame; };
struct ReferenceLoaded { Decoded image; };
struct Exported {};
struct Reconfigured { AppConfig config; WorkspaceEngine runtime; };
struct ManualResult { Report report; Tool tool; };
using Completion = std::variant<Loaded, ReferenceLoaded, Report, AnalysisResult, Exported, Reconfigured, ManualResult>;
enum class Job { none, open, reference, analyze, vision, save, save_bytes, configure, manual };
enum class Page { overview, structure, manual };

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
    bool export_map_samples = false;

    Impl(HWND handle, ID3D11Device* renderer, const AppConfig& config)
        : window(handle), device(renderer), configuration(config), runtime(config) {
        register_translations();
        register_settings_translations();
        register_toolbox_translations();
        register_structure_translations();
        workspace.tasks = {true, true, true, false, true, false, true, true, true, true};
        try { providers = vision_providers(); }
        catch (const std::exception& failure) { vision_error = failure.what(); }
        const auto ai = config.data.value("ai", Json::object());
        const auto locale = config.data.value("language", std::string("en"));
        (void)cyui::setLocale(locale.c_str());
        (void)cyui::setTheme(config.data.value("theme", std::string("mid-grey")).c_str());
        if (providers.empty()) return;
        const auto choice = ai.value("provider", std::string("ollama"));
        const auto found = std::ranges::find(providers, choice, &VisionProvider::id);
        if (found != providers.end()) provider = static_cast<std::size_t>(found - providers.begin());
        set_input(model, ai.value("model", std::string()));
        set_input(endpoint, ai.value("endpoint", providers[provider].endpoint));
        set_input(prompt, ai.value("prompt", std::string()));
        set_input(credential_override, ai.value("credential_env", std::string()));
    }

    ~Impl() { cancellation.cancel(); }

    [[nodiscard]] bool busy() const { return pending.valid(); }

    void open_settings() {
        if (!settings) settings.emplace(configuration);
        show_configuration = true;
    }

    void apply_settings(SettingsRequest request) {
        const auto locale = cyui::locale();
        request.config.data["language"] = locale;
        request.config.data["theme"] = cyui::currentThemeKey();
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

    void open(fs::path path) {
        if (busy()) {
            queued_source = std::move(path);
            return;
        }
        start(Job::open, [this, path = std::move(path)] {
            return Loaded{decode(runtime.engine, std::make_shared<Image>(Image::open(path)), 0, true), {}, 0};
        });
    }

    void open_frame(std::size_t number) {
        start(Job::open, [this, image = source.file, ref = reference.file, number] {
            auto decoded = decode(runtime.engine, image, number, true);
            if (!decoded.pixels) throw std::runtime_error(decoded.warning);
            return Loaded{std::move(decoded), ref ? std::optional{decode(runtime.engine, ref, number)} : std::nullopt, number};
        });
    }

    void set_vision(AnalysisResult result) {
        if (!report) report = std::make_shared<Report>(Report{source.file->name(), source.file->digest(),
            source.file->format(), source.file->bytes().size(), {}});
        std::erase_if(report->results, [](const AnalysisResult& item) {
            return item.analyzer == "cymcp-vision" || (item.analyzer == "vision" && item.status == Status::unavailable);
        });
        report->results.push_back(std::move(result));
        workspace.report.previous = report.get();
        workspace.report.revision = ++report_revision;
        workspace.report.result = report->results.size() - 1;
        workspace.report.map = workspace.report.finding = workspace.report.annotation = ui::no_selection;
        workspace.viewer.mode = ui::ViewMode::original;
        workspace.viewer.fit();
    }

    void poll() {
        if (!busy() || pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        try {
            auto completed = pending.get();
            if (job == Job::vision && cancellation.cancelled()) {
                cyui::notify(tr("AI request cancelled").c_str());
            } else if (auto* loaded = std::get_if<Loaded>(&completed)) {
                auto image = received(std::move(loaded->image));
                auto pair = loaded->reference ? received(std::move(*loaded->reference)) : Document{};
                source = std::move(image);
                reference = std::move(pair);
                frame = loaded->frame;
                reset_report();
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
            } else if (auto* vision = std::get_if<AnalysisResult>(&completed)) {
                set_vision(std::move(*vision));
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
                cyui::notify(tr(job == Job::save_bytes ? "Block exported" : "Report exported").c_str(), cyui::Tone::success);
            }
        } catch (const std::exception& failure) {
            if (job == Job::configure) settings_feedback = failure.what();
            else if (job == Job::vision && cancellation.cancelled()) cyui::notify(tr("AI request cancelled").c_str());
            else error = failure.what();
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
        std::error_code error;
        std::wstring url(32768, L'\0');
        auto length = static_cast<DWORD>(url.size());
        if (fs::is_regular_file(manual, error) && SUCCEEDED(UrlCreateFromPathW(manual.c_str(), url.data(), &length, 0))) {
            url.resize(std::char_traits<wchar_t>::length(url.c_str()));
            url += cyui::locale() == "fr" ? L"#/fr/overview" : L"#/en/overview";
            if (reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32)
                return;
        }
        cyui::notify(tr("Could not open the user manual.").c_str());
    }

    void menu() {
        if (!ImGui::BeginMainMenuBar()) return;
        if (job == Job::vision) {
            if (ImGui::MenuItem(label("Cancel AI request").c_str(), nullptr, false, !cancellation.cancelled())) {
                cancellation.cancel();
            }
        } else if (ImGui::MenuItem(label("AI vision").c_str(), nullptr, false, source.pixels && !busy() && !providers.empty())) {
            show_ai = true;
        }
        if (!vision_error.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", vision_error.c_str());
        if (ImGui::BeginMenu(label("View").c_str())) {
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
            if (ImGui::MenuItem(label("Frame").c_str(), nullptr, false, source.file && !busy())) {
                requested_frame = static_cast<int>(frame);
                show_frame = true;
            }
            if (ImGui::MenuItem(label("Remove reference").c_str(), nullptr, false, reference.file && !busy())) {
                remove_reference = true;
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Settings").c_str())) {
            if (ImGui::MenuItem(label("Configuration").c_str())) open_settings();
            ImGui::MenuItem(label("Export map samples").c_str(), nullptr, &export_map_samples);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu(label("Help").c_str())) {
            if (ImGui::MenuItem(label("User manual").c_str(), "F1")) open_manual();
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }

    void status() {
        if (cyui::beginStatusBar("##app-status")) {
            if (busy()) {
                cyui::spinner("##job");
                ImGui::SameLine();
                cyui::statusText(cyui::Tone::accent, "%s", tr(caption(job)).c_str());
            } else if (!source.file) {
                cyui::statusText(cyui::Tone::neutral, "%s", tr("Open or drop an image.").c_str());
            } else if (!source.warning.empty() || !reference.warning.empty()) {
                cyui::statusText(cyui::Tone::warning, "%s", (source.warning.empty() ? reference.warning : source.warning).c_str());
            } else if (source.pixels) {
                cyui::statusText(cyui::Tone::neutral, "%s  |  %s %zu  |  %s", source.pixels->decoder.c_str(), tr("Frame").c_str(),
                    frame, reference.file ? reference.file->name().c_str() : tr("No reference").c_str());
            }
        }
        cyui::endStatusBar();
    }

    void dialogs() {
        if (show_ai && cyui::beginModal(label("AI vision").c_str(), &show_ai, 520)) {
            if (cyui::beginProperties("##vision-options")) {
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
        if (show_configuration && settings) {
            if (auto request = settings->draw(&show_configuration, busy(), settings_feedback, runtime)) {
                apply_settings(std::move(*request));
            }
            if (!show_configuration && job != Job::configure) settings.reset();
        }
    }

    void actions(const ui::WorkspaceActions& selected) {
        if (selected.open_settings) open_settings();
        if (busy()) return;
        if (selected.open_image || selected.open_reference) {
            auto path = pick_file(window, selected.open_image ? "Open an image" : "Choose a reference");
            if (path.empty()) return;
            if (selected.open_image) open(std::move(path));
            else start(Job::reference, [this, path = std::move(path), index = frame] {
                return ReferenceLoaded{decode(runtime.engine, std::make_shared<Image>(Image::open(path)), index)};
            });
        } else if (selected.clear_reference) {
            remove_reference = true;
        } else if (selected.analyze && source.file) {
            start(Job::analyze, [this, image = source.file, ref = reference.file, tasks = *selected.analyze, index = frame] {
                AnalysisOptions options;
                options.decode.frame = index;
                options.tasks = tasks;
                options.reference = ref.get();
                options.models = runtime.model_store ? &*runtime.model_store : nullptr;
                return runtime.engine.analyze(*image, options);
            });
        } else if (selected.export_report && report) export_result(report);
    }

    void export_result(std::shared_ptr<const Report> current) {
        const auto path = pick_file(window, "Export report", FileDialog::json);
        if (!path.empty()) start(Job::save, [path, current = std::move(current), include_maps = export_map_samples] {
            save_report(path, *current, include_maps);
            return Exported{};
        });
    }

    void draw_manual(ui::WorkspaceInput input) {
        const auto shown = report_tool == toolbox.selected() ? tool_report : nullptr;
        const auto commands = toolbox.draw(runtime, static_cast<bool>(source.file), source.pixels.get(),
                                         reference.pixels.get(), static_cast<bool>(shown), busy());
        if (commands.run && source.file) {
            start(Job::manual, [this, request = *commands.run, image = source.file, pixels = source.pixels,
                               ref = reference.file, ref_pixels = reference.pixels] {
                return ManualResult{run_tool(runtime, request, *image, pixels.get(), ref.get(), ref_pixels.get()), request.tool};
            });
        }
        if (commands.export_report && shown) export_result(shown);
        ui::WorkspaceActions file_actions;
        file_actions.open_reference = commands.open_reference;
        actions(file_actions);
        input.report = shown.get();
        input.report_revision = tool_revision;
        input.show_actions = false;
        input.show_origin = shown && std::ranges::any_of(shown->results, [](const auto& result) {
            return result.task == Task::provenance || result.task == Task::synthetic;
        });
        input.show_result_list = false;
        input.running = job == Job::manual;
        input.error = error;
        (void)ui::draw_workspace("##tool-result", workbench, input);
    }

    void draw_structure() {
        const auto selection = structures.draw(source.file.get(), source.inspection ? &*source.inspection : nullptr,
                                               source.structure_warning, source.revision);
        if (!selection || busy()) return;
        const auto path = pick_file(window, "Export block", FileDialog::binary);
        if (!path.empty()) start(Job::save_bytes, [path, image = source.file, range = *selection] {
            save_byte_range(path, *image, range);
            return Exported{};
        });
    }

    void navigation() {
        ui::WorkspaceActions request;
        if (ImGui::BeginChild("##workspace-navigation", {cyui::dp(204), 0}, ImGuiChildFlags_Borders)) {
            cyui::heading("CyImageLab", 2);
            {
                const cyui::ScopedDisabled disabled(busy());
                request.open_image = cyui::button(label("Open file").c_str(), cyui::Variant::secondary, {-1, 0});
                if (source.file) request.open_reference = cyui::ghostButton(label("Add reference").c_str());
            }
            cyui::sidebarGroup(tr("File").c_str());
            if (ImGui::Selectable(label("Overview").c_str(), page == Page::overview, 0, {0, cyui::dp(26)}))
                page = Page::overview;
            if (ImGui::Selectable(label("File structure").c_str(), page == Page::structure, 0, {0, cyui::dp(26)}))
                page = Page::structure;
            if (toolbox.draw_navigation(page == Page::manual)) page = Page::manual;
            cyui::divider(5);
            if (cyui::button(label("Settings").c_str(), cyui::Variant::secondary, {-1, 0})) request.open_settings = true;
        }
        ImGui::EndChild();
        actions(request);
    }

    void draw() {
        poll();
        if (remove_reference && !busy()) {
            clear_reference();
            remove_reference = false;
        }
        menu();
        if (ImGui::IsKeyPressed(ImGuiKey_F1, false)) open_manual();
        status();
        const auto* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        const auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove
                         | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##cyimagelab-desktop", nullptr, flags)) {
            ui::WorkspaceInput input;
            input.viewer.image = source.view();
            input.viewer.reference = reference.view();
            input.report = report.get();
            input.report_revision = report_revision;
            input.can_analyze = static_cast<bool>(source.file);
            input.running = job == Job::analyze || job == Job::vision;
            input.error = error;
            input.actions_enabled = !busy();
            input.show_settings = true;
            input.show_file_actions = false;
            const auto available = task_availability(runtime);
            input.availability = available;
            try {
                navigation();
                ImGui::SameLine();
                if (ImGui::BeginChild("##active-workspace", {0, 0})) {
                    try {
                        if (page == Page::overview) actions(ui::draw_workspace("##analysis-workspace", workspace, input));
                        else if (page == Page::structure) draw_structure();
                        else draw_manual(input);
                    } catch (const std::exception& failure) {
                        error = failure.what();
                    }
                    if (page == Page::structure && !error.empty()) cyui::callout(cyui::Tone::error, error.c_str());
                }
                ImGui::EndChild();
                dialogs();
            } catch (const std::exception& failure) {
                error = failure.what();
            }
        }
        ImGui::End();
    }
};

Desktop::Desktop(HWND window, ID3D11Device* device, const AppConfig& config)
    : impl_(std::make_unique<Impl>(window, device, config)) {}
Desktop::~Desktop() = default;
void Desktop::open(const fs::path& path) { impl_->open(path); }
void Desktop::draw() { impl_->draw(); }

} // namespace cyimagelab::app
