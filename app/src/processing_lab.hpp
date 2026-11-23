#pragma once

#include "services.hpp"
#include "shader_lab.hpp"

#include <cyimagelab/ui/workspace.hpp>

#include <functional>
#include <memory>

namespace cyimagelab::app {

void register_processing_translations();

enum class LabMode { filters, shader };

struct LabActions {
    bool export_png = false, open_shader = false, save_shader = false, open_settings = false;
};

// Recomputes the shown processing on a full-resolution raster, for the PNG export. Safe off the interface thread.
using LabRender = std::function<RgbaImage(const Pixels&)>;

// The image processing page: a chain of examination filters, or a user compute shader in HLSL or GLSL.
// Processing runs in the background on a preview of at most 4096 pixels per side; each finished run
// replaces the preview, and the PNG export recomputes at full resolution.
class ProcessingLab {
public:
    ProcessingLab();
    ~ProcessingLab();
    ProcessingLab(const ProcessingLab&) = delete;
    ProcessingLab& operator=(const ProcessingLab&) = delete;

    // The parameter column. Also collects finished work and starts the next run.
    [[nodiscard]] LabActions draw_panel(const WorkspaceEngine&, const std::shared_ptr<const Pixels>& source,
                                        std::uint64_t source_revision, LabMode, bool busy);
    // Histogram and measurements of the shown result.
    void draw_histogram(float height) const;

    // The shown result, or null. Its revision changes with each new result.
    [[nodiscard]] const ui::RgbaPreview* preview() const noexcept;
    [[nodiscard]] std::uint64_t preview_revision() const noexcept;
    // 8-bit samples of the result when it has the source dimensions, for the pixel readout.
    [[nodiscard]] const Pixels* result_pixels() const noexcept;
    [[nodiscard]] bool running() const noexcept;

    // Translated one-line description of the shown processing, for the journal and the report.
    [[nodiscard]] std::string describe() const;
    [[nodiscard]] LabRender renderer() const;
    [[nodiscard]] bool shader_shown() const noexcept;
    // The code and language of the shown shader result; empty for a filter result.
    [[nodiscard]] std::string shown_shader_code() const;
    [[nodiscard]] ShaderLanguage shown_shader_language() const noexcept;

    void set_filters(std::vector<FilterStep>);
    void set_shader(std::string code, ShaderLanguage);
    [[nodiscard]] const std::string& shader_code() const noexcept;
    [[nodiscard]] ShaderLanguage shader_language() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cyimagelab::app
