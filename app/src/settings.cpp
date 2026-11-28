#include "settings.hpp"

#include <cyui/Core.h>

#include "platform.hpp"

#include <algorithm>
#include <cstdio>

namespace cyimagelab::app {
namespace {

std::string tr(const char* english) { return cyui::tr((std::string("settings.") + english).c_str(), english); }
std::string label(const char* english) { return cyui::trLabel((std::string("settings.") + english).c_str(), english); }

struct CapabilityEntry { Task task; const char* name; const char* missing; };
constexpr std::array capabilities{
    CapabilityEntry{Task::metadata, "File and metadata", ""},
    CapabilityEntry{Task::provenance, "C2PA provenance", "Set the path to c2patool in Local tools."},
    CapabilityEntry{Task::manipulation, "Pixel analysis", ""},
    CapabilityEntry{Task::camera, "Camera matching", "Camera matching needs a reference fingerprint and a plugin."},
    CapabilityEntry{Task::synthetic, "AI generation detection", "Enable a local DDA or UnivFD detector in Models."},
    CapabilityEntry{Task::hidden_data, "Hidden data", ""},
    CapabilityEntry{Task::barcode, "Barcodes", "This build needs ZXing-C++ for barcode decoding."},
    CapabilityEntry{Task::ocr, "OCR", "Set the path to Tesseract in Local tools."},
    CapabilityEntry{Task::vision, "Description and annotations", "Enable Florence-2 or Qwen in Models, or use the AI vision menu."},
    CapabilityEntry{Task::forensic, "Forensic signals", ""}
};

const char* model_purpose(LocalModelBackend backend) {
    switch (backend) {
    case LocalModelBackend::florence2:
    case LocalModelBackend::qwen25vl: return "Description and annotations";
    case LocalModelBackend::dda:
    case LocalModelBackend::univfd: return "AI generation detection";
    case LocalModelBackend::catnet2: return "JPEG manipulation";
    case LocalModelBackend::wam: return "Watermark Anything detection";
    case LocalModelBackend::safire: return "Source regions";
    case LocalModelBackend::sam2: return "Optional segmentation refinement";
    }
    return "";
}

// Returns false when the value does not fit; the field then stays empty and the stored value is kept.
bool copy_field(std::span<char> buffer, std::string_view value) {
    if (value.size() >= buffer.size()) return false;
    std::ranges::copy(value, buffer.begin());
    return true;
}

// Tolerant readers: a hand-edited configuration with an unexpected type must not close the application.
std::string text_value(const Json& data, const char* key, std::string fallback = {}) {
    const auto found = data.find(key);
    return found != data.end() && found->is_string() ? found->get<std::string>() : fallback;
}

std::vector<std::string> list_value(const Json& data, const char* key) {
    std::vector<std::string> result;
    const auto found = data.find(key);
    if (found == data.end() || !found->is_array()) return result;
    for (const auto& item : *found) if (item.is_string()) result.push_back(item.get<std::string>());
    return result;
}
} // namespace

void register_settings_translations() {
    cyui::registerTranslations("fr", {
        {"settings.Analysis settings", "Réglages de l’analyse"},
        {"settings.Availability", "Disponibilité"}, {"settings.Models", "Modèles"}, {"settings.Local tools", "Outils locaux"},
        {"settings.Ready", "Prêt"}, {"settings.Setup needed", "À configurer"},
        {"settings.File and metadata", "Fichier et métadonnées"}, {"settings.C2PA provenance", "Provenance C2PA"},
        {"settings.Set the path to c2patool in Local tools.", "Indiquez le chemin de c2patool dans Outils locaux."},
        {"settings.Pixel analysis", "Analyse des pixels"}, {"settings.Camera matching", "Comparaison d’appareil photo"},
        {"settings.Camera matching needs a reference fingerprint and a plugin.", "La comparaison d’appareil photo nécessite une empreinte de référence et un plugin."},
        {"settings.AI generation detection", "Détection de génération IA"},
        {"settings.Enable a local DDA or UnivFD detector in Models.", "Activez le détecteur local DDA ou UnivFD dans Modèles."},
        {"settings.Hidden data", "Données cachées"}, {"settings.Barcodes", "Codes-barres"},
        {"settings.This build needs ZXing-C++ for barcode decoding.", "Cette version doit être compilée avec ZXing-C++ pour lire les codes-barres."},
        {"settings.Set the path to Tesseract in Local tools.", "Indiquez le chemin de Tesseract dans Outils locaux."},
        {"settings.Description and annotations", "Description et annotations"},
        {"settings.Enable Florence-2 or Qwen in Models, or use the AI vision menu.", "Activez Florence-2 ou Qwen dans Modèles, ou utilisez le menu Vision IA."},
        {"settings.Forensic signals", "Signaux forensiques"}, {"settings.JPEG manipulation", "Retouches JPEG"},
        {"settings.Watermark Anything detection", "Détection Watermark Anything"}, {"settings.Source regions", "Zones de sources"},
        {"settings.Optional segmentation refinement", "Affinage facultatif des masques"},
        {"settings.Model cache", "Ancien cache local"}, {"settings.Device", "Périphérique"}, {"settings.SAM 2 refiner", "Affinage SAM 2"},
        {"settings.CyModelHub service", "Exécutable du service CyModelHub"},
        {"settings.Refresh CyModelHub catalogue", "Actualiser le catalogue CyModelHub"},
        {"settings.Reading CyModelHub catalogue", "Lecture du catalogue CyModelHub"},
        {"settings.CyModelHub catalogue", "Catalogue CyModelHub"},
        {"settings.Download CyModelHub", "Télécharger CyModelHub"},
        {"settings.CyModelHub is unavailable.", "Le service CyModelHub est indisponible."},
        {"settings.Shared files ready", "Fichiers partagés prêts"},
        {"settings.Model installation in progress", "Installation en cours"},
        {"settings.Model needs verification", "Vérification requise"},
        {"settings.Incompatible or ambiguous model", "Modèle incompatible ou ambigu"},
        {"settings.Python", "Interpréteur Python"}, {"settings.OCR languages", "Langues OCR"},
        {"settings.Shader language", "Langage des shaders"},
        {"settings.Save settings", "Enregistrer les réglages"}, {"settings.Close", "Fermer"},
        {"settings.Secondary components may need to be installed first.", "Les outils doivent être installés sur cet ordinateur. Collez le chemin de l’exécutable."},
        {"settings.Files present", "Fichiers présents"}, {"settings.Files missing", "Fichiers à télécharger"},
        {"settings.Download and enable", "Télécharger et activer"}, {"settings.Download", "Télécharger"},
        {"settings.Python dependencies are required for local models.", "Les modèles locaux nécessitent Python et les dépendances d’inférence du modèle."}
    });
}

std::vector<ui::TaskAvailability> task_availability(const WorkspaceEngine& runtime) {
    std::vector<ui::TaskAvailability> result;
    result.reserve(capabilities.size());
    for (const auto& capability : capabilities) {
        result.push_back({capability.task, runtime.engine.has_analyzer(capability.task), tr(capability.missing)});
    }
    return result;
}

void draw_model_hub_status(const ModelHubCatalog& hub) {
    if (hub.total) cyui::textDim("CyModelHub · %zu", *hub.total);
    if (!hub.error.empty()) {
        if (!hub.total) cyui::callout(cyui::Tone::warning, tr("CyModelHub is unavailable.").c_str());
        ImGui::TextWrapped("%s", hub.error.c_str());
        if (cyui::linkText(tr("Download CyModelHub").c_str()))
            (void)open_external(std::string_view(model_hub_setup_url));
    }
}

Settings::Settings(const AppConfig& config, const ModelHubCatalog& hub) : original_(config),
    paths_{PathEntry{"python", "Python"}, PathEntry{"model_cache", "Model cache"},
           PathEntry{"c2patool", "c2patool"}, PathEntry{"tesseract", "Tesseract"},
           PathEntry{"exiftool", "ExifTool"}, PathEntry{"imagemagick", "ImageMagick"},
           PathEntry{"ocr_languages", "OCR languages"}, PathEntry{"glslang", "glslang (GPU)"},
           PathEntry{"shader_language", "Shader language"}, PathEntry{"cymodelhub_service", "CyModelHub service"}} {
    for (auto& entry : paths_) entry.overflow = !copy_field(entry.value, text_value(config.data, entry.key));
    const auto discover = [&](std::size_t index, const char* executable) {
        try { paths_[index].discovered = path_utf8(tool_path(config, paths_[index].key, executable)); }
        catch (const std::exception&) {}
    };
    discover(0, "python");
    discover(2, "c2patool");
    discover(3, "tesseract");
    discover(4, "exiftool");
    discover(5, "magick");
    paths_[1].discovered = path_utf8(cache_directory(config));
    paths_[6].discovered = "eng";
    paths_[8].discovered = "glsl";
    paths_[9].discovered = "CYMODELHUB_SERVICE";
    device_overflow_ = !copy_field(device_, text_value(config.data, "device", "cpu"));
    const auto selected = list_value(config.data, "model_profiles");
    try {
        for (auto profile : model_profiles(config)) {
            const auto present = model_files_present(config, profile);
            const bool active = profile.backend == LocalModelBackend::sam2
                ? text_value(config.data, "sam_refiner") == profile.id
                : config.data.contains("model_profiles")
                ? std::ranges::find(selected, profile.id) != selected.end()
                : (hub.ready(profile.id) || present) && (profile.backend == LocalModelBackend::dda || profile.backend == LocalModelBackend::univfd
                              || profile.backend == LocalModelBackend::florence2);
            profiles_.push_back({std::move(profile), active, present});
        }
    } catch (const std::exception& error) { catalog_issue_ = error.what(); }
}

AppConfig Settings::edited_config() const {
    auto result = original_;
    for (const auto& entry : paths_) {
        if (entry.value.front()) result.data[entry.key] = std::string(entry.value.data());
        else if (!entry.overflow) result.data.erase(entry.key);
    }
    if (device_.front()) result.data["device"] = std::string(device_.data());
    else if (!device_overflow_) result.data["device"] = "cpu";
    if (!profiles_.empty()) {
        std::vector<std::string> enabled;
        for (const auto& profile : profiles_) {
            if (profile.active && profile.model.backend != LocalModelBackend::sam2) enabled.push_back(profile.model.id);
        }
        result.data["model_profiles"] = std::move(enabled);
        for (const auto& profile : profiles_) {
            if (profile.model.backend != LocalModelBackend::sam2) continue;
            if (profile.active) result.data["sam_refiner"] = profile.model.id;
            else if (text_value(original_.data, "sam_refiner") == profile.model.id) result.data.erase("sam_refiner");
        }
    }
    return result;
}

std::optional<SettingsRequest> Settings::draw(bool* open, bool busy, std::string_view feedback,
                                                const WorkspaceEngine& runtime, bool refreshing_models) {
    const auto width = std::min(635.0f, ImGui::GetMainViewport()->WorkSize.x / cyui::dp(1.0f) - 20.0f);
    if (!cyui::beginModal(label("Analysis settings").c_str(), open, width)) return {};
    if (!original_.data.contains("model_profiles")) {
        for (auto& profile : profiles_) {
            if (profile.edited || profile.model.backend == LocalModelBackend::sam2) continue;
            const auto backend = profile.model.backend;
            const bool automatic = backend == LocalModelBackend::dda || backend == LocalModelBackend::univfd ||
                                   backend == LocalModelBackend::florence2;
            profile.active = automatic && (profile.present || runtime.model_hub.ready(profile.model.id));
        }
    }
    std::optional<SettingsRequest> request;
    if (!feedback.empty()) cyui::callout(cyui::Tone::info, std::string(feedback).c_str());
    const auto path = [](PathEntry& entry) {
        cyui::property(tr(entry.name).c_str());
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint((std::string("##") + entry.key).c_str(), entry.discovered.c_str(),
                                 entry.value.data(), entry.value.size());
    };
    if (ImGui::BeginTabBar("##analysis-settings")) {
        if (ImGui::BeginTabItem(label("Availability").c_str())) {
            if (ImGui::BeginChild("##available", {0, cyui::dp(390)})) {
                for (const auto& capability : capabilities) {
                    const auto ready = runtime.engine.has_analyzer(capability.task);
                    const auto name = tr(capability.name);
                    cyui::badge(tr(ready ? "Ready" : "Setup needed").c_str(), ready ? cyui::Tone::success : cyui::Tone::warning);
                    ImGui::SameLine();
                    ImGui::TextUnformatted(name.c_str());
                    if (!ready) ImGui::TextWrapped("%s", tr(capability.missing).c_str());
                }
                for (const auto& diagnostic : runtime.diagnostics)
                    cyui::callout(cyui::Tone::warning, diagnostic.c_str());
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(label("Models").c_str())) {
            if (ImGui::BeginChild("##model-controls", {0, cyui::dp(390)})) {
                const cyui::ScopedDisabled disabled(busy);
                if (cyui::beginProperties("##runtime")) {
                    path(paths_[0]);
                    path(paths_[1]);
                    path(paths_[9]);
                    cyui::property(tr("Device").c_str());
                    ImGui::SetNextItemWidth(-1);
                    ImGui::InputTextWithHint("##device", "cpu, cuda, cuda:0", device_.data(), device_.size());
                    cyui::endProperties();
                }
                ImGui::TextWrapped("%s", tr("Python dependencies are required for local models.").c_str());
                draw_model_hub_status(runtime.model_hub);
                if (refreshing_models) {
                    cyui::textDim("%s", tr("Reading CyModelHub catalogue").c_str());
                } else if (cyui::button(label("Refresh CyModelHub catalogue").c_str())) {
                    request = SettingsRequest{original_, {}, true};
                }
                if (!runtime.model_hub.names.empty() && ImGui::CollapsingHeader(label("CyModelHub catalogue").c_str())) {
                    for (const auto& name : runtime.model_hub.names) ImGui::BulletText("%s", name.c_str());
                }
                if (!catalog_issue_.empty()) cyui::callout(cyui::Tone::error, catalog_issue_.c_str());
                for (auto& profile : profiles_) {
                    const cyui::ScopedID scope(profile.model.id.c_str());
                    if (ImGui::Checkbox(profile.model.id.c_str(), &profile.active)) profile.edited = true;
                    ImGui::SameLine();
                    cyui::textDim("%s", tr(model_purpose(profile.model.backend)).c_str());
                    std::uint64_t bytes = 0;
                    for (const auto& artifact : profile.model.artifacts) bytes += artifact.size;
                    const bool shared = runtime.model_hub.ready(profile.model.id);
                    const auto found = runtime.model_hub.profiles.find(profile.model.id);
                    const auto status = found == runtime.model_hub.profiles.end() ? "" : found->second.status;
                    const auto info = shared ? "Shared files ready" : profile.present ? "Files present"
                        : status == "installing" ? "Model installation in progress"
                        : status == "unverified" ? "Model needs verification"
                        : status == "incompatible" || status == "ambiguous" ? "Incompatible or ambiguous model" : "Files missing";
                    cyui::textDim("%s · %.0f MiB", tr(info).c_str(), static_cast<double>(bytes) / (1024 * 1024));
                    if (shared && ImGui::IsItemHovered())
                        cyui::tooltip(path_utf8(found->second.files.front().parent_path()).c_str());
                    if (!profile.present && !shared) {
                        ImGui::SameLine();
                        if (cyui::button(label("Download and enable").c_str())) {
                            profile.active = true;
                            request = SettingsRequest{edited_config(), profile.model.id};
                        }
                    }
                    cyui::divider(3);
                }
            }
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(label("Local tools").c_str())) {
            const cyui::ScopedDisabled disabled(busy);
            ImGui::TextWrapped("%s", tr("Secondary components may need to be installed first.").c_str());
            if (cyui::beginProperties("##tools")) {
                for (std::size_t i = 2; i < 9; ++i) path(paths_[i]);
                cyui::endProperties();
            }
            cyui::textDim("%s", path_utf8(original_.config_file).c_str());
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    {
        const cyui::ScopedDisabled disabled(busy);
        if (cyui::primaryButton(label("Save settings").c_str())) request = SettingsRequest{edited_config(), {}};
    }
    ImGui::SameLine();
    if (cyui::button(label("Close").c_str()) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        ImGui::CloseCurrentPopup();
        *open = false;
    }
    cyui::endModal();
    return request;
}

} // namespace cyimagelab::app
