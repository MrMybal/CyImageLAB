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

    const ViewMode available_modes[]{ViewMode::original, ViewMode::map, ViewMode::overlay, ViewMode::reference};
    const char* captions[]{"Image", "Map", "Overlay", "Reference"};
    const bool enabled[]{original.width != 0, grid.width != 0, can_overlay, reference.width != 0};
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
        std::array<ViewMode, 4> modes{};
        std::array<std::string, 4> names{};
        std::array<const char*, 4> labels{};
        int count = 0, selected = -1;
        for (std::size_t i = 0; i < std::size(enabled); ++i) {
            if (!enabled[i]) continue;
            if (state.mode == available_modes[i]) selected = count;
            modes[count] = available_modes[i];
            names[count] = text(captions[i]);
            labels[count] = names[count].c_str();
            ++count;
        }
        if (selected < 0) selected = 0;

        // Toolbar: view mode, zoom, annotations, opacity.
        const auto toolbar_width = ImGui::GetContentRegionAvail().x;
        const auto overlay_now = modes[selected] == ViewMode::overlay;
        const auto controls = cyui::dp(overlay_now ? 330.0f : 190.0f);
        if (toolbar_width - controls > cyui::dp(250)) {
            cyui::segmented("##view-mode", labels.data(), count, &selected,
                            std::min(cyui::dp(84.0f) * count, toolbar_width - controls));
        } else {
            cyui::combo("##view-mode", &selected, labels.data(), count,
                        std::max(cyui::dp(90), std::min(cyui::dp(150), toolbar_width - controls)));
        }
        if (ImGui::IsItemHovered()) cyui::tooltip(text("Image, analysis map, map over the image, or reference").c_str());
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
        const bool has_marks = input.vision || (input.finding && input.finding->region);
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
        const auto using_layer = standalone || overlay;
        const auto size_px = standalone ? grid : showing_reference ? reference : original;
        const auto& image = showing_reference ? input.reference : input.image;
        const auto revision = standalone ? input.layer.revision : image.revision;
        const auto previous_domain = state.previous_mode_ == ViewMode::reference || state.previous_mode_ == ViewMode::map ?
            state.previous_mode_ : ViewMode::original;
        const auto domain = showing_reference || standalone ? state.mode : ViewMode::original;
        if (previous_domain != domain || state.width_ != size_px.width || state.height_ != size_px.height ||
            revision != state.source_revision_) state.fit();
        state.previous_mode_ = state.mode;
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
        const auto tile_side = overlay && aligned ? tiles : 0;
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
            if (frame.hovered) {
                if (viewer_shortcut(ImGuiKey_F)) state.fit();
                if (viewer_shortcut(ImGuiKey_1) || viewer_shortcut(ImGuiKey_Keypad1)) state.actual_size();
                if (viewer_shortcut(ImGuiKey_Equal) || viewer_shortcut(ImGuiKey_KeypadAdd)) state.zoom_by(1.25);
                if (viewer_shortcut(ImGuiKey_Minus) || viewer_shortcut(ImGuiKey_KeypadSubtract)) state.zoom_by(1 / 1.25);
            }
            if (state.fit_pending_ || (frame.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) {
                view.fit({0, 0}, {static_cast<double>(size_px.width), static_cast<double>(size_px.height)},
                         frame.bounds.size(), cyui::dp(14));
                state.fit_pending_ = false;
                state.zoom_target_ = state.zoom_factor_ = 0;
            }
            if (state.zoom_target_ > 0 || state.zoom_factor_ > 0) {
                const auto target = state.zoom_target_ > 0 ? state.zoom_target_ : view.zoom * state.zoom_factor_;
                const ImVec2 centre{(frame.bounds.min.x + frame.bounds.max.x) * 0.5f,
                                    (frame.bounds.min.y + frame.bounds.max.y) * 0.5f};
                view.zoomAt(centre, std::clamp(target, static_cast<double>(min_zoom), static_cast<double>(max_zoom)),
                            frame.bounds.min);
                state.zoom_target_ = state.zoom_factor_ = 0;
            }
            auto& draw = *ImGui::GetWindowDrawList();
            const auto origin = frame.bounds.min;
            const auto area = image_rectangle(size_px);
            const auto box = screen_box(view, origin, area);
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
                if (input.finding && input.finding->region) {
                    outline(draw, view, origin, *input.finding->region, original, cyui::palette().warning, true);
                }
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

            if (frame.hovered) {
                const auto position = view.world(ImGui::GetIO().MousePos, origin);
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
            cyui::textDim("%s  %s", text("Reference").c_str(), std::string(image.name).c_str());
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
