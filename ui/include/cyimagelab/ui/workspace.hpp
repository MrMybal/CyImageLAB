#pragma once

#include <cyimagelab/cyimagelab.hpp>
#include <cyui/Filter.h>
#include <cyui/modules/Images.h>

#include <array>
#include <limits>

namespace cyimagelab::ui {

struct RgbaPreview {
    std::size_t width, height;
    std::vector<std::uint8_t> rgba; // Straight alpha, row-major RGBA8.
};

// Prepare once on image change. The host uploads the result using its renderer.
[[nodiscard]] RgbaPreview make_image_preview(const Pixels&, std::size_t max_side = 4096);

// Call once at application startup, before drawing concurrently.
void register_translations();

inline constexpr std::size_t no_selection = std::numeric_limits<std::size_t>::max();

// ---- Shared vocabulary ---------------------------------------------------------------------------
// Analysis tasks in display order. WorkspaceState::tasks uses the same indices.
struct TaskInfo {
    Task task;
    const char* caption;     // English; translated by task_label.
    const char* description; // English; translated by task_description.
};
inline constexpr std::size_t task_count = 10;
[[nodiscard]] std::span<const TaskInfo> task_catalog() noexcept;
[[nodiscard]] std::string task_label(Task);
[[nodiscard]] std::string task_description(Task);
[[nodiscard]] std::string status_label(Status);
[[nodiscard]] cyui::Tone status_tone(Status);
[[nodiscard]] std::string map_label(std::string_view id);
[[nodiscard]] std::string analyzer_label(std::string_view id);
// A short explanation of how to read a result, or an empty string.
[[nodiscard]] std::string result_guidance(const AnalysisResult&);
// "2.4 MB" or "2,4 Mo" depending on the CyUI locale.
[[nodiscard]] std::string format_bytes(std::uint64_t bytes);

struct TaskAvailability {
    Task task;
    bool available;
    std::string reason;
};

// A checklist of the analysis tasks with descriptions and availability. True when the selection changed.
bool draw_task_selection(std::array<bool, task_count>& tasks, std::span<const TaskAvailability> availability = {});
// The checked tasks that are available.
[[nodiscard]] std::vector<Task> selected_tasks(const std::array<bool, task_count>& tasks,
                                               std::span<const TaskAvailability> availability = {});
// The C2PA and AI-detector verdict as a callout, a credential line and one bar per classifier score.
void draw_origin_summary(const OriginSummary&);

// ---- Viewer ----------------------------------------------------------------------------------------
enum class ViewMode { original, map, overlay, reference, compare };
// How the compare mode puts the image (A) and the reference or map (B) together.
enum class CompareStyle { side_by_side, curtain, blink };

struct ImageView {
    cyui::ImageData texture;
    const Pixels* pixels = nullptr; // Optional raw samples for the pixel readout.
    std::string_view name;
    std::uint64_t revision = 0;
};

struct MapView {
    const Map* map = nullptr;
    std::optional<Region> placement; // Bounds in image pixels. Empty means a comparison overlay.
    bool categorical = false;
    std::uint64_t revision = 0;
    std::size_t tile_side = 0; // Square tile in image pixels. A zero value divides the placement uniformly.
};

// Recognizes spatial maps and reads tile sizes from the producing result. Consumers can describe other placements directly.
[[nodiscard]] MapView map_view(const Map*, std::size_t image_width, std::size_t image_height,
                               std::uint64_t revision = 0, std::span<const Field> fields = {});

struct ViewerInput {
    ImageView image;
    ImageView reference;
    MapView layer;
    const ImageDescription* vision = nullptr;
    const Finding* finding = nullptr;
    std::size_t annotation = no_selection;
    std::uint64_t vision_revision = 0;
    // Every finding of the shown result. Located ones are outlined, and pairs such as "block.3.a" and
    // "block.3.b" are linked.
    std::span<const Finding> findings;
    // Names shown for the image and reference layers. Empty keeps "Image" and "Reference".
    std::string_view image_label, reference_label;
};

struct ViewerHit {
    ViewMode mode = ViewMode::original;
    std::optional<ImagePoint> image_pixel;
    std::optional<ImagePoint> map_cell;
    std::optional<float> map_value;
    bool clicked = false;
};

class ViewerState {
public:
    ViewMode mode = ViewMode::original;
    float overlay_opacity = 0.60f;
    bool annotations_visible = true;
    CompareStyle compare_style = CompareStyle::curtain;
    bool compare_map = false;   // Compare the image with the map instead of the reference.
    float curtain = 0.5f;       // Curtain position across the image, 0 to 1.
    bool blink_paused = false;

    void fit() noexcept { fit_pending_ = true; }
    void actual_size() noexcept { zoom_target_ = 1.0; }
    void zoom_by(double factor) noexcept { zoom_factor_ = zoom_factor_ > 0 ? zoom_factor_ * factor : factor; }

private:
    cyui::CanvasState canvas_;
    bool fit_pending_ = true;
    double zoom_target_ = 0, zoom_factor_ = 0;
    ViewMode previous_mode_ = ViewMode::original;
    CompareStyle previous_style_ = CompareStyle::curtain;
    bool blink_shows_b_ = false;
    std::size_t width_ = 0, height_ = 0;
    std::uint64_t source_revision_ = 0;
    const Map* range_map_ = nullptr;
    std::uint64_t range_revision_ = 0;
    std::array<float, 2> range_{};
    bool has_range_ = false;
    const ImageMask* mask_ = nullptr;
    std::uint64_t mask_revision_ = 0;
    std::size_t mask_width_ = 0, mask_height_ = 0;
    std::vector<std::uint8_t> mask_preview_;

    friend ViewerHit draw_viewer(const char*, ViewerState&, const ViewerInput&, ImVec2);
};

// Call inside an ImGui window. Each viewer needs its own state.
// While the pointer is over the image: F fits, 1 shows actual pixels, + and - zoom.
[[nodiscard]] ViewerHit draw_viewer(const char* id, ViewerState&, const ViewerInput&, ImVec2 size = {});

// ---- Report browser --------------------------------------------------------------------------------
struct ReportState {
    std::size_t result = no_selection;
    std::size_t map = no_selection;
    std::size_t finding = no_selection;
    std::size_t annotation = no_selection;
    cyui::TextFilter filter;
    cyui::TextFilter field_filter;
    const Report* previous = nullptr;
    std::uint64_t revision = 0;
    bool focus_findings = false; // Brings the findings tab forward on the next frame.
};

struct ReportSelection {
    const AnalysisResult* result = nullptr;
    const Map* map = nullptr;
    const Finding* finding = nullptr;
    std::size_t annotation = no_selection;
};

[[nodiscard]] ReportSelection selected_report_items(const Report*, const ReportState&) noexcept;
// Selects a result (and optionally one of its findings) from outside the browser, e.g. a dashboard.
void select_report_item(ReportState&, const Report&, std::uint64_t revision, std::size_t result,
                        std::size_t finding = no_selection);
void draw_report_browser(const char* id, ReportState&, const Report*, std::uint64_t revision = 0, ImVec2 size = {});

// ---- Workspace -------------------------------------------------------------------------------------
struct WorkspaceState {
    ViewerState viewer;
    ReportState report;
    std::array<bool, task_count> tasks{true, false, true, false, false, false, false, false, false, true};
    OriginSummary origin;
    const Report* origin_report = nullptr;
    std::uint64_t origin_revision = 0;
    float results_width = 0;   // Resizable side panels. Zero restores the default width.
    float inspector_width = 0;
};

struct WorkspaceInput {
    ViewerInput viewer;
    const Report* report = nullptr;
    std::uint64_t report_revision = 0;
    bool can_analyze = false;
    bool running = false;
    float progress = -1.0f; // Negative means progress is indeterminate.
    std::string_view error;
    bool show_header = true;  // Title, file name, actions, origin and progress above the panels.
    bool show_actions = true;
    bool actions_enabled = true;
    bool show_settings = false;
    std::span<const TaskAvailability> availability;
    bool show_origin = true;
    bool show_file_actions = true;
    bool show_result_list = true;
    std::string_view empty_message; // Shown in the inspector while there is no result. Empty uses the default.
};

struct WorkspaceActions {
    bool open_image = false;
    bool open_reference = false;
    bool clear_reference = false;
    bool export_report = false;
    bool open_settings = false;
    std::optional<std::vector<Task>> analyze; // Engaged only when requested.
    ViewerHit hit;
};

// An embeddable workspace. It returns user actions to the application.
[[nodiscard]] WorkspaceActions draw_workspace(const char* id, WorkspaceState&, const WorkspaceInput&, ImVec2 size = {});

} // namespace cyimagelab::ui
