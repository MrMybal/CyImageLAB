#include <cyimagelab/tools.hpp>

#include "detail.hpp"
#include "temp.hpp"

#include <json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <sstream>
#include <utility>

namespace cyimagelab {
namespace {

using Json = nlohmann::json;

std::string suffix(const Image& image) {
    switch (image.format()) {
    case ImageFormat::jpeg: return "jpg";
    case ImageFormat::jpeg2000: return "jp2";
    case ImageFormat::jpegxl: return "jxl";
    case ImageFormat::openexr: return "exr";
    case ImageFormat::camera_raw:
    case ImageFormat::tiff:
    case ImageFormat::other:
    case ImageFormat::unknown: {
        const auto dot = image.name().find_last_of('.');
        auto extension = dot == std::string::npos ? std::string{} : image.name().substr(dot + 1);
        if (extension.size() <= 8) {
            std::ranges::transform(extension, extension.begin(), [](char c) {
                return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
            });
            constexpr std::array hints{"tif", "tiff", "dng", "arw", "cr2", "cr3", "nef", "raf", "rw2",
                                       "orf", "srw", "pef", "tga", "pcx", "xpm", "xbm", "j2k", "fits",
                                       "xcf", "icns", "dds", "qoi", "mng", "sgi", "dpx", "pic"};
            if (std::ranges::find(hints, extension) != hints.end()) return extension;
        }
        return image.format() == ImageFormat::tiff ? "tiff" : "img";
    }
    default: return std::string(format_name(image.format()));
    }
}

// The ImageMagick coder for an input whose format was identified from its bytes. Script-capable or
// referencing formats (SVG, MVG, MSL, text) and unidentified content get no coder, so ImageMagick never
// guesses one and cannot be steered into reading other local files.
std::string magick_coder(const Image& image) {
    switch (image.format()) {
    case ImageFormat::jpeg: return "JPEG";
    case ImageFormat::png: return "PNG";
    case ImageFormat::gif: return "GIF";
    case ImageFormat::bmp: return "BMP";
    case ImageFormat::tiff: return "TIFF";
    case ImageFormat::webp: return "WEBP";
    case ImageFormat::avif: return "AVIF";
    case ImageFormat::heif: return "HEIC";
    case ImageFormat::jpeg2000: return "JP2";
    case ImageFormat::jpegxl: return "JXL";
    case ImageFormat::openexr: return "EXR";
    case ImageFormat::hdr: return "HDR";
    case ImageFormat::psd: return "PSD";
    case ImageFormat::ico: return "ICO";
    case ImageFormat::dds: return "DDS";
    case ImageFormat::pnm: return "PNM";
    case ImageFormat::tga: return "TGA";
    case ImageFormat::camera_raw:
    case ImageFormat::other:
    case ImageFormat::unknown: {
        // Camera raw and plain raster coders chosen from the file name; none of them reads other files.
        constexpr std::array<std::string_view, 30> raster{"dng", "cr2", "cr3", "crw", "nef", "nrw", "arw",
            "srf", "sr2", "raf", "rw2", "orf", "pef", "srw", "erf", "kdc", "mrw", "3fr", "pcx", "j2k",
            "fits", "xcf", "icns", "qoi", "mng", "sgi", "dpx", "pic", "xbm", "tga"};
        auto extension = suffix(image);
        if (std::ranges::find(raster, extension) == raster.end()) return {};
        std::ranges::transform(extension, extension.begin(), [](char c) {
            return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        });
        return extension;
    }
    default: return {};
    }
}

std::filesystem::path snapshot(detail::TempDirectory& scratch, const Image& image) {
    auto path = scratch.path("image." + suffix(image));
    detail::write_file(path, image.bytes());
    return path;
}

class Tool {
protected:
    Tool(std::filesystem::path executable, ProcessRunner runner) :
        executable_(std::move(executable)), runner_(std::move(runner)) {
        if (executable_.empty() || !runner_) throw Error(ErrorCode::invalid_argument, "A tool and process runner are required.");
        executable_ = std::filesystem::absolute(executable_);
    }

    ProcessResult run(std::vector<std::filesystem::path> arguments,
                      std::span<const std::uint8_t> input = {},
                      std::size_t max_output = 16 * 1024 * 1024) const {
        ProcessRequest request{executable_, std::move(arguments), input};
        request.max_output_bytes = max_output;
        auto result = runner_(request);
        if (result.output.size() > max_output) throw Error(ErrorCode::limit, "Image tool output exceeds its byte limit.");
        return result;
    }

    static void require_success(const ProcessResult& result) {
        if (result.exit_code != 0) {
            throw Error(ErrorCode::io, "Image tool returned exit code " + std::to_string(result.exit_code) +
                        ". " + result.diagnostic);
        }
    }

private:
    std::filesystem::path executable_;
    ProcessRunner runner_;
};

class ExifTool final : public Analyzer, private Tool {
public:
    ExifTool(std::filesystem::path file, ProcessRunner runner) : Tool(std::move(file), std::move(runner)) {}
    std::string_view id() const noexcept override { return "exiftool"; }
    Task task() const noexcept override { return Task::metadata; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        const auto response = run({"-config", "", "-j", "-G1:4", "-a", "-s", "-n", "-"}, context.image.bytes());
        const auto data = Json::parse(response.output, nullptr, false);
        if (!data.is_array() || data.empty() || !data.front().is_object()) {
            require_success(response);
            throw Error(ErrorCode::malformed, "ExifTool returned an invalid JSON response.");
        }
        AnalysisResult result;
        result.diagnostic = response.diagnostic;
        if (response.exit_code != 0) result.status = Status::inconclusive;
        for (const auto& [name, value] : data.front().items()) {
            if (name == "SourceFile") continue;
            result.fields.push_back({name, value.is_string() ? value.get<std::string>() : value.dump(), {}});
        }
        return result;
    }
};

class C2paTool final : public Analyzer, private Tool {
public:
    C2paTool(std::filesystem::path file, ProcessRunner runner, std::filesystem::path trust_list)
        : Tool(std::move(file), std::move(runner)), trust_list_(std::move(trust_list)) {
        if (!trust_list_.empty()) trust_list_ = std::filesystem::absolute(trust_list_);
    }

    std::string_view id() const noexcept override { return "c2patool"; }
    Task task() const noexcept override { return Task::provenance; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        detail::TempDirectory scratch;
        const auto source = snapshot(scratch, context.image);
        const auto settings = scratch.path("settings.json");
        const std::string json =
            R"({"core":{"allowed_network_hosts":[],"decode_identity_assertions":false},"verify":{"remote_manifest_fetch":false,"ocsp_fetch":false,"verify_after_reading":true}})";
        detail::write_file(settings, {reinterpret_cast<const std::uint8_t*>(json.data()), json.size()});
        std::vector<std::filesystem::path> arguments{source, "--settings", settings};
        if (!trust_list_.empty()) {
            arguments.emplace_back("trust");
            arguments.emplace_back("--trust_anchors");
            arguments.push_back(trust_list_);
        }
        const auto response = run(std::move(arguments));
        const auto data = Json::parse(response.output, nullptr, false);
        AnalysisResult result;
        const std::string text(response.output.begin(), response.output.end());
        const auto message = response.diagnostic + text;
        if (!data.is_object()) {
            if (message.find("No claim found") != std::string::npos ||
                message.find("no manifest") != std::string::npos ||
                message.find("No manifest") != std::string::npos ||
                message.find("JumbfNotFound") != std::string::npos) {
                result.status = Status::inconclusive;
                result.diagnostic = "No embedded C2PA manifest was reported.";
                result.fields.push_back({"manifest.presence", "absent", {}});
                return result;
            }
            if (message.find("Unsupported") != std::string::npos ||
                message.find("not supported") != std::string::npos) {
                throw Error(ErrorCode::unsupported, "This format is unavailable in c2patool.");
            }
            require_success(response);
            throw Error(ErrorCode::malformed, "c2patool returned an invalid JSON response.");
        }
        result.diagnostic = response.diagnostic;
        result.fields.push_back({"manifest.report", data.dump(), {}});
        for (std::string_view key : {"active_manifest", "validation_state", "validation_status"}) {
            if (const auto value = data.find(key); value != data.end()) {
                result.fields.push_back({std::string(key), value->is_string() ? value->get<std::string>() : value->dump(), {}});
            }
        }
        const auto manifest_id = data.find("active_manifest");
        const auto manifests = data.find("manifests");
        if (manifest_id != data.end() && manifest_id->is_string() && manifests != data.end() && manifests->is_object()) {
            const auto active = manifests->find(manifest_id->get_ref<const std::string&>());
            if (active != manifests->end() && active->is_object()) {
                const auto signature = active->find("signature_info");
                if (signature != active->end() && signature->is_object()) {
                    const auto issuer = signature->find("issuer");
                    if (issuer != signature->end() && issuer->is_string()) {
                        result.fields.push_back({"manifest.issuer", issuer->get<std::string>(), {}});
                    }
                }
                const auto assertions = active->find("assertions");
                if (assertions != active->end() && assertions->is_array()) {
                    for (const auto& assertion : *assertions) add_declared_actions(result, assertion);
                }
            }
        }
        if (response.exit_code != 0 || data.value("active_manifest", Json()).is_null()) {
            result.status = Status::inconclusive;
        }
        return result;
    }

private:
    static void add_declared_actions(AnalysisResult& result, const Json& assertion) {
        if (!assertion.is_object()) return;
        const auto label = assertion.find("label");
        const auto data = assertion.find("data");
        if (label == assertion.end() || !label->is_string() ||
            !label->get_ref<const std::string&>().starts_with("c2pa.actions") ||
            data == assertion.end() || !data->is_object()) return;
        const auto actions = data->find("actions");
        if (actions == data->end() || !actions->is_array()) return;
        for (const auto& action : *actions) {
            if (!action.is_object()) continue;
            const auto source = action.find("digitalSourceType");
            if (source != action.end() && source->is_string()) {
                result.fields.push_back({"manifest.declared_source_type", source->get<std::string>(), {}});
            }
            const auto type = action.find("action");
            if (type != action.end() && type->is_string()) {
                const auto& name = type->get_ref<const std::string&>();
                result.fields.push_back({"manifest.declared_action", name, {}});
                if (source != action.end() && source->is_string() &&
                    (name == "c2pa.created" || name == "c2pa.edited" || name == "c2pa.placed")) {
                    result.fields.push_back({"manifest.source." + name, source->get<std::string>(), {}});
                }
            }
        }
    }

    std::filesystem::path trust_list_;
};

bool parse_number(std::string_view text, auto& value) {
    if (text.empty()) return false;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}

std::array<std::string_view, 12> tsv_columns(std::string_view line) {
    std::array<std::string_view, 12> result{};
    for (auto& column : result) {
        const auto end = line.find('\t');
        column = line.substr(0, end);
        if (end == std::string_view::npos) break;
        line.remove_prefix(end + 1);
    }
    return result;
}

class TesseractTool final : public Analyzer, private Tool {
public:
    TesseractTool(std::filesystem::path file, ProcessRunner runner, std::string languages,
                  std::filesystem::path data_directory)
        : Tool(std::move(file), std::move(runner)), languages_(std::move(languages)),
          data_directory_(std::move(data_directory)) {
        if (languages_.empty() || languages_.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+") !=
            std::string::npos) throw Error(ErrorCode::invalid_argument, "Invalid Tesseract language list.");
        if (!data_directory_.empty()) data_directory_ = std::filesystem::absolute(data_directory_);
    }

    std::string_view id() const noexcept override { return "tesseract"; }
    Task task() const noexcept override { return Task::ocr; }
    bool needs_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        const auto& pixels = *context.pixels;
        const auto header = "P5\n" + std::to_string(pixels.width) + " " + std::to_string(pixels.height) + "\n255\n";
        const auto gray = detail::grayscale8(pixels);
        std::vector<std::uint8_t> pgm(header.begin(), header.end());
        pgm.insert(pgm.end(), gray.begin(), gray.end());
        std::vector<std::filesystem::path> arguments{"stdin", "stdout", "-l", languages_};
        if (!data_directory_.empty()) {
            arguments.emplace_back("--tessdata-dir");
            arguments.push_back(data_directory_);
        }
        arguments.emplace_back("tsv");
        const auto response = run(std::move(arguments), pgm);
        require_success(response);
        std::istringstream rows(std::string(response.output.begin(), response.output.end()));
        std::string line;
        std::getline(rows, line);
        if (!line.starts_with("level\tpage_num")) throw Error(ErrorCode::malformed, "Unexpected Tesseract TSV header.");
        AnalysisResult result;
        result.diagnostic = response.diagnostic;
        while (std::getline(rows, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto cols = tsv_columns(line);
            Region box;
            double confidence = 0;
            if (cols[0] != "5" || cols[11].empty() || !parse_number(cols[6], box.x) ||
                !parse_number(cols[7], box.y) || !parse_number(cols[8], box.width) ||
                !parse_number(cols[9], box.height) || !parse_number(cols[10], confidence)) continue;
            result.findings.push_back({"ocr-word", std::string(cols[11]), box, {}, confidence});
        }
        return result;
    }

private:
    std::string languages_;
    std::filesystem::path data_directory_;
};

class ImageMagickDecoder final : public Decoder, private Tool {
public:
    ImageMagickDecoder(std::filesystem::path file, ProcessRunner runner) : Tool(std::move(file), std::move(runner)) {}
    std::string_view id() const noexcept override { return "imagemagick"; }

    std::vector<std::string> formats() const override {
        const auto response = run({"-list", "format"});
        require_success(response);
        std::istringstream lines(std::string(response.output.begin(), response.output.end()));
        std::vector<std::string> formats;
        std::string row;
        while (std::getline(lines, row)) {
            std::istringstream columns(row);
            std::string label, mode;
            if (!(columns >> label >> mode)) continue;
            const auto is_mode = [](std::string_view value) {
                return value.size() == 3 && (value[0] == 'r' || value[0] == '-') &&
                       (value[1] == 'w' || value[1] == '-') && (value[2] == '+' || value[2] == '-');
            };
            if (!is_mode(mode) && !(columns >> mode)) continue;
            if (!is_mode(mode) || mode[0] != 'r') continue;
            if (label.ends_with('*')) label.pop_back();
            std::ranges::transform(label, label.begin(), [](char c) {
                return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
            });
            formats.push_back(std::move(label));
        }
        return formats;
    }

    std::optional<Pixels> decode(const Image& image, const DecodeOptions& options) const override {
        const auto coder = magick_coder(image);
        if (coder.empty()) return std::nullopt;
        detail::TempDirectory scratch;
        std::filesystem::path source(coder + ":");
        source += snapshot(scratch, image).native();
        source += "[" + std::to_string(options.frame) + "]";
        const auto max_samples = std::min(options.limits.max_samples, std::size_t{256 * 1024 * 1024});
        const auto max_output = max_samples * 3 + 1024 * 1024;
        const auto memory = std::to_string(std::max(std::size_t{1024 * 1024}, max_samples * 8));
        auto response = run({"-limit", "memory", memory, "-limit", "map", "0", "-limit", "disk", "0",
                             source, "+repage", "-define", "png:exclude-chunks=all", "PNG64:-"}, {}, max_output);
        if (response.exit_code != 0) {
            if (response.diagnostic.find("resource limit") != std::string::npos ||
                response.diagnostic.find("cache resources exhausted") != std::string::npos) {
                throw Error(ErrorCode::limit, response.diagnostic);
            }
            if (response.diagnostic.find("no decode delegate") != std::string::npos ||
                response.diagnostic.find("image index") != std::string::npos ||
                response.diagnostic.find("does not contain an image") != std::string::npos) return std::nullopt;
            require_success(response);
        }
        auto limits = options.limits;
        limits.max_file_bytes = max_output;
        const Image converted(std::move(response.output), "decoded.png", limits);
        if (converted.format() != ImageFormat::png) {
            throw Error(ErrorCode::malformed, "ImageMagick did not produce PNG pixels.");
        }
        auto pixels = detail::make_stb_decoder()->decode(converted, DecodeOptions{limits, 0});
        if (pixels) pixels->format = image.format() == ImageFormat::unknown ? suffix(image) : format_name(image.format());
        return pixels;
    }
};

} // namespace

std::shared_ptr<const Analyzer> make_exiftool_analyzer(std::filesystem::path executable, ProcessRunner runner) {
    return std::make_shared<ExifTool>(std::move(executable), std::move(runner));
}

std::shared_ptr<const Analyzer> make_c2pa_analyzer(std::filesystem::path executable, ProcessRunner runner,
                                                 std::filesystem::path trust_list) {
    return std::make_shared<C2paTool>(std::move(executable), std::move(runner), std::move(trust_list));
}

std::shared_ptr<const Analyzer> make_tesseract_analyzer(std::filesystem::path executable, ProcessRunner runner,
                                                      std::string languages, std::filesystem::path data_directory) {
    return std::make_shared<TesseractTool>(std::move(executable), std::move(runner), std::move(languages),
                                         std::move(data_directory));
}

std::shared_ptr<const Decoder> make_imagemagick_decoder(std::filesystem::path executable, ProcessRunner runner) {
    return std::make_shared<ImageMagickDecoder>(std::move(executable), std::move(runner));
}

} // namespace cyimagelab
