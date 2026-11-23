#include "filters.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <thread>

namespace cyimagelab::app {
namespace {

constexpr FilterParameter parameter(const char* name, float minimum, float maximum, float initial,
                                    const char* format = "%.2f", const char* help = nullptr) {
    return {name, minimum, maximum, initial, format, help};
}

constexpr std::array catalog{
    FilterInfo{FilterKind::levels, "Levels", "Set the black point, white point and midtones.",
        "Raising the black point or lowering the white point stretches the remaining range. Shadows and highlights reveal detail that a flat display hides.",
        {parameter("Black point", 0, 1, 0), parameter("White point", 0, 1, 1), parameter("Gamma", 0.1f, 5, 1, "%.2f", "Above 1 brightens the midtones.")}, 3},
    FilterInfo{FilterKind::tone, "Brightness and contrast", "Adjust brightness, contrast and color saturation.",
        "Strong contrast separates close tones. It also amplifies compression noise, so compare with the original.",
        {parameter("Brightness", -1, 1, 0), parameter("Contrast", -1, 1, 0), parameter("Saturation", 0, 3, 1)}, 3},
    FilterInfo{FilterKind::invert, "Invert", "Replace each value by its complement.",
        "Inverted tones can make faint dark structures easier to see.", {}, 0},
    FilterInfo{FilterKind::equalize, "Histogram equalization", "Spread the luminance over the full range, globally or by region (CLAHE).",
        "Equalization reveals texture in flat areas. Adaptive mode works by tile, so compare neighboring regions of similar content only.",
        {parameter("Tiles", 2, 16, 8, "%.0f", "Number of regions per side in adaptive mode."),
         parameter("Clip limit", 1, 10, 3, "%.1f", "Lower values limit noise amplification in adaptive mode.")}, 2,
        "Mode", {"Global", "Adaptive (CLAHE)"}, 2},
    FilterInfo{FilterKind::channel, "Channel isolation", "Show a single channel of an RGB, YCbCr, HSV or Lab decomposition.",
        "Edits often survive in one channel only: chroma channels show color retouching, and alpha shows hidden transparency.",
        {}, 0, "Channel",
        {"Red", "Green", "Blue", "Alpha", "Luma (Y)", "Blue chroma (Cb)", "Red chroma (Cr)", "Hue", "Saturation", "Value",
         "Lightness (L*)", "Green–red (a*)", "Blue–yellow (b*)"}, 13, "Stretch contrast", true},
    FilterInfo{FilterKind::edges, "Edge detection", "Highlight luminance edges with a derivative operator.",
        "Pasted objects can show edges that are sharper, softer or doubled compared with the rest of the scene.",
        {parameter("Gain", 0.5f, 20, 4, "%.1f")}, 1, "Operator", {"Sobel", "Scharr", "Prewitt", "Laplacian"}, 4},
    FilterInfo{FilterKind::gradient, "Luminance gradient", "Color each pixel by the direction and strength of the luminance change.",
        "Red and green encode the horizontal and vertical direction, blue the strength. Light from one source gives a consistent pattern across the scene.",
        {parameter("Gain", 0.5f, 20, 4, "%.1f")}, 1},
    FilterInfo{FilterKind::blur, "Gaussian blur", "Smooth the image with a Gaussian kernel.",
        "Blurring removes fine noise. Combined with Sharpen or Noise it isolates a frequency band.",
        {parameter("Radius", 0.3f, 20, 2, "%.1f px")}, 1},
    FilterInfo{FilterKind::median, "Median filter", "Replace each value by the median of its neighborhood.",
        "The median removes isolated noise while keeping edges.",
        {parameter("Radius", 1, 10, 2, "%.0f px")}, 1},
    FilterInfo{FilterKind::noise, "Noise extraction", "Subtract a median-filtered copy and amplify the remainder.",
        "The remainder is the sensor and compression noise. A region with different noise, smoother or coarser, may come from another source or was retouched.",
        {parameter("Radius", 1, 5, 2, "%.0f px"), parameter("Gain", 1, 50, 10, "%.0f")}, 2, nullptr, {}, 0, "Luminance only", false},
    FilterInfo{FilterKind::sharpen, "Sharpen", "Increase local contrast with an unsharp mask.",
        "Sharpening makes fine detail visible. It also creates halos along edges.",
        {parameter("Radius", 0.3f, 10, 1.5f, "%.1f px"), parameter("Amount", 0, 5, 1.5f, "%.1f")}, 2},
    FilterInfo{FilterKind::pca, "Principal components", "Project colors on a principal axis of the image's color distribution.",
        "The first component carries most of the brightness. The others concentrate subtle color differences, where retouched areas often stand out.",
        {parameter("Gain", 0.5f, 10, 2, "%.1f")}, 1, "Component", {"First", "Second", "Third"}, 3, "Absolute value", false},
    FilterInfo{FilterKind::false_colour, "False color", "Map luminance to a color scale.",
        "The eye separates hues better than grays: near-identical levels become distinct colors.",
        {parameter("Minimum", 0, 1, 0), parameter("Maximum", 0, 1, 1)}, 2, "Palette", {"Inferno", "Rainbow", "Heat", "Blue–red"}, 4},
    FilterInfo{FilterKind::posterize, "Posterize", "Reduce each channel to a few levels.",
        "Contours between levels follow smooth gradients. A broken contour can reveal a local edit or a seam.",
        {parameter("Levels", 2, 32, 6, "%.0f")}, 1},
    FilterInfo{FilterKind::threshold, "Threshold", "Turn the luminance into black and white at a chosen level.",
        "A threshold isolates shapes such as text, stamps or a mask.",
        {parameter("Level", 0, 1, 0.5f)}, 1, nullptr, {}, 0, "Invert", false},
};

float luma(const float* p) { return 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]; }

template<class Work>
bool parallel_rows(std::size_t rows, const std::atomic<bool>* cancel, Work&& work) {
    constexpr std::size_t chunk = 8;
    const auto hardware = std::max(1u, std::thread::hardware_concurrency());
    const auto count = std::clamp<std::size_t>(rows / chunk, 1, std::min<std::size_t>(hardware, 16));
    std::atomic<std::size_t> next{0};
    const auto run = [&] {
        for (;;) {
            if (cancel && cancel->load(std::memory_order_relaxed)) return;
            const auto start = next.fetch_add(chunk);
            if (start >= rows) return;
            work(start, std::min(rows, start + chunk));
        }
    };
    {
        std::vector<std::jthread> pool;
        pool.reserve(count - 1);
        for (std::size_t i = 1; i < count; ++i) pool.emplace_back(run);
        run();
    }
    return !(cancel && cancel->load());
}

template<class Pixel>
bool each_pixel(RgbaImage& image, const std::atomic<bool>* cancel, Pixel&& pixel) {
    return parallel_rows(image.height, cancel, [&](std::size_t y0, std::size_t y1) {
        for (auto i = y0 * image.width; i < y1 * image.width; ++i) pixel(&image.rgba[i * 4]);
    });
}

void set_gray(float* p, float value) { p[0] = p[1] = p[2] = value; }

std::vector<float> luma_plane(const RgbaImage& image) {
    std::vector<float> plane(image.width * image.height);
    for (std::size_t i = 0; i < plane.size(); ++i) plane[i] = luma(&image.rgba[i * 4]);
    return plane;
}

// Normalizes a plane between its 0.5th and 99.5th percentiles, which ignores a few extreme values.
void stretch(std::vector<float>& plane) {
    std::vector<float> sample;
    const auto step = std::max<std::size_t>(1, plane.size() / 400000);
    for (std::size_t i = 0; i < plane.size(); i += step) if (std::isfinite(plane[i])) sample.push_back(plane[i]);
    if (sample.empty()) return;
    const auto at = [&](double fraction) {
        const auto index = static_cast<std::size_t>(fraction * (sample.size() - 1));
        std::nth_element(sample.begin(), sample.begin() + static_cast<std::ptrdiff_t>(index), sample.end());
        return sample[index];
    };
    auto low = at(0.005), high = at(0.995);
    if (!(high > low)) {
        const auto [min, max] = std::minmax_element(sample.begin(), sample.end());
        low = *min;
        high = *max;
    }
    const auto range = high > low ? high - low : 1.0f;
    for (auto& value : plane) value = std::clamp((value - low) / range, 0.0f, 1.0f);
}

float srgb_to_linear(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}

std::array<float, 3> lab(const float* p) {
    const auto r = srgb_to_linear(p[0]), g = srgb_to_linear(p[1]), b = srgb_to_linear(p[2]);
    const auto x = (0.4124f * r + 0.3576f * g + 0.1805f * b) / 0.95047f;
    const auto y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    const auto z = (0.0193f * r + 0.1192f * g + 0.9505f * b) / 1.08883f;
    const auto f = [](float t) { return t > 0.008856f ? std::cbrt(t) : 7.787f * t + 16.0f / 116.0f; };
    const auto fx = f(x), fy = f(y), fz = f(z);
    return {116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)};
}

std::array<float, 3> hsv(const float* p) {
    const auto r = std::clamp(p[0], 0.0f, 1.0f), g = std::clamp(p[1], 0.0f, 1.0f), b = std::clamp(p[2], 0.0f, 1.0f);
    const auto high = std::max({r, g, b}), low = std::min({r, g, b}), delta = high - low;
    float hue = 0;
    if (delta > 0) {
        if (high == r) hue = std::fmod((g - b) / delta, 6.0f);
        else if (high == g) hue = (b - r) / delta + 2;
        else hue = (r - g) / delta + 4;
        hue /= 6;
        if (hue < 0) hue += 1;
    }
    return {hue, high > 0 ? delta / high : 0, high};
}

float channel_value(const float* p, int channel) {
    switch (channel) {
    case 0: return p[0];
    case 1: return p[1];
    case 2: return p[2];
    case 3: return p[3];
    case 4: return luma(p);
    case 5: return 0.5f - 0.168736f * p[0] - 0.331264f * p[1] + 0.5f * p[2];
    case 6: return 0.5f + 0.5f * p[0] - 0.418688f * p[1] - 0.081312f * p[2];
    case 7: case 8: case 9: return hsv(p)[static_cast<std::size_t>(channel - 7)];
    case 10: return lab(p)[0] / 100;
    case 11: case 12: return (lab(p)[static_cast<std::size_t>(channel - 10)] + 128) / 255;
    default: return 0;
    }
}

void gaussian(RgbaImage& image, float sigma, const std::atomic<bool>* cancel) {
    const auto radius = static_cast<int>(std::ceil(3 * sigma));
    std::vector<float> kernel(static_cast<std::size_t>(2 * radius + 1));
    float total = 0;
    for (int i = -radius; i <= radius; ++i) total += kernel[static_cast<std::size_t>(i + radius)] = std::exp(-0.5f * i * i / (sigma * sigma));
    for (auto& weight : kernel) weight /= total;
    const auto w = static_cast<int>(image.width), h = static_cast<int>(image.height);
    std::vector<float> horizontal(image.rgba.size());
    if (!parallel_rows(image.height, cancel, [&](std::size_t y0, std::size_t y1) {
        for (auto y = static_cast<int>(y0); y < static_cast<int>(y1); ++y) {
            for (int x = 0; x < w; ++x) {
                float sum[3]{};
                for (int k = -radius; k <= radius; ++k) {
                    const auto* p = &image.rgba[(static_cast<std::size_t>(y) * w + std::clamp(x + k, 0, w - 1)) * 4];
                    const auto weight = kernel[static_cast<std::size_t>(k + radius)];
                    for (int c = 0; c < 3; ++c) sum[c] += p[c] * weight;
                }
                auto* out = &horizontal[(static_cast<std::size_t>(y) * w + x) * 4];
                for (int c = 0; c < 3; ++c) out[c] = sum[c];
            }
        }
    })) return;
    parallel_rows(image.height, cancel, [&](std::size_t y0, std::size_t y1) {
        for (auto y = static_cast<int>(y0); y < static_cast<int>(y1); ++y) {
            for (int x = 0; x < w; ++x) {
                float sum[3]{};
                for (int k = -radius; k <= radius; ++k) {
                    const auto* p = &horizontal[(static_cast<std::size_t>(std::clamp(y + k, 0, h - 1)) * w + x) * 4];
                    const auto weight = kernel[static_cast<std::size_t>(k + radius)];
                    for (int c = 0; c < 3; ++c) sum[c] += p[c] * weight;
                }
                auto* out = &image.rgba[(static_cast<std::size_t>(y) * w + x) * 4];
                for (int c = 0; c < 3; ++c) out[c] = sum[c];
            }
        }
    });
}

// Median of each colour channel over a (2r+1)² window, with clamped borders. Values are quantized to
// 8 bits so that each row slides a 256-bin histogram (Huang's algorithm).
std::vector<float> median_planes(const RgbaImage& image, int radius, int channels, const std::vector<float>* single,
                                 const std::atomic<bool>* cancel) {
    const auto w = static_cast<int>(image.width), h = static_cast<int>(image.height);
    std::vector<float> result(image.width * image.height * static_cast<std::size_t>(channels));
    const auto quantized = [&](int x, int y, int c) {
        const auto index = static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1);
        const auto value = single ? (*single)[index] : image.rgba[index * 4 + static_cast<std::size_t>(c)];
        return static_cast<int>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
    };
    const auto half = (2 * radius + 1) * (2 * radius + 1) / 2;
    parallel_rows(image.height, cancel, [&](std::size_t y0, std::size_t y1) {
        std::array<int, 256> bins{};
        for (auto y = static_cast<int>(y0); y < static_cast<int>(y1); ++y) {
            for (int c = 0; c < channels; ++c) {
                bins.fill(0);
                for (int dy = -radius; dy <= radius; ++dy)
                    for (int dx = -radius; dx <= radius; ++dx) ++bins[static_cast<std::size_t>(quantized(dx, y + dy, c))];
                int median = 0, below = 0;
                while (below + bins[static_cast<std::size_t>(median)] <= half) below += bins[static_cast<std::size_t>(median++)];
                for (int x = 0; x < w; ++x) {
                    if (x > 0) {
                        for (int dy = -radius; dy <= radius; ++dy) {
                            const auto gone = quantized(x - radius - 1, y + dy, c), added = quantized(x + radius, y + dy, c);
                            --bins[static_cast<std::size_t>(gone)];
                            if (gone < median) --below;
                            ++bins[static_cast<std::size_t>(added)];
                            if (added < median) ++below;
                        }
                        while (below > half) below -= bins[static_cast<std::size_t>(--median)];
                        while (below + bins[static_cast<std::size_t>(median)] <= half) below += bins[static_cast<std::size_t>(median++)];
                    }
                    result[(static_cast<std::size_t>(y) * w + x) * channels + c] = median / 255.0f;
                }
            }
        }
    });
    return result;
}

struct Derivative { float x, y; };

template<class Visit>
bool derivatives(RgbaImage& image, int operator_index, const std::atomic<bool>* cancel, Visit&& visit) {
    const auto plane = luma_plane(image);
    const auto w = static_cast<int>(image.width), h = static_cast<int>(image.height);
    const auto at = [&](int x, int y) {
        return plane[static_cast<std::size_t>(std::clamp(y, 0, h - 1)) * w + std::clamp(x, 0, w - 1)];
    };
    const float side = operator_index == 1 ? 3.0f : 1.0f, centre = operator_index == 1 ? 10.0f : operator_index == 2 ? 1.0f : 2.0f;
    const float scale = 1.0f / (2 * (2 * side + centre));
    return parallel_rows(image.height, cancel, [&](std::size_t y0, std::size_t y1) {
        for (auto y = static_cast<int>(y0); y < static_cast<int>(y1); ++y) {
            for (int x = 0; x < w; ++x) {
                Derivative d{};
                if (operator_index == 3) {
                    d.x = std::abs(4 * at(x, y) - at(x - 1, y) - at(x + 1, y) - at(x, y - 1) - at(x, y + 1)) / 4;
                } else {
                    d.x = (side * (at(x + 1, y - 1) - at(x - 1, y - 1)) + centre * (at(x + 1, y) - at(x - 1, y)) +
                           side * (at(x + 1, y + 1) - at(x - 1, y + 1))) * scale;
                    d.y = (side * (at(x - 1, y + 1) - at(x - 1, y - 1)) + centre * (at(x, y + 1) - at(x, y - 1)) +
                           side * (at(x + 1, y + 1) - at(x + 1, y - 1))) * scale;
                }
                visit(&image.rgba[(static_cast<std::size_t>(y) * w + x) * 4], d);
            }
        }
    });
}

void equalize(RgbaImage& image, bool adaptive, int tiles, float clip_limit, const std::atomic<bool>* cancel) {
    const auto plane = luma_plane(image);
    const auto w = image.width, h = image.height;
    const auto tx = adaptive ? std::min<std::size_t>(static_cast<std::size_t>(tiles), w) : 1;
    const auto ty = adaptive ? std::min<std::size_t>(static_cast<std::size_t>(tiles), h) : 1;
    const auto tile_w = (w + tx - 1) / tx, tile_h = (h + ty - 1) / ty;
    const auto bin = [](float v) { return static_cast<std::size_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
    std::vector<std::array<float, 256>> maps(tx * ty);
    for (std::size_t j = 0; j < ty; ++j) {
        for (std::size_t i = 0; i < tx; ++i) {
            std::array<double, 256> counts{};
            std::size_t total = 0;
            for (auto y = j * tile_h; y < std::min(h, (j + 1) * tile_h); ++y)
                for (auto x = i * tile_w; x < std::min(w, (i + 1) * tile_w); ++x, ++total) counts[bin(plane[y * w + x])] += 1;
            if (adaptive && total) {
                const auto ceiling = std::max(1.0, clip_limit * static_cast<double>(total) / 256);
                double excess = 0;
                for (auto& count : counts) if (count > ceiling) { excess += count - ceiling; count = ceiling; }
                for (auto& count : counts) count += excess / 256;
            }
            double running = 0;
            auto& map = maps[j * tx + i];
            for (std::size_t k = 0; k < 256; ++k) {
                running += counts[k];
                map[k] = total ? static_cast<float>(running / static_cast<double>(total)) : k / 255.0f;
            }
        }
    }
    parallel_rows(h, cancel, [&](std::size_t y0, std::size_t y1) {
        for (auto y = y0; y < y1; ++y) {
            const auto fy = std::clamp((y + 0.5) / tile_h - 0.5, 0.0, static_cast<double>(ty - 1));
            const auto j0 = static_cast<std::size_t>(fy), j1 = std::min(ty - 1, j0 + 1);
            const auto wy = static_cast<float>(fy - j0);
            for (std::size_t x = 0; x < w; ++x) {
                const auto fx = std::clamp((x + 0.5) / tile_w - 0.5, 0.0, static_cast<double>(tx - 1));
                const auto i0 = static_cast<std::size_t>(fx), i1 = std::min(tx - 1, i0 + 1);
                const auto wx = static_cast<float>(fx - i0);
                const auto k = bin(plane[y * w + x]);
                const auto top = maps[j0 * tx + i0][k] * (1 - wx) + maps[j0 * tx + i1][k] * wx;
                const auto bottom = maps[j1 * tx + i0][k] * (1 - wx) + maps[j1 * tx + i1][k] * wx;
                const auto delta = top * (1 - wy) + bottom * wy - plane[y * w + x];
                auto* p = &image.rgba[(y * w + x) * 4];
                for (int c = 0; c < 3; ++c) p[c] += delta;
            }
        }
    });
}

// Eigenvectors of a symmetric 3x3 matrix by Jacobi rotations, sorted by decreasing eigenvalue.
std::array<std::array<double, 3>, 3> principal_axes(std::array<std::array<double, 3>, 3> a) {
    std::array<std::array<double, 3>, 3> v{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    for (int sweep = 0; sweep < 32; ++sweep) {
        const auto off = a[0][1] * a[0][1] + a[0][2] * a[0][2] + a[1][2] * a[1][2];
        if (off < 1e-30) break;
        for (int p = 0; p < 2; ++p) {
            for (int q = p + 1; q < 3; ++q) {
                if (std::abs(a[p][q]) < 1e-300) continue;
                const auto theta = (a[q][q] - a[p][p]) / (2 * a[p][q]);
                const auto t = (theta >= 0 ? 1 : -1) / (std::abs(theta) + std::sqrt(theta * theta + 1));
                const auto c = 1 / std::sqrt(t * t + 1), s = t * c;
                for (int k = 0; k < 3; ++k) {
                    const auto akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for (int k = 0; k < 3; ++k) {
                    const auto apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for (int k = 0; k < 3; ++k) {
                    const auto vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq;
                    v[k][q] = s * vkp + c * vkq;
                }
            }
        }
    }
    std::array<int, 3> order{0, 1, 2};
    std::ranges::sort(order, [&](int l, int r) { return a[l][l] > a[r][r]; });
    std::array<std::array<double, 3>, 3> axes{};
    for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) axes[i][k] = v[k][order[i]];
    return axes;
}

std::array<float, 3> ramp(int palette, float t) {
    struct Stop { float at, r, g, b; };
    static constexpr std::array<Stop, 6> inferno{{{0, 0, 0, 4}, {0.25f, 87, 16, 110}, {0.5f, 188, 55, 84},
        {0.75f, 249, 142, 9}, {0.9f, 245, 219, 75}, {1, 252, 255, 164}}};
    static constexpr std::array<Stop, 6> rainbow{{{0, 48, 18, 59}, {0.2f, 40, 140, 242}, {0.4f, 40, 230, 160},
        {0.6f, 190, 245, 55}, {0.8f, 250, 150, 30}, {1, 122, 4, 3}}};
    static constexpr std::array<Stop, 6> heat{{{0, 0, 0, 0}, {0.35f, 170, 0, 0}, {0.55f, 230, 60, 0},
        {0.75f, 255, 170, 0}, {0.9f, 255, 235, 120}, {1, 255, 255, 255}}};
    static constexpr std::array<Stop, 6> diverging{{{0, 59, 76, 192}, {0.25f, 141, 176, 254}, {0.5f, 221, 221, 221},
        {0.75f, 244, 154, 123}, {0.9f, 213, 80, 60}, {1, 180, 4, 38}}};
    const auto& stops = palette == 1 ? rainbow : palette == 2 ? heat : palette == 3 ? diverging : inferno;
    t = std::clamp(t, 0.0f, 1.0f);
    std::size_t i = 1;
    while (i + 1 < stops.size() && t > stops[i].at) ++i;
    const auto& a = stops[i - 1];
    const auto& b = stops[i];
    const auto f = b.at > a.at ? (t - a.at) / (b.at - a.at) : 0.0f;
    return {(a.r + (b.r - a.r) * f) / 255, (a.g + (b.g - a.g) * f) / 255, (a.b + (b.b - a.b) * f) / 255};
}

bool apply(RgbaImage& image, const FilterStep& step, const std::atomic<bool>* cancel) {
    const auto& v = step.values;
    switch (step.kind) {
    case FilterKind::levels: {
        const auto low = std::min(v[0], v[1] - 0.001f), range = std::max(0.001f, v[1] - low);
        const auto exponent = 1 / std::max(0.01f, v[2]);
        return each_pixel(image, cancel, [&](float* p) {
            for (int c = 0; c < 3; ++c) p[c] = std::pow(std::clamp((p[c] - low) / range, 0.0f, 1.0f), exponent);
        });
    }
    case FilterKind::tone: {
        const auto factor = std::tan((std::clamp(v[1], -0.99f, 0.99f) + 1) * std::numbers::pi_v<float> / 4);
        return each_pixel(image, cancel, [&](float* p) {
            const auto y = luma(p);
            for (int c = 0; c < 3; ++c) {
                const auto saturated = y + (p[c] - y) * v[2];
                p[c] = (saturated - 0.5f) * factor + 0.5f + v[0];
            }
        });
    }
    case FilterKind::invert:
        return each_pixel(image, cancel, [](float* p) { for (int c = 0; c < 3; ++c) p[c] = 1 - p[c]; });
    case FilterKind::equalize:
        equalize(image, step.option == 1, static_cast<int>(std::lround(v[0])), v[1], cancel);
        return !(cancel && cancel->load());
    case FilterKind::channel: {
        std::vector<float> plane(image.width * image.height);
        for (std::size_t i = 0; i < plane.size(); ++i) plane[i] = channel_value(&image.rgba[i * 4], step.option);
        if (step.flag) stretch(plane);
        for (std::size_t i = 0; i < plane.size(); ++i) set_gray(&image.rgba[i * 4], plane[i]);
        return !(cancel && cancel->load());
    }
    case FilterKind::edges:
        return derivatives(image, step.option, cancel, [&](float* p, Derivative d) {
            set_gray(p, std::sqrt(d.x * d.x + d.y * d.y) * v[0]);
        });
    case FilterKind::gradient:
        return derivatives(image, 0, cancel, [&](float* p, Derivative d) {
            p[0] = 0.5f + d.x * v[0];
            p[1] = 0.5f + d.y * v[0];
            p[2] = std::sqrt(d.x * d.x + d.y * d.y) * v[0];
        });
    case FilterKind::blur:
        gaussian(image, std::max(0.1f, v[0]), cancel);
        return !(cancel && cancel->load());
    case FilterKind::median: {
        const auto median = median_planes(image, std::clamp(static_cast<int>(std::lround(v[0])), 1, 10), 3, nullptr, cancel);
        for (std::size_t i = 0; i < image.width * image.height; ++i)
            for (std::size_t c = 0; c < 3; ++c) image.rgba[i * 4 + c] = median[i * 3 + c];
        return !(cancel && cancel->load());
    }
    case FilterKind::noise: {
        const auto radius = std::clamp(static_cast<int>(std::lround(v[0])), 1, 5);
        if (step.flag) {
            const auto plane = luma_plane(image);
            const auto median = median_planes(image, radius, 1, &plane, cancel);
            for (std::size_t i = 0; i < plane.size(); ++i) set_gray(&image.rgba[i * 4], std::abs(plane[i] - median[i]) * v[1]);
        } else {
            const auto median = median_planes(image, radius, 3, nullptr, cancel);
            for (std::size_t i = 0; i < image.width * image.height; ++i)
                for (std::size_t c = 0; c < 3; ++c)
                    image.rgba[i * 4 + c] = std::abs(image.rgba[i * 4 + c] - median[i * 3 + c]) * v[1];
        }
        return !(cancel && cancel->load());
    }
    case FilterKind::sharpen: {
        auto blurred = image;
        gaussian(blurred, std::max(0.1f, v[0]), cancel);
        for (std::size_t i = 0; i < image.rgba.size(); ++i)
            if (i % 4 != 3) image.rgba[i] += v[1] * (image.rgba[i] - blurred.rgba[i]);
        return !(cancel && cancel->load());
    }
    case FilterKind::pca: {
        const auto count = image.width * image.height;
        std::array<double, 3> mean{};
        for (std::size_t i = 0; i < count; ++i) for (std::size_t c = 0; c < 3; ++c) mean[c] += image.rgba[i * 4 + c];
        for (auto& m : mean) m /= static_cast<double>(std::max<std::size_t>(1, count));
        std::array<std::array<double, 3>, 3> covariance{};
        for (std::size_t i = 0; i < count; ++i) {
            const auto* p = &image.rgba[i * 4];
            const std::array d{p[0] - mean[0], p[1] - mean[1], p[2] - mean[2]};
            for (std::size_t r = 0; r < 3; ++r) for (std::size_t c = 0; c < 3; ++c) covariance[r][c] += d[r] * d[c];
        }
        const auto axis = principal_axes(covariance)[static_cast<std::size_t>(std::clamp(step.option, 0, 2))];
        return each_pixel(image, cancel, [&](float* p) {
            const auto projection = static_cast<float>((p[0] - mean[0]) * axis[0] + (p[1] - mean[1]) * axis[1] + (p[2] - mean[2]) * axis[2]);
            set_gray(p, step.flag ? std::abs(projection) * v[0] * 2 : 0.5f + projection * v[0]);
        });
    }
    case FilterKind::false_colour: {
        const auto range = v[1] > v[0] ? v[1] - v[0] : 0.001f;
        return each_pixel(image, cancel, [&](float* p) {
            const auto colour = ramp(step.option, (luma(p) - v[0]) / range);
            for (std::size_t c = 0; c < 3; ++c) p[c] = colour[c];
        });
    }
    case FilterKind::posterize: {
        const auto levels = std::max(1.0f, std::round(v[0]) - 1);
        return each_pixel(image, cancel, [&](float* p) {
            for (int c = 0; c < 3; ++c) p[c] = std::round(std::clamp(p[c], 0.0f, 1.0f) * levels) / levels;
        });
    }
    case FilterKind::threshold:
        return each_pixel(image, cancel, [&](float* p) { set_gray(p, (luma(p) >= v[0]) != step.flag ? 1.0f : 0.0f); });
    }
    return true;
}

} // namespace

std::span<const FilterInfo> filter_catalog() { return catalog; }

const FilterInfo& filter_info(FilterKind kind) {
    const auto found = std::ranges::find(catalog, kind, &FilterInfo::kind);
    return found == catalog.end() ? catalog.front() : *found;
}

FilterStep make_filter_step(FilterKind kind) {
    const auto& info = filter_info(kind);
    FilterStep step;
    step.kind = kind;
    for (std::size_t i = 0; i < info.parameter_count; ++i) step.values[i] = info.parameters[i].initial;
    step.flag = info.flag_initial;
    if (kind == FilterKind::equalize) step.option = 1;
    if (kind == FilterKind::channel) step.option = 6;
    if (kind == FilterKind::pca) step.option = 1;
    return step;
}

std::vector<FilterPreset> filter_presets() {
    const auto with = [](FilterKind kind, auto change) {
        auto step = make_filter_step(kind);
        change(step);
        return step;
    };
    const auto plain = [](FilterStep&) {};
    return {
        {"Reveal shadows", "Brighten dark areas strongly to show what they contain.",
         {with(FilterKind::levels, [](FilterStep& s) { s.values = {0, 0.35f, 1.6f}; })}},
        {"Reveal highlights", "Darken bright areas to show detail in light zones.",
         {with(FilterKind::levels, [](FilterStep& s) { s.values = {0.6f, 1, 0.7f}; })}},
        {"Local contrast", "Adaptive equalization for texture in flat areas.", {make_filter_step(FilterKind::equalize)}},
        {"Noise analysis", "Isolate the noise and compare its texture across regions.", {make_filter_step(FilterKind::noise)}},
        {"Edges", "Compare the sharpness of object outlines.", {make_filter_step(FilterKind::edges)}},
        {"Luminance gradient", "Check that light direction is consistent.", {make_filter_step(FilterKind::gradient)}},
        {"Color components", "Second principal component, for subtle color differences.", {make_filter_step(FilterKind::pca)}},
        {"Red chroma in false color", "Chroma channel stretched and shown on a color scale.",
         {make_filter_step(FilterKind::channel), with(FilterKind::false_colour, plain)}},
        {"Smooth gradients", "Posterized luminance: contours should follow gradients without breaks.",
         {with(FilterKind::channel, [](FilterStep& s) { s.option = 4; s.flag = false; }),
          with(FilterKind::posterize, [](FilterStep& s) { s.values[0] = 12; })}},
    };
}

RgbaImage to_rgba(const Pixels& pixels, std::size_t max_side) {
    if (!pixels.width || !pixels.height || !pixels.channels ||
        (!pixels.channel_names.empty() && pixels.channels != pixels.channel_names.size()))
        throw Error(ErrorCode::invalid_argument, "Invalid raster for processing.");
    const auto find = [&](std::string_view name) -> std::optional<std::size_t> {
        const auto found = std::ranges::find(pixels.channel_names, name);
        if (found == pixels.channel_names.end()) return {};
        return static_cast<std::size_t>(found - pixels.channel_names.begin());
    };
    auto r = find("R"), g = find("G"), b = find("B"), a = find("A");
    if (pixels.channel_names.empty()) {
        if (pixels.channels >= 3) { r = 0; g = 1; b = 2; }
        if (pixels.channels == 2 || pixels.channels == 4) a = pixels.channels - 1;
    }
    const auto gray = find("Y").value_or(0);
    const std::array colour = r && g && b ? std::array{*r, *g, *b} : std::array{gray, gray, gray};
    const auto scale = max_side && std::max(pixels.width, pixels.height) > max_side ?
        static_cast<double>(max_side) / std::max(pixels.width, pixels.height) : 1.0;
    RgbaImage result;
    result.width = std::max<std::size_t>(1, static_cast<std::size_t>(std::round(pixels.width * scale)));
    result.height = std::max<std::size_t>(1, static_cast<std::size_t>(std::round(pixels.height * scale)));
    result.rgba.resize(result.width * result.height * 4);
    std::visit([&](const auto& samples) {
        using Value = typename std::decay_t<decltype(samples)>::value_type;
        if (samples.size() != pixels.width * pixels.height * pixels.channels)
            throw Error(ErrorCode::malformed, "Sample count does not match the raster.");
        const auto normal = [](Value sample) {
            auto value = static_cast<float>(sample);
            if constexpr (std::is_integral_v<Value>) value /= std::numeric_limits<Value>::max();
            return std::isfinite(value) ? value : 0.0f;
        };
        for (std::size_t y = 0; y < result.height; ++y) {
            const auto sy = std::min(pixels.height - 1, static_cast<std::size_t>((y + 0.5) * pixels.height / result.height));
            for (std::size_t x = 0; x < result.width; ++x) {
                const auto sx = std::min(pixels.width - 1, static_cast<std::size_t>((x + 0.5) * pixels.width / result.width));
                const auto src = (sy * pixels.width + sx) * pixels.channels;
                auto* out = &result.rgba[(y * result.width + x) * 4];
                for (std::size_t c = 0; c < 3; ++c) out[c] = normal(samples[src + colour[c]]);
                out[3] = a ? normal(samples[src + *a]) : 1.0f;
            }
        }
    }, pixels.samples);
    return result;
}

RgbaImage shrink_to(const RgbaImage& image, std::size_t max_pixels) {
    if (image.width * image.height <= max_pixels || !max_pixels) return image;
    const auto scale = std::sqrt(static_cast<double>(max_pixels) / (static_cast<double>(image.width) * image.height));
    RgbaImage result;
    result.width = std::max<std::size_t>(1, static_cast<std::size_t>(image.width * scale));
    result.height = std::max<std::size_t>(1, static_cast<std::size_t>(image.height * scale));
    result.rgba.assign(result.width * result.height * 4, 0);
    for (std::size_t y = 0; y < result.height; ++y) {
        const auto y0 = y * image.height / result.height, y1 = std::max(y0 + 1, (y + 1) * image.height / result.height);
        for (std::size_t x = 0; x < result.width; ++x) {
            const auto x0 = x * image.width / result.width, x1 = std::max(x0 + 1, (x + 1) * image.width / result.width);
            std::array<double, 4> sum{};
            for (auto sy = y0; sy < y1; ++sy)
                for (auto sx = x0; sx < x1; ++sx)
                    for (std::size_t c = 0; c < 4; ++c) sum[c] += image.rgba[(sy * image.width + sx) * 4 + c];
            const auto count = static_cast<double>((y1 - y0) * (x1 - x0));
            for (std::size_t c = 0; c < 4; ++c) result.rgba[(y * result.width + x) * 4 + c] = static_cast<float>(sum[c] / count);
        }
    }
    return result;
}

std::vector<std::uint8_t> to_rgba8(const RgbaImage& image) {
    std::vector<std::uint8_t> bytes(image.rgba.size());
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        const auto value = image.rgba[i];
        bytes[i] = std::isfinite(value) ? static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255)) : 0;
    }
    return bytes;
}

Pixels to_pixels(const RgbaImage& image) {
    Pixels pixels;
    pixels.width = image.width;
    pixels.height = image.height;
    pixels.channels = 4;
    pixels.channel_names = {"R", "G", "B", "A"};
    pixels.samples = to_rgba8(image);
    pixels.decoder = "processing";
    pixels.format = "rgba8";
    return pixels;
}

bool apply_filters(RgbaImage& image, std::span<const FilterStep> steps, const std::atomic<bool>* cancel) {
    if (image.rgba.size() != image.width * image.height * 4) throw Error(ErrorCode::invalid_argument, "Invalid RGBA image.");
    if (!image.width || !image.height) return true;
    for (const auto& step : steps) {
        if (!step.enabled) continue;
        if (!apply(image, step, cancel)) return false;
    }
    return true;
}

Histogram histogram(const RgbaImage& image) {
    Histogram result;
    const auto count = image.width * image.height;
    const auto bin = [](float v) { return static_cast<std::size_t>(std::lround(std::clamp(std::isfinite(v) ? v : 0.0f, 0.0f, 1.0f) * 255)); };
    std::array<double, 4> sums{};
    for (std::size_t i = 0; i < count; ++i) {
        const auto* p = &image.rgba[i * 4];
        const std::array values{p[0], p[1], p[2], luma(p)};
        for (std::size_t c = 0; c < 4; ++c) {
            const auto k = bin(values[c]);
            ++result.bins[c][k];
            sums[c] += static_cast<double>(k) / 255;
        }
        const auto y = bin(values[3]);
        if (y == 0) ++result.clipped_low;
        if (y == 255) ++result.clipped_high;
    }
    for (std::size_t c = 0; c < 4; ++c) result.mean[c] = count ? static_cast<float>(sums[c] / static_cast<double>(count)) : 0;
    return result;
}

} // namespace cyimagelab::app
