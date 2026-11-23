#pragma once

#include "services.hpp"

#include <cyui/Filter.h>

namespace cyimagelab::app {

void register_case_translations();

inline constexpr std::size_t no_piece = static_cast<std::size_t>(-1);

// Local date and time, "2026-11-23 14:05:12".
[[nodiscard]] std::string local_time_text();

struct CaseEvent {
    std::string time, action, detail, sha256;
};

// One piece of evidence: an image file identified by its path and the SHA-256 of its bytes.
struct CaseItem {
    std::string path, name, sha256, format;
    std::uint64_t bytes = 0;
    std::string added, notes;
};

// An investigation file: its pieces, the examiner's notes and a timestamped journal of every action.
// Once saved to a file, each change is written back immediately so the journal cannot be lost.
struct CaseFile {
    std::string title, examiner, notes, created;
    std::vector<CaseItem> items;
    std::vector<CaseEvent> journal;
    std::filesystem::path file;
    bool unsaved = false;
    std::string save_error;

    CaseFile();
    void start(); // Opens the journal of a new investigation.
    // Records an opened image. Returns the index of its piece, or no piece when the path is known
    // with different bytes (the mismatch is journaled and `mismatch` is set).
    std::size_t add_item(const Image&, const std::filesystem::path& path, bool* mismatch = nullptr);
    [[nodiscard]] std::size_t find(std::string_view sha256) const;
    void log(std::string action, std::string detail, std::string sha256 = {});
    void changed();
    [[nodiscard]] Json to_json() const;
    [[nodiscard]] static CaseFile from_json(const Json&);
};

void save_case(CaseFile&, const std::filesystem::path&);
[[nodiscard]] CaseFile load_case(const std::filesystem::path&);

struct CaseActions {
    bool new_case = false, open_case = false, save = false, save_as = false;
    std::optional<std::string> open_item; // Path of a piece to open.
};

class CaseView {
public:
    [[nodiscard]] CaseActions draw(CaseFile&, std::string_view current_sha256, bool busy);

private:
    std::size_t selected_ = 0;
    cyui::TextFilter filter_;
};

} // namespace cyimagelab::app
