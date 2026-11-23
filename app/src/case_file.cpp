#include "case_file.hpp"

#include <cyimagelab/ui/workspace.hpp>
#include <cyui/Core.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>

namespace cyimagelab::app {
namespace {
namespace fs = std::filesystem;

std::string tr(const char* value) { return cyui::tr((std::string("case.") + value).c_str(), value); }
std::string label(const char* value) { return cyui::trLabel((std::string("case.") + value).c_str(), value); }

constexpr std::size_t max_case_bytes = 16 * 1024 * 1024;
constexpr std::size_t max_note_bytes = 64 * 1024;

std::string string_of(const Json& object, const char* key) {
    const auto found = object.find(key);
    return found != object.end() && found->is_string() ? found->get<std::string>() : std::string{};
}

int text_callback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* text = static_cast<std::string*>(data->UserData);
        text->resize(static_cast<std::size_t>(data->BufTextLen));
        data->Buf = text->data();
    }
    return 0;
}

// Edits a std::string in place. Returns true when the edit is finished (focus left after a change).
bool edit_text(const char* id, std::string& value, const char* hint, ImVec2 size = {}, bool multiline = false) {
    if (value.size() > max_note_bytes) value.resize(max_note_bytes);
    const auto flags = ImGuiInputTextFlags_CallbackResize;
    if (multiline) {
        ImGui::InputTextMultiline(id, value.data(), value.capacity() + 1, size, flags, text_callback, &value);
        if (value.empty() && !ImGui::IsItemActive()) {
            const auto min = ImGui::GetItemRectMin();
            ImGui::GetWindowDrawList()->AddText({min.x + ImGui::GetStyle().FramePadding.x, min.y + ImGui::GetStyle().FramePadding.y},
                                                cyui::palette().textFaint, hint);
        }
    } else {
        ImGui::InputTextWithHint(id, hint, value.data(), value.capacity() + 1, flags, text_callback, &value);
    }
    return ImGui::IsItemDeactivatedAfterEdit();
}

std::string short_hash(std::string_view hash) { return std::string(hash.substr(0, 12)) + (hash.size() > 12 ? "…" : ""); }

} // namespace

void register_case_translations() {
    cyui::registerTranslations("fr", {
        {"case.Investigation file", "Dossier d’enquête"}, {"case.Untitled investigation", "Enquête sans titre"},
        {"case.Title", "Titre"}, {"case.Examiner", "Examinateur"}, {"case.Created", "Créé le"}, {"case.File", "Fichier"},
        {"case.Not saved yet. Save the file to keep its journal.", "Pas encore enregistré. Enregistrez le dossier pour conserver son journal."},
        {"case.Saved automatically after each change.", "Enregistré automatiquement à chaque modification."},
        {"case.New", "Nouveau"}, {"case.Open...", "Ouvrir…"}, {"case.Save", "Enregistrer"}, {"case.Save as...", "Enregistrer sous…"},
        {"case.Evidence", "Pièces"}, {"case.No evidence yet. Every image you open is added here with its SHA-256.",
         "Aucune pièce pour l’instant. Chaque image ouverte est ajoutée ici avec son SHA-256."},
        {"case.Open this piece", "Ouvrir cette pièce"}, {"case.Shown", "Affichée"}, {"case.Added", "Ajoutée le"},
        {"case.Notes on this piece", "Notes sur cette pièce"}, {"case.Observations, context, source of the file...",
         "Observations, contexte, provenance du fichier…"},
        {"case.Investigation notes", "Notes de l’enquête"}, {"case.Hypotheses, conclusions, next steps...",
         "Hypothèses, conclusions, prochaines étapes…"},
        {"case.Journal", "Journal"}, {"case.Filter the journal", "Filtrer le journal"}, {"case.Time", "Heure"},
        {"case.Action", "Action"}, {"case.Detail", "Détail"},
        {"case.Every opening, analysis, tool and export is recorded with its time and the SHA-256 of the piece.",
         "Chaque ouverture, analyse, outil et export est consigné avec son heure et le SHA-256 de la pièce."},
        {"case.Investigation started", "Enquête ouverte"}, {"case.Image opened", "Image ouverte"},
        {"case.Bytes differ from the recorded piece", "Octets différents de la pièce enregistrée"},
        {"case.Notes updated", "Notes modifiées"}, {"case.Piece", "Pièce"}, {"case.Copy SHA-256", "Copier le SHA-256"},
        {"case.Could not save the investigation file", "Impossible d’enregistrer le dossier d’enquête"}
    });
}

std::string local_time_text() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm parts{};
#ifdef _WIN32
    localtime_s(&parts, &now);
#else
    localtime_r(&now, &parts);
#endif
    char buffer[32]{};
    std::strftime(buffer, sizeof buffer, "%Y-%m-%d %H:%M:%S", &parts);
    return buffer;
}

CaseFile::CaseFile() : created(local_time_text()) {}

void CaseFile::start() {
    log(tr("Investigation started"), {});
    unsaved = false;
}

std::size_t CaseFile::find(std::string_view sha256) const {
    const auto found = std::ranges::find(items, sha256, &CaseItem::sha256);
    return found == items.end() ? no_piece : static_cast<std::size_t>(found - items.begin());
}

std::size_t CaseFile::add_item(const Image& image, const fs::path& path, bool* mismatch) {
    if (mismatch) *mismatch = false;
    const auto text = path_utf8(path);
    if (const auto known = std::ranges::find(items, text, &CaseItem::path);
        known != items.end() && known->sha256 != image.digest()) {
        if (mismatch) *mismatch = true;
        log(tr("Bytes differ from the recorded piece"), image.name() + " · " + known->sha256 + " → " + image.digest(),
            image.digest());
        return no_piece;
    }
    auto index = find(image.digest());
    if (index == no_piece) {
        items.push_back({text, image.name(), image.digest(), std::string(format_name(image.format())),
                         image.bytes().size(), local_time_text(), {}});
        index = items.size() - 1;
    }
    log(tr("Image opened"), image.name() + " · " + ui::format_bytes(image.bytes().size()), image.digest());
    return index;
}

void CaseFile::log(std::string action, std::string detail, std::string sha256) {
    journal.push_back({local_time_text(), std::move(action), std::move(detail), std::move(sha256)});
    changed();
}

void CaseFile::changed() {
    unsaved = true;
    if (file.empty()) return;
    try {
        save_case(*this, file);
        save_error.clear();
    } catch (const std::exception& failure) {
        save_error = failure.what();
    }
}

Json CaseFile::to_json() const {
    Json result{{"format", "cyimagelab-case"}, {"version", 1}, {"title", title}, {"examiner", examiner},
                {"notes", notes}, {"created", created}, {"items", Json::array()}, {"journal", Json::array()}};
    for (const auto& item : items) {
        result["items"].push_back({{"path", item.path}, {"name", item.name}, {"sha256", item.sha256},
                                   {"format", item.format}, {"bytes", item.bytes}, {"added", item.added},
                                   {"notes", item.notes}});
    }
    for (const auto& event : journal) {
        result["journal"].push_back({{"time", event.time}, {"action", event.action}, {"detail", event.detail},
                                     {"sha256", event.sha256}});
    }
    return result;
}

CaseFile CaseFile::from_json(const Json& data) {
    if (!data.is_object() || string_of(data, "format") != "cyimagelab-case")
        throw std::runtime_error("This file is not a CyImageLab investigation file.");
    CaseFile result;
    result.journal.clear();
    result.title = string_of(data, "title");
    result.examiner = string_of(data, "examiner");
    result.notes = string_of(data, "notes");
    result.created = string_of(data, "created");
    if (const auto items = data.find("items"); items != data.end() && items->is_array()) {
        for (const auto& item : *items) {
            if (!item.is_object()) continue;
            CaseItem entry{string_of(item, "path"), string_of(item, "name"), string_of(item, "sha256"),
                           string_of(item, "format"), 0, string_of(item, "added"), string_of(item, "notes")};
            if (const auto bytes = item.find("bytes"); bytes != item.end() && bytes->is_number_unsigned())
                entry.bytes = bytes->get<std::uint64_t>();
            if (!entry.sha256.empty()) result.items.push_back(std::move(entry));
        }
    }
    if (const auto journal = data.find("journal"); journal != data.end() && journal->is_array()) {
        for (const auto& event : *journal) {
            if (event.is_object())
                result.journal.push_back({string_of(event, "time"), string_of(event, "action"),
                                          string_of(event, "detail"), string_of(event, "sha256")});
        }
    }
    result.unsaved = false;
    return result;
}

void save_case(CaseFile& file, const fs::path& path) {
    const auto text = file.to_json().dump(2) + "\n";
    const auto temporary = fs::path(path).concat(L".tmp");
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        if (!stream) throw std::runtime_error("Could not write " + path_utf8(path));
        stream.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!stream) throw std::runtime_error("Could not write " + path_utf8(path));
    }
    std::error_code error;
    fs::rename(temporary, path, error);
    if (error) {
        fs::remove(temporary, error);
        throw std::runtime_error("Could not replace " + path_utf8(path));
    }
    file.file = path;
    file.unsaved = false;
}

CaseFile load_case(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Could not open " + path_utf8(path));
    std::string bytes(max_case_bytes + 1, '\0');
    stream.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    bytes.resize(static_cast<std::size_t>(stream.gcount()));
    if (bytes.size() > max_case_bytes) throw std::runtime_error("The investigation file exceeds 16 MiB.");
    auto result = CaseFile::from_json(Json::parse(bytes, nullptr, false));
    result.file = path;
    return result;
}

CaseActions CaseView::draw(CaseFile& file, std::string_view current_sha256, bool busy) {
    CaseActions actions;
    if (!file.save_error.empty()) cyui::callout(cyui::Tone::error, (tr("Could not save the investigation file") + ": " + file.save_error).c_str());

    // Header: identity of the investigation and its file.
    if (cyui::beginCard("##case-header", nullptr)) {
        if (cyui::iconTextButton(cyui::icon::add, label("New").c_str())) actions.new_case = true;
        ImGui::SameLine();
        if (cyui::iconTextButton(cyui::icon::openFile, label("Open...").c_str())) actions.open_case = true;
        ImGui::SameLine();
        if (cyui::iconTextButton(cyui::icon::save, (label("Save") + "  (Ctrl+S)").c_str(),
                                 file.file.empty() || file.unsaved ? cyui::Variant::primary : cyui::Variant::secondary))
            actions.save = true;
        ImGui::SameLine();
        if (cyui::ghostButton(label("Save as...").c_str())) actions.save_as = true;
        if (cyui::beginProperties("##case-properties", 110)) {
            cyui::property(tr("Title").c_str());
            ImGui::SetNextItemWidth(-1);
            if (edit_text("##title", file.title, tr("Untitled investigation").c_str())) file.changed();
            cyui::property(tr("Examiner").c_str());
            ImGui::SetNextItemWidth(-1);
            if (edit_text("##examiner", file.examiner, "")) file.changed();
            cyui::property(tr("Created").c_str());
            ImGui::TextUnformatted(file.created.c_str());
            cyui::property(tr("File").c_str());
            if (file.file.empty()) cyui::textColoured(cyui::palette().warning, "%s", tr("Not saved yet. Save the file to keep its journal.").c_str());
            else {
                ImGui::TextWrapped("%s", path_utf8(file.file).c_str());
                cyui::textFaint("%s", tr("Saved automatically after each change.").c_str());
            }
            cyui::endProperties();
        }
    }
    cyui::endCard();

    const auto room = ImGui::GetContentRegionAvail();
    const bool columns = room.x >= cyui::dp(820);
    const auto left_width = columns ? std::clamp(room.x * 0.42f, cyui::dp(320), cyui::dp(560)) : room.x;

    // Evidence and its notes.
    if (ImGui::BeginChild("##case-evidence", {left_width, columns ? 0.0f : cyui::dp(360)}, ImGuiChildFlags_Borders)) {
        cyui::sectionTitle((tr("Evidence") + " (" + std::to_string(file.items.size()) + ")").c_str());
        if (file.items.empty()) {
            const cyui::ScopedColor dim(ImGuiCol_Text, cyui::palette().textDim);
            ImGui::TextWrapped("%s", tr("No evidence yet. Every image you open is added here with its SHA-256.").c_str());
        }
        if (selected_ >= file.items.size()) selected_ = file.items.empty() ? 0 : file.items.size() - 1;
        for (std::size_t i = 0; i < file.items.size(); ++i) {
            const auto& item = file.items[i];
            const cyui::ScopedID scope(static_cast<int>(i));
            const auto start = ImGui::GetCursorScreenPos();
            const auto line = ImGui::GetTextLineHeight();
            if (ImGui::Selectable("##piece", selected_ == i, ImGuiSelectableFlags_AllowDoubleClick, {0, line * 2 + cyui::dp(6)})) {
                selected_ = i;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !busy) actions.open_item = item.path;
            }
            if (ImGui::BeginPopupContextItem("##piece-menu")) {
                if (ImGui::MenuItem(label("Open this piece").c_str(), nullptr, false, !busy)) actions.open_item = item.path;
                if (ImGui::MenuItem(label("Copy SHA-256").c_str())) ImGui::SetClipboardText(item.sha256.c_str());
                ImGui::EndPopup();
            }
            if (ImGui::IsItemHovered()) cyui::tooltip((item.path + "\nSHA-256 " + item.sha256).c_str());
            auto* draw = ImGui::GetWindowDrawList();
            const auto& p = cyui::palette();
            const auto width = ImGui::GetItemRectSize().x;
            const bool shown = item.sha256 == current_sha256;
            const auto tag = shown ? tr("Shown") : std::string{};
            const auto tag_width = tag.empty() ? 0.0f : ImGui::CalcTextSize(tag.c_str()).x + cyui::dp(10);
            cyui::clippedText(draw, {start.x + cyui::dp(6), start.y + cyui::dp(3)}, width - tag_width - cyui::dp(10), p.text, item.name.c_str());
            if (shown) draw->AddText({start.x + width - tag_width, start.y + cyui::dp(3)}, p.accent, tag.c_str());
            const auto details = item.format + " · " + ui::format_bytes(item.bytes) + " · " + short_hash(item.sha256) + " · " + item.added;
            cyui::clippedText(draw, {start.x + cyui::dp(6), start.y + cyui::dp(3) + line}, width - cyui::dp(10), p.textDim, details.c_str());
        }
        if (selected_ < file.items.size()) {
            auto& item = file.items[selected_];
            cyui::space(6);
            cyui::sectionTitle((tr("Notes on this piece") + " · " + item.name).c_str());
            {
                const cyui::ScopedDisabled disabled(busy);
                if (cyui::button(label("Open this piece").c_str())) actions.open_item = item.path;
            }
            if (edit_text("##piece-notes", item.notes, tr("Observations, context, source of the file...").c_str(),
                          {-1, std::max(cyui::dp(90), ImGui::GetContentRegionAvail().y)}, true)) {
                file.log(tr("Notes updated"), tr("Piece") + " " + item.name, item.sha256);
            }
        }
    }
    ImGui::EndChild();
    if (columns) ImGui::SameLine();

    // Investigation notes and journal.
    if (ImGui::BeginChild("##case-journal", {0, 0}, ImGuiChildFlags_Borders)) {
        cyui::sectionTitle(tr("Investigation notes").c_str());
        if (edit_text("##case-notes", file.notes, tr("Hypotheses, conclusions, next steps...").c_str(), {-1, cyui::dp(110)}, true))
            file.log(tr("Notes updated"), tr("Investigation notes"));
        cyui::space(6);
        cyui::sectionTitle((tr("Journal") + " (" + std::to_string(file.journal.size()) + ")").c_str());
        cyui::textFaint("%s", tr("Every opening, analysis, tool and export is recorded with its time and the SHA-256 of the piece.").c_str());
        const auto hint = tr("Filter the journal");
        cyui::filterBox("##journal-filter", filter_, {.hint = hint.c_str(), .shortcut = false});
        constexpr auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH |
                               ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp;
        if (ImGui::BeginTable("##journal", 3, flags)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn(tr("Time").c_str(), ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("0000-00-00 00:00:00").x);
            ImGui::TableSetupColumn(tr("Action").c_str(), ImGuiTableColumnFlags_WidthStretch, 0.6f);
            ImGui::TableSetupColumn(tr("Detail").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableHeadersRow();
            for (auto it = file.journal.rbegin(); it != file.journal.rend(); ++it) {
                if (!filter_.matches(it->action, it->detail + " " + it->time + " " + it->sha256)) continue;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                cyui::textMono("%s", it->time.c_str());
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", it->action.c_str());
                ImGui::TableNextColumn();
                ImGui::TextWrapped("%s", it->detail.c_str());
                if (!it->sha256.empty() && ImGui::IsItemHovered()) cyui::tooltip(("SHA-256 " + it->sha256).c_str());
            }
            ImGui::EndTable();
        }
    }
    ImGui::EndChild();
    return actions;
}

} // namespace cyimagelab::app
