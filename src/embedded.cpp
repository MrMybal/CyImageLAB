#include <cyimagelab/embedded.hpp>

#include "detail.hpp"

#include <json.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace cyimagelab {
namespace {

using Json = nlohmann::json;

std::vector<std::uint8_t> base64(std::string_view data, std::size_t limit) {
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (data.empty() || data.size() % 4) throw Error(ErrorCode::malformed, "Invalid embedded preview encoding.");
    const auto padding = data.ends_with("==") ? 2u : data.ends_with("=") ? 1u : 0u;
    const auto size = data.size() / 4 * 3 - padding;
    if (size > limit) throw Error(ErrorCode::limit, "Embedded images exceed the byte limit.");
    std::vector<std::uint8_t> bytes;
    bytes.reserve(size);
    unsigned carry = 0, bits = 0;
    for (const auto c : data.substr(0, data.size() - padding)) {
        const auto code = alphabet.find(c);
        if (code == std::string_view::npos) throw Error(ErrorCode::malformed, "Invalid embedded preview character.");
        carry = (carry << 6) | static_cast<unsigned>(code);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<std::uint8_t>(carry >> bits));
        }
    }
    return bytes;
}

std::string_view kind_name(EmbeddedKind kind) {
    switch (kind) {
    case EmbeddedKind::thumbnail: return "thumbnail";
    case EmbeddedKind::preview: return "preview";
    case EmbeddedKind::auxiliary: return "auxiliary";
    case EmbeddedKind::secondary: return "secondary";
    }
    return "image";
}

using EmbeddedReader = std::function<std::vector<EmbeddedImage>(const Image&, EmbeddedOptions)>;

class EmbeddedAnalyzer final : public Analyzer {
public:
    EmbeddedAnalyzer(std::string id, EmbeddedReader reader, EmbeddedOptions options) :
        id_(std::move(id)), reader_(std::move(reader)), options_(options) {}

    std::string_view id() const noexcept override { return id_; }
    Task task() const noexcept override { return Task::forensic; }

    AnalysisResult analyze(const AnalysisContext& ctx) const override {
        auto options = options_;
        options.limits.max_file_bytes = std::min(options.limits.max_file_bytes, ctx.decode.limits.max_file_bytes);
        options.limits.max_samples = std::min(options.limits.max_samples, ctx.decode.limits.max_samples);
        options.limits.max_pixels = std::min(options.limits.max_pixels, ctx.decode.limits.max_pixels);
        auto entries = reader_(ctx.image, options);
        AnalysisResult result;
        result.fields.push_back({"embedded.count", std::to_string(entries.size()), {}});
        if (entries.empty()) return result;

        const Engine engine;
        const DecodeOptions preview_options{options.limits, 0};
        std::optional<Pixels> fallback;
        if (!ctx.pixels) {
            try { fallback = engine.decode(ctx.image, {options.limits, ctx.decode.frame}); }
            catch (const Error&) { }
        }
        const auto* main = ctx.pixels ? ctx.pixels : fallback ? &*fallback : nullptr;
        for (std::size_t i = 0; i < entries.size(); ++i) {
            auto& item = entries[i];
            const auto pref = "embedded." + std::to_string(i);
            result.fields.push_back({pref + ".id", item.id, {}});
            result.fields.push_back({pref + ".kind", std::string(kind_name(item.kind)), {}});
            result.fields.push_back({pref + ".role", item.role, {}});
            if (!item.diagnostic.empty()) result.fields.push_back({pref + ".decode", item.diagnostic, {}});
            if (item.encoded) {
                result.fields.push_back({pref + ".sha256", item.encoded->digest(), {}});
                if (!item.pixels) {
                    try { item.pixels = engine.decode(*item.encoded, preview_options); }
                    catch (const Error& error) { result.fields.push_back({pref + ".decode", error.what(), {}}); }
                }
            }
            if (!item.pixels) continue;
            result.fields.push_back({pref + ".width", std::to_string(item.pixels->width), {}});
            result.fields.push_back({pref + ".height", std::to_string(item.pixels->height), {}});
            if (!main || (item.kind != EmbeddedKind::thumbnail && item.kind != EmbeddedKind::preview)) continue;
            auto comparison = compare_embedded_preview(*main, *item.pixels);
            result.fields.push_back({pref + ".aspect_ratio_ratio", std::to_string(comparison.aspect_ratio_ratio), {}});
            result.findings.push_back({pref + ".mean_difference", "Mean luminance difference after resizing to a common grid.",
                                       {}, {}, comparison.mean_difference});
            comparison.difference.name = pref + ".difference";
            result.maps.push_back(std::move(comparison.difference));
        }
        return result;
    }

private:
    std::string id_;
    EmbeddedReader reader_;
    EmbeddedOptions options_;
};

} // namespace

std::vector<EmbeddedImage> read_embedded_previews(const Image& image, const std::filesystem::path& exiftool,
                                                 const ProcessRunner& runner, EmbeddedOptions options) {
    if (exiftool.empty() || !runner || !options.max_items || options.max_items > 256 ||
        !options.max_total_bytes || options.max_total_bytes > 256 * 1024 * 1024) {
        throw Error(ErrorCode::invalid_argument, "Invalid embedded image reader settings.");
    }
    if (image.bytes().size() > options.limits.max_file_bytes) throw Error(ErrorCode::limit, "Image exceeds its byte limit.");
    ProcessRequest request{std::filesystem::absolute(exiftool),
                           {"-config", "", "-j", "-b", "-G1:4", "-a", "-s", "-ThumbnailImage",
                            "-PreviewImage", "-JpgFromRaw", "-OtherImage", "-MPImage*", "-"}, image.bytes()};
    request.max_output_bytes = (options.max_total_bytes / 3 + 1) * 4 + 64 * 1024;
    const auto response = runner(request);
    if (response.output.size() > request.max_output_bytes) throw Error(ErrorCode::limit, "Preview tool output is too large.");
    const auto json = Json::parse(response.output, nullptr, false);
    if (response.exit_code || !json.is_array() || json.empty() || !json.front().is_object()) {
        throw Error(ErrorCode::io, "Could not extract previews with ExifTool. " + response.diagnostic);
    }
    auto remaining = options.max_total_bytes;
    std::vector<EmbeddedImage> result;
    for (const auto& [key, value] : json.front().items()) {
        if (!value.is_string()) continue;
        const auto tag = std::string_view(key).substr(key.find_last_of(':') + 1);
        const auto& data = value.get_ref<const std::string&>();
        if (!data.starts_with("base64:")) continue;
        if (result.size() == options.max_items) throw Error(ErrorCode::limit, "Too many embedded images.");
        auto bytes = base64(std::string_view(data).substr(7), remaining);
        remaining -= bytes.size();
        const auto kind = tag == "ThumbnailImage" ? EmbeddedKind::thumbnail :
                          tag.starts_with("MPImage") ? EmbeddedKind::secondary : EmbeddedKind::preview;
        result.push_back({key, kind, std::string(tag), Image(std::move(bytes), key, options.limits), {}, {}});
    }
    return result;
}

PreviewComparison compare_embedded_preview(const Pixels& main, const Pixels& preview) {
    const auto a = detail::luminance(main);
    const auto b = detail::luminance(preview);
    const auto width = std::min({main.width, preview.width, std::size_t{512}});
    const auto height = std::min({main.height, preview.height, std::size_t{512}});
    const auto sample = [](std::span<const float> pixels, const Pixels& p, double u, double v) {
        const auto x = std::clamp(u * p.width - 0.5, 0.0, static_cast<double>(p.width - 1));
        const auto y = std::clamp(v * p.height - 0.5, 0.0, static_cast<double>(p.height - 1));
        const auto x0 = static_cast<std::size_t>(x), y0 = static_cast<std::size_t>(y);
        const auto right = std::min(x0 + 1, p.width - 1), bottom = std::min(y0 + 1, p.height - 1);
        const auto top = std::lerp(pixels[y0 * p.width + x0], pixels[y0 * p.width + right], x - x0);
        const auto lower = std::lerp(pixels[bottom * p.width + x0], pixels[bottom * p.width + right], x - x0);
        return std::lerp(top, lower, y - y0);
    };
    Map map{"embedded-preview-difference", width, height, std::vector<float>(width * height)};
    double sum = 0;
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            const auto u = (static_cast<double>(x) + 0.5) / width, v = (static_cast<double>(y) + 0.5) / height;
            const auto error = std::abs(sample(a, main, u, v) - sample(b, preview, u, v));
            map.values[y * width + x] = static_cast<float>(error);
            sum += error;
        }
    }
    return {std::move(map), sum / (width * height), (static_cast<double>(preview.width) / preview.height) /
                                                    (static_cast<double>(main.width) / main.height)};
}

std::shared_ptr<const Analyzer> make_embedded_previews_analyzer(std::filesystem::path tool, ProcessRunner runner,
                                                                EmbeddedOptions options) {
    return std::make_shared<EmbeddedAnalyzer>("embedded-previews",
        [tool = std::move(tool), runner = std::move(runner)](const Image& image, EmbeddedOptions input) {
            return read_embedded_previews(image, tool, runner, input);
        }, options);
}

std::shared_ptr<const Analyzer> make_heif_images_analyzer(std::filesystem::path runtime, EmbeddedOptions options) {
    return std::make_shared<EmbeddedAnalyzer>("heif-contained-images",
        [runtime = std::move(runtime)](const Image& image, EmbeddedOptions input) {
            return read_heif_images(image, runtime, input);
        }, options);
}

} // namespace cyimagelab
