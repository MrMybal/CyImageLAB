#include <cyimagelab/ui/workspace.hpp>

#include <cstdio>
#include <stdexcept>

namespace {
using namespace cyimagelab;
using namespace cyimagelab::ui;

void require(bool value, const char* text) {
    if (!value) throw std::runtime_error(text);
}

template<class Draw>
void frame(ImVec2 size, Draw draw, ImVec2 cursor = {-100, -100}) {
    auto& io = ImGui::GetIO();
    io.DisplaySize = size;
    io.DeltaTime = 1.0f / 60;
    io.AddMousePosEvent(cursor.x, cursor.y);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("Host", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings |
                                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
    draw();
    ImGui::End();
    ImGui::Render();
    require(ImGui::GetDrawData()->TotalVtxCount > 0, "The panel emitted no draw vertices.");
}

void test_previews() {
    Pixels raster{2, 1, 4, std::vector<std::uint16_t>{32768, 65535, 16384, 0, 65535, 0, 65535, 32768},
                  {"G", "R", "A", "B"}};
    const auto preview = make_image_preview(raster);
    require(preview.width == 2 && preview.height == 1 && preview.rgba ==
        std::vector<std::uint8_t>{255, 128, 0, 64, 0, 255, 128, 255}, "RGBA16 channel conversion.");
    require(make_image_preview(raster, 1).width == 1, "Resize bound.");
    raster.channels = 5;
    try {
        (void)make_image_preview(raster);
        throw std::runtime_error("Malformed preview was accepted.");
    } catch (const Error& error) {
        require(error.code() == ErrorCode::invalid_argument, "Unexpected preview error.");
    }
}

void test_widgets() {
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    // Headless modern texture mode, as in CyUI's tests: atlas textures stay pending without a GPU ID,
    // so scaled and monospace fonts can be baked on demand like in the desktop renderer.
    io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
    cyui::apply();
    cyui::loadFonts();
    register_translations();

    const Map residual{"noise-residual", 4, 3, {0, 0, 0, 0, 0, 0.3f, 0.6f, 0.7f, 0, 0, 1, 0}};
    const Map spectrum{"fft-log-magnitude", 4, 3, residual.values};
    require(map_view(&residual, 4, 3).placement.has_value() &&
            !map_view(&spectrum, 4, 3).placement.has_value(), "Spectrum cells have no image-pixel placement.");
    const Map sensor{"chromatic-support", 3, 2, {1, 0.5f, 0, 0.25f, 0.75f, 1}};
    const std::array sensor_fields{Field{"sensor.tile_side", "64", {}}};
    const auto sensor_layer = map_view(&sensor, 131, 69, 2, sensor_fields);
    require(sensor_layer.placement && sensor_layer.tile_side == 64, "Sensor tile placement.");
    require(!map_view(&sensor, 4, 3, 2, sensor_fields).placement, "Reject a mismatched tile grid.");
    const Map gpu{"gpu-tile-luminance-mean", 3, 2, sensor.values};
    const std::array automatic_gpu{Field{"gpu.tile_side", "64", {}}};
    const std::array manual_gpu{Field{"tile.side", "64", {}}};
    require(map_view(&gpu, 131, 69, 2, automatic_gpu).tile_side == 64 &&
            map_view(&gpu, 131, 69, 2, manual_gpu).tile_side == 64, "Automatic and manual GPU tile placement.");
    const Map jpeg{"jpeg-shifted-grid-support", 3, 2, sensor.values};
    const std::array jpeg_fields{Field{"jpeg.dct.map_cell_pixels", "64", {}}};
    require(map_view(&jpeg, 131, 69, 2, jpeg_fields).tile_side == 64, "JPEG coefficient tile placement.");
    const Map preview{"embedded.0.difference", 3, 2, sensor.values};
    require(map_view(&preview, 131, 69).placement.has_value(), "Resized embedded comparison registers on the image.");

    Report report{"frame.png", "0000", ImageFormat::png, 321, {}};
    AnalysisResult inspection;
    inspection.analyzer = "pixel-inspection";
    inspection.task = Task::manipulation;
    inspection.maps = {residual, spectrum};
    inspection.fields = {{"frame", "0", {}}};
    inspection.findings = {{"detected-region", "Example finding", Region{1, 0, 2, 1}, {}, 0.75}};
    inspection.vision = ImageDescription{4, 3, 0, "Image description", {
        {"Object", Region{1, 1, 1, 1}, ImagePoint{1, 1}, {{{1, 1}, {2, 1}, {2, 2}}},
            ImageMask{4, 3, {5, 1, 6}}, 0.8}
    }};
    report.results.push_back(std::move(inspection));

    WorkspaceState workspace;
    WorkspaceInput input;
    input.viewer.image = {{ImTextureID(2), 4, 3}, nullptr, "frame.png", 1};
    input.viewer.reference = {{ImTextureID(3), 4, 3}, nullptr, "reference.png", 2};
    input.report = &report;
    input.report_revision = 1;
    input.can_analyze = true;
    for (const auto& theme : cyui::builtInThemes()) {
        cyui::setTheme(theme.key.c_str());
        frame({1280, 700}, [&] {
            const auto callbacks = draw_workspace("##workspace", workspace, input);
            require(!callbacks.analyze && !callbacks.export_report, "An idle frame emitted a command.");
        });
    }
    require(selected_report_items(&report, workspace.report).map == &report.results.front().maps[0],
            "Report selects a previewable map.");

    cyui::setLocale("fr");
    require(cyui::tr("cyimagelab.Analyze", "Analyze") == "Analyser", "French catalog.");
    frame({500, 450}, [&] { (void)draw_workspace("##workspace", workspace, input); });
    workspace.report.annotation = 0;
    workspace.report.finding = 0;
    ++input.report_revision;
    frame({1280, 720}, [&] { (void)draw_workspace("##workspace", workspace, input); });
    require(workspace.report.annotation == no_selection && workspace.report.finding == no_selection, "Stale report selection.");

    ViewerState viewer;
    auto view = input.viewer;
    view.layer = map_view(&spectrum, 4, 3);
    viewer.mode = ViewMode::overlay;
    frame({470, 410}, [&] {
        const auto hit = draw_viewer("##individual-viewer", viewer, view);
        require(hit.mode == ViewMode::overlay, "The frequency map supports a visual comparison overlay.");
    });
    viewer.mode = ViewMode::map;
    frame({470, 410}, [&] {
        const auto hit = draw_viewer("##individual-viewer", viewer, view);
        require(hit.mode == ViewMode::map && !hit.image_pixel, "Standalone map mode.");
    });
    frame({470, 410}, [&] {
        const auto hit = draw_viewer("##individual-viewer", viewer, view);
        require(hit.map_cell && hit.map_value && !hit.image_pixel, "Standalone map returns its own sample coordinates.");
    }, {235, 210});

    view.image = {{ImTextureID(2), 131, 69}, nullptr, "tiles.png", 3};
    view.layer = sensor_layer;
    viewer.mode = ViewMode::overlay;
    frame({470, 410}, [&] { (void)draw_viewer("##individual-viewer", viewer, view); });
    bool tested = false;
    for (const float x : {100.0f, 220.0f, 350.0f, 430.0f}) {
        frame({470, 410}, [&] {
            const auto hit = draw_viewer("##individual-viewer", viewer, view);
            require(hit.mode == ViewMode::overlay && hit.image_pixel && hit.map_cell, "Aligned tile hover.");
            require(hit.map_cell->x == static_cast<int>(hit.image_pixel->x) / 64 &&
                    hit.map_cell->y == static_cast<int>(hit.image_pixel->y) / 64, "Hover uses the original tile pitch.");
            tested |= hit.image_pixel->x > 100 && hit.image_pixel->x < 128;
        }, {x, 210});
    }
    require(tested, "Test covers the area where a uniform stretch would select the last tile.");

    frame({570, 420}, [&] { draw_report_browser("##browser", workspace.report, &report, input.report_revision); });

    // Shared vocabulary and task selection.
    require(task_catalog().size() == task_count, "Task catalog size.");
    const std::array availability{TaskAvailability{Task::metadata, true, {}}, TaskAvailability{Task::forensic, false, "Missing"}};
    std::array<bool, task_count> tasks{};
    tasks[0] = true;
    tasks[9] = true;
    const auto chosen = selected_tasks(tasks, availability);
    require(chosen.size() == 1 && chosen.front() == Task::metadata, "Unavailable tasks are not selected.");
    frame({600, 600}, [&] { (void)draw_task_selection(tasks, availability); });
    cyui::setLocale("en");
    require(format_bytes(512) == "512 B" && format_bytes(2560) == "2.5 KB", "English byte sizes.");
    cyui::setLocale("fr");
    require(format_bytes(2560) == "2,5 Ko", "French byte sizes.");

    // A dashboard selects a finding from outside the browser.
    ReportState selection;
    select_report_item(selection, report, 9, 0, 0);
    const auto picked = selected_report_items(&report, selection);
    require(picked.result == &report.results[0] && picked.finding == &report.results[0].findings[0] &&
            selection.focus_findings, "External finding selection.");
    WorkspaceState fresh;
    input.report_revision = 9;
    fresh.report = selection;
    frame({1280, 720}, [&] { (void)draw_workspace("##external", fresh, input); });
    require(fresh.report.finding == 0 && !fresh.report.focus_findings, "The workspace keeps an external selection.");

    // Comparison modes and paired findings.
    ViewerState compare;
    ViewerInput pair = input.viewer;
    pair.layer = map_view(&residual, 4, 3);
    const std::array blocks{Finding{"block.1.a", "Repeated block 1 (A)", Region{0, 0, 1, 1}, {}, {}},
                            Finding{"block.1.b", "Repeated block 1 (B)", Region{2, 1, 1, 1}, {}, {}}};
    pair.findings = blocks;
    pair.finding = &blocks[0];
    compare.mode = ViewMode::compare;
    for (const auto style : {CompareStyle::side_by_side, CompareStyle::curtain, CompareStyle::blink}) {
        compare.compare_style = style;
        for (const bool with_map : {false, true}) {
            compare.compare_map = with_map;
            frame({700, 420}, [&] {
                const auto hit = draw_viewer("##compare", compare, pair);
                require(hit.mode == ViewMode::compare, "Compare mode is available with a reference and a map.");
            }, {200, 220});
        }
    }
    compare.mode = ViewMode::original;
    frame({700, 420}, [&] { (void)draw_viewer("##compare", compare, pair); });
    auto alone = pair;
    alone.reference = {};
    alone.layer = {};
    compare.mode = ViewMode::compare;
    frame({700, 420}, [&] {
        require(draw_viewer("##compare", compare, alone).mode == ViewMode::original, "Compare needs a second layer.");
    });
}
} // namespace

int main() {
    ImGui::CreateContext();
    try {
        test_previews();
        test_widgets();
        ImGui::DestroyContext();
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        ImGui::DestroyContext();
        return 1;
    }
}
