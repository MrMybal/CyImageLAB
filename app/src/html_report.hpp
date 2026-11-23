#pragma once

#include "case_file.hpp"

#include <map>

namespace cyimagelab::app {

void register_report_translations();

struct HtmlMap {
    const Map* map = nullptr;
    bool categorical = false;
    std::string title;
};

// A processed image shown in the processing lab.
struct HtmlProcessing {
    std::string description, code, language;
    std::size_t width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};

struct HtmlResult {
    std::string title, task, status, tone, diagnostic, guidance;
    std::vector<std::pair<std::string, std::string>> findings; // Title and detail.
    std::size_t hidden_findings = 0;
    std::vector<Field> fields;
    std::size_t hidden_fields = 0;
    std::vector<HtmlMap> maps;
    std::string caption; // Image description from a vision model.
};

// Everything the HTML report shows, translated on the interface thread. Writing it needs no CyUI
// call, so it can run in the background while the shared report and pixels stay alive.
struct HtmlReportDocument {
    std::string lang;
    std::map<std::string, std::string, std::less<>> text;
    std::string generated, file_name, format, dimensions, channels, size, sha256, decoder, frame, reference;
    std::string case_title, examiner, case_notes, piece_notes;
    std::string origin_title, origin_tone, origin_credential, origin_signer;
    std::vector<std::pair<std::string, double>> scores;
    std::vector<HtmlResult> results, tools;
    std::vector<CaseEvent> journal;
    std::optional<HtmlProcessing> processing;
    std::shared_ptr<const Report> report, tool_report;
    std::shared_ptr<const Pixels> pixels;
};

struct HtmlReportSources {
    std::shared_ptr<const Image> file;
    std::shared_ptr<const Pixels> pixels;
    std::size_t frame = 0;
    const Image* reference = nullptr;
    std::shared_ptr<const Report> report, tool_report;
    const CaseFile* case_file = nullptr;
    std::optional<HtmlProcessing> processing;
};

// Call on the interface thread.
[[nodiscard]] HtmlReportDocument make_html_document(const HtmlReportSources&);
// A single self-contained HTML file: images are embedded, styles print well, nothing is fetched.
void write_html_report(const std::filesystem::path&, const HtmlReportDocument&);

} // namespace cyimagelab::app
