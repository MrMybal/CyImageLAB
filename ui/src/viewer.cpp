#include <cyimagelab/ui/workspace.hpp>

#include "strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <type_traits>

namespace cyimagelab::ui {
namespace {

using detail::label;
using detail::text;

struct Extent { std::size_t width = 0, height = 0; };

Extent extent(const ImageView& image) {
    if (image.pixels && image.pixels->width && image.pixels->height) {
        return {image.pixels->width, image.pixels->height};
    }
    if (image.texture.width > 0 && image.texture.height > 0) {
        return {static_cast<std::size_t>(image.texture.width), static_cast<std::size_t>(image.texture.height)};
    }
    return {};
}

Extent extent(const Map* map) {
    if (!map || !map->width || !map->height || map->width > map->values.size() / map->height ||
        map->width * map->height != map->values.size()) return {};
    return {map->width, map->height};
}

struct ScreenBox { ImVec2 low, high; };

ScreenBox screen_box(const cyui::CanvasView& view, ImVec2 origin, Region region) {
    return {view.screen({static_cast<double>(region.x), static_cast<double>(region.y)}, origin),
            view.screen({static_cast<double>(region.x) + region.width,
                         static_cast<double>(region.y) + region.height}, origin)};
}

ScreenBox clip_box(ScreenBox box, const cyui::Rect& clip) {
    return {{std::max(box.low.x, clip.min.x), std::max(box.low.y, clip.min.y)},
            {std::min(box.high.x, clip.max.x), std::min(box.high.y, clip.max.y)}};
}

void checkerboard(ImDrawList& draw, ScreenBox box, const cyui::Rect& clip) {
    const auto visible = clip_box(box, clip);
    const auto tile = cyui::dp(14);
    const auto& p = cyui::palette();
    if (!(tile > 0) || visible.low.x >= visible.high.x || visible.low.y >= visible.high.y) return;
    draw.AddRectFilled(visible.low, visible.high, p.bg2);
    for (float y = visible.low.y; y < visible.high.y; y += tile) {
        const auto row = static_cast<unsigned>((y - visible.low.y) / tile + 0.5f);
        for (float x = visible.low.x; x < visible.high.x; x += tile) {
            const auto column = static_cast<unsigned>((x - visible.low.x) / tile + 0.5f);
            if ((row + column) % 2 == 0) continue;
            draw.AddRectFilled({x, y}, {std::min(x + tile, visible.high.x), std::min(y + tile, visible.high.y)}, p.bg3);
        }
    }
}

template<class Colour>
void draw_cells(ImDrawList& draw, ScreenBox box, const cyui::Rect& clip, Extent grid, Colour colour,
                std::size_t budget = 3500, double tile_pixels = 0) {
    const auto visible = clip_box(box, clip);
    if (visible.low.x >= visible.high.x || visible.low.y >= visible.high.y || !grid.width || !grid.height) return;
    const auto dx = tile_pixels > 0 ? tile_pixels : (static_cast<double>(box.high.x) - box.low.x) / grid.width;
    const auto dy = tile_pixels > 0 ? tile_pixels : (static_cast<double>(box.high.y) - box.low.y) / grid.height;
    if (!(dx > 0 && dy > 0)) return;
    const auto cell = [](double bound, float low, double step, std::size_t size, bool high) {
        const auto i = (bound - low) / step;
        return static_cast<std::size_t>(std::clamp(high ? std::ceil(i) : std::floor(i), 0.0, static_cast<double>(size)));
    };
    const auto x0 = cell(visible.low.x, box.low.x, dx, grid.width, false);
    const auto y0 = cell(visible.low.y, box.low.y, dy, grid.height, false);
    const auto x1 = cell(visible.high.x, box.low.x, dx, grid.width, true);
    const auto y1 = cell(visible.high.y, box.low.y, dy, grid.height, true);
    if (x1 <= x0 || y1 <= y0) return;
    const auto sw = static_cast<double>(x1 - x0), sh = static_cast<double>(y1 - y0);
    const auto factor = std::max(1.0, std::sqrt(sw * sh / budget));
    const auto sx = std::max<std::size_t>(static_cast<std::size_t>(std::ceil(factor)), (x1 - x0) / budget + 1);
    const auto sy = std::max<std::size_t>(static_cast<std::size_t>(std::ceil(factor)), (y1 - y0) / budget + 1);
    for (std::size_t y = y0; y < y1;) {
        const auto next_y = y + std::min(sy, y1 - y);
        for (std::size_t x = x0; x < x1;) {
            const auto next_x = x + std::min(sx, x1 - x);
            const auto value = colour(x + (next_x - x) / 2, y + (next_y - y) / 2);
            if (value) {
                draw.AddRectFilled({static_cast<float>(box.low.x + x * dx), static_cast<float>(box.low.y + y * dy)},
                    {std::min(box.high.x, static_cast<float>(box.low.x + next_x * dx)),
                     std::min(box.high.y, static_cast<float>(box.low.y + next_y * dy))}, value);
            }
            x = next_x;
        }
        y = next_y;
    }
}

ImU32 map_colour(float v, std::array<float, 2> range, bool categorical, bool overlay, float opacity) {
    const auto& p = cyui::palette();
    if (!std::isfinite(v)) return overlay ? 0 : p.bg1;
    if (categorical) {
        if (v < 1) return overlay ? 0 : p.bg0;
        const auto colour = cyui::categorical(static_cast<int>(std::min(v, 255.0f)) - 1);
        return overlay ? cyui::alpha(colour, opacity) : colour;
    }
    const auto lo = static_cast<double>(range[0]), hi = static_cast<double>(range[1]);
    const auto diverging = lo < 0 && hi > 0;
    const auto fraction = diverging ? std::abs(v) / std::max(-lo, hi) :
        hi > lo ? (v - lo) / (hi - lo) : v == 0 ? 0.0 : 0.5;
    const auto intensity = static_cast<float>(std::clamp(fraction, 0.0, 1.0));
    const auto ink = diverging && v < 0 ? p.info : p.accent;
    return overlay ? cyui::alpha(ink, intensity * opacity) : cyui::mix(p.bg0, ink, intensity);
}

bool contains(Region r, cyui::Point p) {
    return p.x >= r.x && p.y >= r.y && p.x < static_cast<double>(r.x) + r.width &&
           p.y < static_cast<double>(r.y) + r.height;
}

Region image_rectangle(Extent size) { return {0, 0, size.width, size.height}; }

void outline(ImDrawList& draw, const cyui::CanvasView& view, ImVec2 origin, Region region, Extent image,
             ImU32 colour, bool fill) {
    if (region.x >= image.width || region.y >= image.height || !region.width || !region.height) return;
    region.width = std::min(region.width, image.width - region.x);
    region.height = std::min(region.height, image.height - region.y);
    const auto box = screen_box(view, origin, region);
    if (fill) draw.AddRectFilled(box.low, box.high, cyui::alpha(colour, 0.16f));
    draw.AddRect(box.low, box.high, colour, 0, 0, cyui::dp(fill ? 2.0f : 1.0f));
}

std::optional<ImVec2> coordinate(const ImagePoint& point, const cyui::CanvasView& view, ImVec2 origin, Extent image) {
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || point.x < 0 || point.y < 0 ||
        point.x > image.width || point.y > image.height) return {};
    return view.screen({point.x, point.y}, origin);
}

void draw_annotations(ImDrawList& draw, const cyui::CanvasView& view, ImVec2 origin, Extent image,
                      const ImageDescription& description, std::size_t selected) {
    const auto& p = cyui::palette();
    std::size_t remaining_segments = 1800;
    const auto draw_one = [&](std::size_t i) {
        const auto& annotation = description.annotations[i];
        const auto colour = i == selected ? p.accentHover : p.info;
        if (annotation.region) outline(draw, view, origin, *annotation.region, image, colour, i == selected);
        if (annotation.point) {
            if (const auto point = coordinate(*annotation.point, view, origin, image)) {
                draw.AddCircleFilled(*point, cyui::dp(i == selected ? 4.0f : 3.0f), colour);
            }
        }
        for (const auto& polygon : annotation.polygons) {
            for (std::size_t j = 0; j < polygon.size() && remaining_segments; ++j, --remaining_segments) {
                const auto first = coordinate(polygon[j], view, origin, image);
                const auto next = coordinate(polygon[(j + 1) % polygon.size()], view, origin, image);
                if (first && next) draw.AddLine(*first, *next, colour, cyui::dp(1.5f));
            }
            if (!remaining_segments) break;
        }
    };
    const auto count = std::min<std::size_t>(description.annotations.size(), 96);
    if (selected < description.annotations.size()) draw_one(selected);
    for (std::size_t i = 0; i < count; ++i) if (i != selected) draw_one(i);
}

std::vector<std::uint8_t> mask_preview(const ImageMask& mask, Extent grid) {
    if (!mask.width || !mask.height || mask.width > std::numeric_limits<std::size_t>::max() / mask.height) return {};
    const auto pixels = mask.width * mask.height;
    std::size_t total = 0;
    for (const auto run : mask.runs) {
        if (run > pixels - total) return {};
        total += run;
    }
    if (total != pixels) return {};
    std::vector<std::uint8_t> cells(grid.width * grid.height);
    std::size_t run = 0, end = mask.runs.front();
    for (std::size_t y = 0; y < grid.height; ++y) {
        const auto source_y = std::min(mask.height - 1, static_cast<std::size_t>((y + 0.5) * mask.height / grid.height));
        for (std::size_t x = 0; x < grid.width; ++x) {
            const auto source_x = std::min(mask.width - 1, static_cast<std::size_t>((x + 0.5) * mask.width / grid.width));
            const auto target = source_y * mask.width + source_x;
            while (target >= end && run + 1 < mask.runs.size()) end += mask.runs[++run];
            cells[y * grid.width + x] = static_cast<std::uint8_t>(run % 2);
        }
    }
    return cells;
}


std::string sample_text(double value, bool integral) {
    char buffer[32]{};
    if (integral) std::snprintf(buffer, sizeof buffer, "%.0f", value);
    else std::snprintf(buffer, sizeof buffer, "%.4g", value);
    return buffer;
}

// "R 120  G 64  B 3" for the pixel under the pointer, from the decoded samples.
std::string pixel_values(const Pixels* pixels, ImagePoint coordinate) {
    if (!pixels || !pixels->width || !pixels->height || !pixels->channels) return {};
    const auto x = static_cast<std::size_t>(coordinate.x), y = static_cast<std::size_t>(coordinate.y);
    if (x >= pixels->width || y >= pixels->height) return {};
    std::string result;
    std::visit([&](const auto& data) {
        using Value = typename std::decay_t<decltype(data)>::value_type;
        if (pixels->width > data.size() / pixels->height / pixels->channels) return;
        const auto offset = (y * pixels->width + x) * pixels->channels;
        for (std::size_t c = 0; c < std::min<std::size_t>(pixels->channels, 6); ++c) {
            if (!result.empty()) result += "  ";
            result += c < pixels->channel_names.size() ? pixels->channel_names[c] : std::to_string(c + 1);
            result += ' ';
            result += sample_text(static_cast<double>(data[offset + c]), std::is_integral_v<Value>);
        }
    }, pixels->samples);
    return result;
}

void pixel_tooltip(const Pixels* pixels, ImagePoint coordinate) {
    const auto values = pixel_values(pixels, coordinate);
    if (values.empty() || !ImGui::BeginTooltip()) return;
    ImGui::Text("%s  %.0f, %.0f", text("Pixel").c_str(), coordinate.x, coordinate.y);
    cyui::textMono("%s", values.c_str());
    ImGui::EndTooltip();
}

void colour_bar(std::array<float, 2> range, float width) {
    const auto pos = ImGui::GetCursorScreenPos();
    const auto height = ImGui::GetTextLineHeight();
    const auto top = pos.y + height * 0.25f;
    const auto bottom = pos.y + height * 0.80f;
    auto& draw = *ImGui::GetWindowDrawList();
    constexpr int steps = 24;
    for (int i = 0; i < steps; ++i) {
        const auto v = std::lerp(range[0], range[1], (i + 0.5f) / steps);
        draw.AddRectFilled({pos.x + width * i / steps, top}, {pos.x + width * (i + 1) / steps, bottom},
                           map_colour(v, range, false, false, 1));
    }
    draw.AddRect({pos.x, top}, {pos.x + width, bottom}, cyui::palette().line);
    ImGui::Dummy({width, height});
}

// Writes `right` against the right edge of the current line when it fits.
void right_text(const std::string& right) {
    const auto width = ImGui::CalcTextSize(right.c_str()).x;
    ImGui::SameLine();
    const auto available = ImGui::GetContentRegionAvail().x;
    if (width + cyui::dp(8) > available) {
        ImGui::NewLine();
        return;
    }
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + available - width);
    cyui::textDim("%s", right.c_str());
}

bool viewer_shortcut(ImGuiKey key) {
    const auto& io = ImGui::GetIO();
    return !io.WantTextInput && !io.KeyCtrl && ImGui::IsKeyPressed(key, false);
}

// Paired findings ("block.3.a" and "block.3.b") share the key "block.3".
std::string_view pair_key(std::string_view id) {
    return id.size() > 2 && (id.ends_with(".a") || id.ends_with(".b")) ? id.substr(0, id.size() - 2) : std::string_view{};
}

std::size_t partner_of(std::span<const Finding> findings, std::size_t index) {
    const auto key = pair_key(findings[index].id);
    if (key.empty()) return no_selection;
    const auto matches = [&](std::size_t j) {
        return j != index && j < findings.size() && findings[j].region && pair_key(findings[j].id) == key;
    };
    if (matches(index + 1)) return index + 1;
    if (index && matches(index - 1)) return index - 1;
    for (std::size_t j = 0; j < findings.size(); ++j) if (matches(j)) return j;
    return no_selection;
}

ImVec2 centre(const ScreenBox& box) { return {(box.low.x + box.high.x) * 0.5f, (box.low.y + box.high.y) * 0.5f}; }

// Every located finding as a faint outline, links between paired regions, and the selection on top.
void draw_findings(ImDrawList& draw, const cyui::CanvasView& view, ImVec2 origin, Extent image,
                   std::span<const Finding> findings, const Finding* selected) {
    const auto& p = cyui::palette();
    const auto clip = [&](Region region) {
        region.width = std::min(region.width, image.width - std::min(region.x, image.width));
        region.height = std::min(region.height, image.height - std::min(region.y, image.height));
        return screen_box(view, origin, region);
    };
    std::size_t selected_index = no_selection;
    std::size_t budget = 800;
    for (std::size_t i = 0; i < findings.size() && budget; ++i) {
        const auto& finding = findings[i];
        if (&finding == selected) selected_index = i;
        if (!finding.region || finding.region->x >= image.width || finding.region->y >= image.height) continue;
        --budget;
        const auto box = clip(*finding.region);
        draw.AddRect(box.low, box.high, cyui::alpha(p.warning, 0.55f), 0, 0, cyui::dp(1));
        if (finding.id.ends_with(".a")) {
            const auto partner = partner_of(findings, i);
            if (partner != no_selection && findings[partner].region->x < image.width &&
                findings[partner].region->y < image.height) {
                draw.AddLine(centre(box), centre(clip(*findings[partner].region)), cyui::alpha(p.warning, 0.45f), cyui::dp(1));
            }
        }
    }
    if (!selected || !selected->region) return;
    if (selected_index == no_selection) {
        outline(draw, view, origin, *selected->region, image, p.warning, true);
        return;
    }
    const auto partner = partner_of(findings, selected_index);
    if (partner != no_selection) {
        const auto a = clip(*selected->region), b = clip(*findings[partner].region);
        draw.AddLine(centre(a), centre(b), p.warning, cyui::dp(2));
        outline(draw, view, origin, *findings[partner].region, image, p.info, true);
    }
    outline(draw, view, origin, *selected->region, image, p.warning, true);
}

void corner_label(ImDrawList& draw, ImVec2 position, const std::string& caption) {
    const auto& p = cyui::palette();
    const auto size = ImGui::CalcTextSize(caption.c_str());
    const auto pad = cyui::dp(5, 3);
    draw.AddRectFilled(position, {position.x + size.x + pad.x * 2, position.y + size.y + pad.y * 2},
                       cyui::alpha(p.bg0, 0.85f), cyui::dp(3));
    draw.AddText({position.x + pad.x, position.y + pad.y}, p.text, caption.c_str());
}

} // namespace

ViewerHit draw_viewer(const char* id, ViewerState& state, const ViewerInput& input, ImVec2 size) {
    ViewerHit hit;
    const auto original = extent(input.image);
    const auto reference = extent(input.reference);
    const auto grid = extent(input.layer.map);
    const auto& placement = input.layer.placement;
    const auto can_overlay = grid.width && original.width;
    const auto tiles = input.layer.tile_side;
    const auto aligned = placement && placement->x < original.width && placement->y < original.height &&
        placement->width && placement->height && placement->width <= original.width - placement->x &&
        placement->height <= original.height - placement->y &&
        (!tiles || (grid.width == 1 + (placement->width - 1) / tiles && grid.height == 1 + (placement->height - 1) / tiles));
    const auto overlay_area = aligned ? *placement : image_rectangle(original);
    const bool can_compare = original.width && (reference.width || grid.width);

    const ViewMode available_modes[]{ViewMode::original, ViewMode::map, ViewMode::overlay, ViewMode::reference, ViewMode::compare};
    const char* captions[]{"Image", "Map", "Overlay", "Reference", "Compare"};
    const auto image_name = input.image_label.empty() ? text("Image") : std::string(input.image_label);
    const auto reference_name = input.reference_label.empty() ? text("Reference") : std::string(input.reference_label);
    const bool enabled[]{original.width != 0, grid.width != 0, can_overlay, reference.width != 0, can_compare};
    const bool visible = [&] {
        const cyui::ScopedVar padding(ImGuiStyleVar_WindowPadding, cyui::dp(6, 6));
        return ImGui::BeginChild(id, size, ImGuiChildFlags_Borders,
                                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    }();
    if (visible) {
        if (!original.width && !grid.width && !reference.width) {
            cyui::emptyState(text("No image").c_str(), text("Open an image to inspect it.").c_str(), cyui::icon::photo);
            ImGui::EndChild();
            return hit;
        }
        std::array<ViewMode, 5> modes{};
        std::array<std::string, 5> names{};
        std::array<const char*, 5> labels{};
        int count = 0, selected = -1;
        for (std::size_t i = 0; i < std::size(enabled); ++i) {
            if (!enabled[i]) continue;
            if (state.mode == available_modes[i]) selected = count;
            modes[count] = available_modes[i];
            names[count] = i == 0 ? image_name : i == 3 ? reference_name : text(captions[i]);
            labels[count] = names[count].c_str();
            ++count;
        }
        if (selected < 0) selected = 0;

        // Toolbar: view mode, zoom, annotations, opacity.
        const auto toolbar_width = ImGui::GetContentRegionAvail().x;
        const auto overlay_now = modes[selected] == ViewMode::overlay;
        const auto controls = cyui::dp(overlay_now ? 330.0f : 190.0f);
        if (toolbar_width - controls > cyui::dp(300)) {
            cyui::segmented("##view-mode", labels.data(), count, &selected,
                            std::min(cyui::dp(88.0f) * count, toolbar_width - controls));
        } else {
            cyui::combo("##view-mode", &selected, labels.data(), count,
                        std::max(cyui::dp(90), std::min(cyui::dp(150), toolbar_width - controls)));
        }
        if (ImGui::IsItemHovered()) cyui::tooltip(text("Image, analysis map, map over the image, reference, or a comparison of two layers").c_str());
        state.mode = modes[selected];
        hit.mode = state.mode;
        ImGui::SameLine();
        cyui::toolbarSeparator();
        ImGui::SameLine();
        if (cyui::iconButton(cyui::icon::zoomOut, text("Zoom out (-)").c_str())) state.zoom_by(1 / 1.25);
        ImGui::SameLine(0, cyui::dp(2));
        if (cyui::iconButton(cyui::icon::zoomIn, text("Zoom in (+)").c_str())) state.zoom_by(1.25);
        ImGui::SameLine(0, cyui::dp(2));
        if (cyui::ghostButton("1:1")) state.actual_size();
        if (ImGui::IsItemHovered()) cyui::tooltip(text("Actual pixels (1)").c_str());
        ImGui::SameLine(0, cyui::dp(2));
        if (cyui::iconButton(cyui::icon::viewAll, text("Fit image (F)").c_str())) state.fit();
        const auto overlay = state.mode == ViewMode::overlay;
        const auto comparing = state.mode == ViewMode::compare;
        const bool located = std::ranges::any_of(input.findings, [](const Finding& f) { return f.region.has_value(); });
        const bool has_marks = input.vision || located || (input.finding && input.finding->region);
        if (has_marks && (state.mode == ViewMode::original || overlay)) {
            ImGui::SameLine();
            cyui::toolbarSeparator();
            ImGui::SameLine();
            if (cyui::iconButton(state.annotations_visible ? cyui::icon::view : cyui::icon::hide,
                                 text("Show annotations and findings").c_str(), state.annotations_visible)) {
                state.annotations_visible = !state.annotations_visible;
            }
        }
        if (overlay) {
            ImGui::SameLine();
            cyui::toolbarSeparator();
            ImGui::SameLine();
            cyui::textDim("%s", text("Opacity").c_str());
            ImGui::SameLine();
            cyui::sliderBar("##opacity", &state.overlay_opacity, 0.0f, 1.0f, "%.2f",
                            std::max(cyui::dp(60), std::min(cyui::dp(120), ImGui::GetContentRegionAvail().x)));
        }

        // Comparison: which layer faces the image, and how.
        if (!reference.width) state.compare_map = true;
        if (!grid.width) state.compare_map = false;
        if (comparing) {
            const std::array style_names{text("Side by side"), text("Curtain"), text("Blink")};
            const std::array style_labels{style_names[0].c_str(), style_names[1].c_str(), style_names[2].c_str()};
            int style = static_cast<int>(state.compare_style);
            cyui::segmented("##compare-style", style_labels.data(), 3, &style,
                            std::min(cyui::dp(270), ImGui::GetContentRegionAvail().x * 0.6f));
            state.compare_style = static_cast<CompareStyle>(std::clamp(style, 0, 2));
            ImGui::SameLine();
            if (reference.width && grid.width) {
                const std::array with_names{reference_name, text("Map")};
                const std::array with_labels{with_names[0].c_str(), with_names[1].c_str()};
                int with = state.compare_map ? 1 : 0;
                cyui::combo("##compare-with", &with, with_labels.data(), 2, cyui::dp(120));
                state.compare_map = with == 1;
                if (ImGui::IsItemHovered()) cyui::tooltip(text("Layer compared with the image").c_str());
            } else {
                cyui::textDim("%s %s", text("Image versus").c_str(), state.compare_map ? text("Map").c_str() : reference_name.c_str());
            }
            if (state.compare_style == CompareStyle::blink) {
                ImGui::SameLine();
                if (cyui::iconButton(state.blink_paused ? cyui::icon::play : cyui::icon::pause,
                                     text(state.blink_paused ? "Resume blinking" : "Pause blinking").c_str())) {
                    state.blink_paused = !state.blink_paused;
                    state.blink_shows_b_ = false;
                }
            }
            if (!state.compare_map && (reference.width != original.width || reference.height != original.height)) {
                const cyui::ScopedFont small(nullptr, 0.9f);
                cyui::textFaint("%s", text("The reference is stretched to the image size. Pixels do not correspond one to one.").c_str());
            }
        }
        if (overlay && !aligned) {
            const std::string_view name = input.layer.map->name;
            const cyui::ScopedFont small(nullptr, 0.9f);
            ImGui::PushTextWrapPos();
            cyui::textFaint("%s", text(name == "frequency-log-power" || name == "fft-log-magnitude"
                ? "Visual comparison. The spectrum cells represent frequencies."
                : "Visual comparison. This map has no recorded alignment with the image.").c_str());
            ImGui::PopTextWrapPos();
        }

        const auto showing_reference = state.mode == ViewMode::reference;
        const auto standalone = state.mode == ViewMode::map;
        const auto side_by_side = comparing && state.compare_style == CompareStyle::side_by_side;
        const auto using_layer = standalone || overlay || (comparing && state.compare_map);
        const auto size_px = standalone ? grid : showing_reference ? reference : original;
        const auto& image = showing_reference ? input.reference : input.image;
        const auto revision = standalone ? input.layer.revision : image.revision;
        const auto previous_domain = state.previous_mode_ == ViewMode::reference || state.previous_mode_ == ViewMode::map ?
            state.previous_mode_ : ViewMode::original;
        const auto domain = showing_reference || standalone ? state.mode : ViewMode::original;
        const auto previous_split = state.previous_mode_ == ViewMode::compare && state.previous_style_ == CompareStyle::side_by_side;
        if (previous_domain != domain || state.width_ != size_px.width || state.height_ != size_px.height ||
            revision != state.source_revision_ || previous_split != side_by_side) state.fit();
        state.previous_mode_ = state.mode;
        state.previous_style_ = state.compare_style;
        state.width_ = size_px.width;
        state.height_ = size_px.height;
        state.source_revision_ = revision;

        if (using_layer && (state.range_map_ != input.layer.map || state.range_revision_ != input.layer.revision)) {
            state.range_map_ = input.layer.map;
            state.range_revision_ = input.layer.revision;
            float low = std::numeric_limits<float>::infinity(), high = -low;
            for (const auto value : input.layer.map->values) {
                if (!std::isfinite(value)) continue;
                low = std::min(low, value);
                high = std::max(high, value);
            }
            state.has_range_ = low <= high;
            state.range_ = state.has_range_ ? std::array{low, high} : std::array{0.0f, 0.0f};
        }

        const auto room = ImGui::GetContentRegionAvail();
        const auto status_height = ImGui::GetTextLineHeightWithSpacing() * (using_layer ? 2 : 1) + cyui::dp(2);
        const auto opacity = std::isfinite(state.overlay_opacity) ? std::clamp(state.overlay_opacity, 0.0f, 1.0f) : 0.6f;
        const auto tile_side = (overlay || comparing) && aligned ? tiles : 0;
        constexpr float min_zoom = 0.00001f, max_zoom = 64.0f;
        {
            cyui::CanvasOptions settings;
            settings.grid = false;
            settings.minZoom = min_zoom;
            settings.maxZoom = max_zoom;
            cyui::CanvasScope canvas("##image-canvas", state.canvas_,
                                     {room.x, std::max(cyui::dp(28), room.y - status_height)}, settings);
            const auto& frame = canvas.frame();
            auto& view = state.canvas_.view;
            const auto gap = cyui::dp(3);
            const auto half = side_by_side ? std::max(1.0f, (frame.bounds.max.x - frame.bounds.min.x - gap) * 0.5f) : 0.0f;
            if (frame.hovered) {
                if (viewer_shortcut(ImGuiKey_F)) state.fit();
                if (viewer_shortcut(ImGuiKey_1) || viewer_shortcut(ImGuiKey_Keypad1)) state.actual_size();
                if (viewer_shortcut(ImGuiKey_Equal) || viewer_shortcut(ImGuiKey_KeypadAdd)) state.zoom_by(1.25);
                if (viewer_shortcut(ImGuiKey_Minus) || viewer_shortcut(ImGuiKey_KeypadSubtract)) state.zoom_by(1 / 1.25);
            }
            if (state.fit_pending_ || (frame.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) {
                auto available = frame.bounds.size();
                if (side_by_side) available.x = half;
                view.fit({0, 0}, {static_cast<double>(size_px.width), static_cast<double>(size_px.height)},
                         available, cyui::dp(14));
                state.fit_pending_ = false;
                state.zoom_target_ = state.zoom_factor_ = 0;
            }
            if (state.zoom_target_ > 0 || state.zoom_factor_ > 0) {
                const auto target = state.zoom_target_ > 0 ? state.zoom_target_ : view.zoom * state.zoom_factor_;
                const ImVec2 centre_point{side_by_side ? frame.bounds.min.x + half * 0.5f : (frame.bounds.min.x + frame.bounds.max.x) * 0.5f,
                                          (frame.bounds.min.y + frame.bounds.max.y) * 0.5f};
                view.zoomAt(centre_point, std::clamp(target, static_cast<double>(min_zoom), static_cast<double>(max_zoom)),
                            frame.bounds.min);
                state.zoom_target_ = state.zoom_factor_ = 0;
            }
            auto& draw = *ImGui::GetWindowDrawList();
            const auto origin = frame.bounds.min;
            const auto area = image_rectangle(size_px);
            const auto box = screen_box(view, origin, area);

            // The compared layer B, drawn over `layer_origin` within `clip`.
            const auto draw_b = [&](ImVec2 layer_origin, const cyui::Rect& clip) {
                const auto b_box = screen_box(view, layer_origin, area);
                if (!state.compare_map) {
                    checkerboard(draw, b_box, clip);
                    if (input.reference.texture.texture) {
                        draw.AddImage(input.reference.texture.texture, b_box.low, b_box.high,
                                      input.reference.texture.uvMin, input.reference.texture.uvMax);
                    }
                } else if (state.has_range_) {
                    const auto visible_box = clip_box(b_box, clip);
                    if (visible_box.low.x < visible_box.high.x && visible_box.low.y < visible_box.high.y)
                        draw.AddRectFilled(visible_box.low, visible_box.high, cyui::palette().bg0);
                    draw_cells(draw, screen_box(view, layer_origin, overlay_area), clip, grid, [&](std::size_t x, std::size_t y) {
                        return map_colour(input.layer.map->values[y * grid.width + x], state.range_,
                                          input.layer.categorical, false, 1);
                    }, 3500, view.zoom * tile_side);
                }
            };
            const auto draw_a = [&](ImVec2 layer_origin, const cyui::Rect& clip) {
                const auto a_box = screen_box(view, layer_origin, area);
                checkerboard(draw, a_box, clip);
                if (input.image.texture.texture) {
                    draw.AddImage(input.image.texture.texture, a_box.low, a_box.high,
                                  input.image.texture.uvMin, input.image.texture.uvMax);
                }
            };
            const auto b_name = state.compare_map ? text("Map") : reference_name;
            ImVec2 hover_origin = origin;

            if (comparing) {
                if (side_by_side) {
                    const cyui::Rect left{frame.bounds.min, {frame.bounds.min.x + half, frame.bounds.max.y}};
                    const cyui::Rect right{{frame.bounds.min.x + half + gap, frame.bounds.min.y}, frame.bounds.max};
                    const ImVec2 right_origin{right.min.x, origin.y};
                    draw.PushClipRect(left.min, left.max, true);
                    draw_a(origin, left);
                    draw.PopClipRect();
                    draw.PushClipRect(right.min, right.max, true);
                    draw_b(right_origin, right);
                    draw.PopClipRect();
                    draw.AddRectFilled({left.max.x, left.min.y}, {right.min.x, right.max.y}, cyui::palette().lineStrong);
                    corner_label(draw, {left.min.x + cyui::dp(6), left.min.y + cyui::dp(6)}, "A · " + image_name);
                    corner_label(draw, {right.min.x + cyui::dp(6), right.min.y + cyui::dp(6)}, "B · " + b_name);
                    if (ImGui::GetIO().MousePos.x >= right.min.x) hover_origin = right_origin;
                } else if (state.compare_style == CompareStyle::curtain) {
                    const auto width = std::max(1.0f, box.high.x - box.low.x);
                    if (frame.hovered && ImGui::IsMouseDown(ImGuiMouseButton_Left) && !state.canvas_.panning) {
                        state.curtain = std::clamp((ImGui::GetIO().MousePos.x - box.low.x) / width, 0.0f, 1.0f);
                    }
                    const auto split = std::clamp(box.low.x + width * std::clamp(state.curtain, 0.0f, 1.0f),
                                                  frame.bounds.min.x, frame.bounds.max.x);
                    draw_a(origin, frame.bounds);
                    const cyui::Rect right{{split, frame.bounds.min.y}, frame.bounds.max};
                    draw.PushClipRect(right.min, right.max, true);
                    draw_b(origin, right);
                    draw.PopClipRect();
                    const auto& p = cyui::palette();
                    draw.AddLine({split, frame.bounds.min.y}, {split, frame.bounds.max.y}, p.accent, cyui::dp(2));
                    const ImVec2 knob{split, (frame.bounds.min.y + frame.bounds.max.y) * 0.5f};
                    draw.AddCircleFilled(knob, cyui::dp(8), p.accent);
                    draw.AddText({knob.x - ImGui::CalcTextSize("<>").x * 0.5f, knob.y - ImGui::GetFontSize() * 0.5f},
                                 p.accentText, "<>");
                    corner_label(draw, {frame.bounds.min.x + cyui::dp(6), frame.bounds.min.y + cyui::dp(6)}, "A · " + image_name);
                    const auto b_label = "B · " + b_name;
                    corner_label(draw, {frame.bounds.max.x - ImGui::CalcTextSize(b_label.c_str()).x - cyui::dp(18),
                                        frame.bounds.min.y + cyui::dp(6)}, b_label);
                    if (frame.hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
                } else {
                    const bool show_b = state.blink_paused ? state.blink_shows_b_ :
                        std::fmod(ImGui::GetTime(), 1.2) >= 0.6;
                    if (state.blink_paused && frame.hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                        state.blink_shows_b_ = !state.blink_shows_b_;
                    if (show_b) draw_b(origin, frame.bounds);
                    else draw_a(origin, frame.bounds);
                    corner_label(draw, {frame.bounds.min.x + cyui::dp(6), frame.bounds.min.y + cyui::dp(6)},
                                 show_b ? "B · " + b_name : "A · " + image_name);
                }
            } else {
                if (!standalone) {
                    checkerboard(draw, box, frame.bounds);
                    if (image.texture.texture) draw.AddImage(image.texture.texture, box.low, box.high,
                                                            image.texture.uvMin, image.texture.uvMax);
                    else cyui::centredText(&draw, frame.bounds.min, frame.bounds.max, cyui::palette().textDim,
                                            text("Preview unavailable").c_str());
                }
                if (using_layer && state.has_range_) {
                    const auto layer = standalone ? area : overlay_area;
                    const auto layer_box = screen_box(view, origin, layer);
                    draw_cells(draw, layer_box, frame.bounds, grid, [&](std::size_t x, std::size_t y) {
                        return map_colour(input.layer.map->values[y * grid.width + x], state.range_,
                                          input.layer.categorical, overlay, opacity);
                    }, 3500, view.zoom * tile_side);
                }

                if (!standalone && !showing_reference && state.annotations_visible) {
                    draw_findings(draw, view, origin, original, input.findings, input.finding);
                    const auto* vision = input.vision;
                    if (vision && vision->width == original.width && vision->height == original.height &&
                        (!input.image.pixels || vision->frame == input.image.pixels->frame)) {
                        const ImageMask* mask = nullptr;
                        if (input.annotation < vision->annotations.size()) {
                            const auto& selected_annotation = vision->annotations[input.annotation];
                            if (selected_annotation.mask && selected_annotation.mask->width == original.width &&
                                selected_annotation.mask->height == original.height) mask = &*selected_annotation.mask;
                        }
                        if (state.mask_ != mask || state.mask_revision_ != input.vision_revision) {
                            state.mask_ = mask;
                            state.mask_revision_ = input.vision_revision;
                            state.mask_width_ = std::min<std::size_t>(96, original.width);
                            state.mask_height_ = std::min<std::size_t>(96, original.height);
                            state.mask_preview_ = mask ? mask_preview(*mask, {state.mask_width_, state.mask_height_}) :
                                                         std::vector<std::uint8_t>{};
                        }
                        if (!state.mask_preview_.empty()) {
                            draw_cells(draw, box, frame.bounds, {state.mask_width_, state.mask_height_},
                                [&](std::size_t x, std::size_t y) {
                                    return state.mask_preview_[y * state.mask_width_ + x] ?
                                        cyui::alpha(cyui::palette().info, 0.32f) : 0;
                                }, 1800);
                        }
                        draw_annotations(draw, view, origin, original, *vision, input.annotation);
                    }
                }
            }

            if (frame.hovered) {
                const auto position = view.world(ImGui::GetIO().MousePos, hover_origin);
                if (!standalone && contains(area, position)) {
                    hit.image_pixel = ImagePoint{std::floor(position.x), std::floor(position.y)};
                    if (ImGui::GetIO().KeyAlt) pixel_tooltip(image.pixels, *hit.image_pixel);
                }
                if (using_layer) {
                    const auto domain_rect = standalone ? area : overlay_area;
                    if (contains(domain_rect, position)) {
                        const auto locate = [&](double offset, std::size_t length, std::size_t cells) {
                            return std::min(cells - 1, static_cast<std::size_t>(
                                tile_side ? offset / tile_side : offset / length * cells));
                        };
                        const auto x = locate(position.x - domain_rect.x, domain_rect.width, grid.width);
                        const auto y = locate(position.y - domain_rect.y, domain_rect.height, grid.height);
                        hit.map_cell = ImagePoint{static_cast<double>(x), static_cast<double>(y)};
                        const auto value = input.layer.map->values[y * grid.width + x];
                        if (std::isfinite(value)) hit.map_value = value;
                    }
                }
                hit.clicked = (hit.image_pixel || hit.map_cell) && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
                              !state.canvas_.panning;
            }
        }

        // Status strip: position and samples on the left, size and zoom on the right.
        char zoom[96]{};
        std::snprintf(zoom, sizeof zoom, "%zu x %zu   %s %.0f%%", size_px.width, size_px.height,
                      text("Zoom").c_str(), state.canvas_.view.zoom * 100);
        if (hit.image_pixel) {
            const auto values = pixel_values(image.pixels, *hit.image_pixel);
            cyui::textMono("%.0f, %.0f%s%s", hit.image_pixel->x, hit.image_pixel->y, values.empty() ? "" : "   ",
                           values.c_str());
        } else if (showing_reference && !image.name.empty()) {
            cyui::textDim("%s  %s", reference_name.c_str(), std::string(image.name).c_str());
        } else if (comparing && state.compare_style == CompareStyle::curtain) {
            cyui::textFaint("%s", text("Drag across the image to move the curtain.").c_str());
        } else if (comparing && state.compare_style == CompareStyle::blink && state.blink_paused) {
            cyui::textFaint("%s", text("Click the image to switch between A and B.").c_str());
        } else {
            cyui::textFaint("%s", text("Wheel: zoom   Middle drag: pan   Double click: fit").c_str());
        }
        right_text(zoom);
        if (using_layer) {
            if (input.layer.categorical) {
                cyui::textDim("%s  %zu x %zu", text("Labels").c_str(), grid.width, grid.height);
            } else if (state.has_range_) {
                char low[32]{}, high[32]{};
                std::snprintf(low, sizeof low, "%.4g", state.range_[0]);
                std::snprintf(high, sizeof high, "%.4g", state.range_[1]);
                cyui::textDim("%s", low);
                ImGui::SameLine();
                colour_bar(state.range_, std::min(cyui::dp(140), std::max(cyui::dp(40), ImGui::GetContentRegionAvail().x * 0.3f)));
                ImGui::SameLine();
                cyui::textDim("%s", high);
            } else {
                cyui::textDim("%s", text("No numeric values").c_str());
            }
            char cell[128]{};
            if (hit.map_cell && hit.map_value) {
                std::snprintf(cell, sizeof cell, "%s %.0f, %.0f = %.6g", text("Cell").c_str(),
                              hit.map_cell->x, hit.map_cell->y, *hit.map_value);
            } else if (hit.map_cell) {
                std::snprintf(cell, sizeof cell, "%s %.0f, %.0f", text("Cell").c_str(), hit.map_cell->x, hit.map_cell->y);
            } else {
                std::snprintf(cell, sizeof cell, "%s %zu x %zu", text("Map").c_str(), grid.width, grid.height);
            }
            right_text(cell);
        }
    }
    ImGui::EndChild();
    return hit;
}

} // namespace cyimagelab::ui
