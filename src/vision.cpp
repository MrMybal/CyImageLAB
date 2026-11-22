#include <cyimagelab/vision.hpp>
#include <cyimagelab/jpeg_forensic.hpp>

#include "detail.hpp"
#include "temp.hpp"

#include <json.hpp>

#include <algorithm>
#include <cmath>
#include <set>

namespace cyimagelab {
namespace {

using Json = nlohmann::json;

std::string_view backend_name(LocalModelBackend backend) {
    switch (backend) {
    case LocalModelBackend::florence2: return "florence2";
    case LocalModelBackend::qwen25vl: return "qwen25vl";
    case LocalModelBackend::sam2: return "sam2";
    case LocalModelBackend::dda: return "dda";
    case LocalModelBackend::univfd: return "univfd";
    case LocalModelBackend::catnet2: return "catnet2";
    case LocalModelBackend::wam: return "wam";
    case LocalModelBackend::safire: return "safire";
    }
    throw Error(ErrorCode::invalid_argument, "Unknown local model backend.");
}

LocalModelBackend parse_backend(std::string_view name) {
    for (const auto backend : {LocalModelBackend::florence2, LocalModelBackend::qwen25vl, LocalModelBackend::sam2,
                               LocalModelBackend::dda, LocalModelBackend::univfd, LocalModelBackend::catnet2,
                               LocalModelBackend::wam, LocalModelBackend::safire}) {
        if (backend_name(backend) == name) return backend;
    }
    throw Error(ErrorCode::malformed, "Unknown catalog backend: " + std::string(name));
}

bool is_vision(LocalModelBackend backend) {
    return backend == LocalModelBackend::florence2 || backend == LocalModelBackend::qwen25vl ||
           backend == LocalModelBackend::sam2;
}

std::string utf8(const std::filesystem::path& path) {
    const auto bytes = path.u8string();
    return {bytes.begin(), bytes.end()};
}

void validate_profile(const LocalModelProfile& profile) {
    if (profile.id.empty() || profile.revision.empty() || profile.artifacts.empty()) {
        throw Error(ErrorCode::invalid_argument, "The local model profile requires an ID, a revision and artifacts.");
    }
    std::set<std::string> names;
    for (const auto& artifact : profile.artifacts) {
        auto name = artifact.file_name;
        std::ranges::transform(name, name.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
        });
        if (name.empty() || !names.insert(std::move(name)).second) {
            throw Error(ErrorCode::invalid_argument, "The local model profile contains duplicate or empty artifact names.");
        }
    }
}

void validate_runtime(const LocalModelRuntime& runtime) {
    const auto device = std::string_view(runtime.device);
    const auto cuda_index = device.starts_with("cuda:") && device.size() > 5 &&
                            device.substr(5).find_first_not_of("0123456789") == std::string_view::npos;
    if (!runtime.runner || runtime.python.empty() || runtime.worker.empty() ||
        runtime.timeout <= std::chrono::milliseconds::zero() || (device != "cpu" && device != "cuda" && !cuda_index)) {
        throw Error(ErrorCode::invalid_argument, "Configure the local Python executable, worker, runner, device and timeout.");
    }
}

void validate_request(LocalModelBackend backend, const VisionRequest& request) {
    if (!is_vision(backend)) throw Error(ErrorCode::invalid_argument, "The profile is an authenticity detector.");
    if (request.query.size() > 4096 || request.boxes.size() > 64) {
        throw Error(ErrorCode::limit, "The vision query or box list exceeds its limit.");
    }
    if (backend == LocalModelBackend::sam2) {
        if (request.boxes.empty()) throw Error(ErrorCode::invalid_argument, "SAM 2 requires at least one box.");
    } else if (!request.boxes.empty() || (!request.describe && !request.detect_objects && !request.read_text &&
                                         request.query.empty())) {
        throw Error(ErrorCode::invalid_argument, "Select a description, detection, OCR or grounding operation.");
    }
    if (request.segment_phrase && (backend != LocalModelBackend::florence2 || request.query.empty())) {
        throw Error(ErrorCode::unsupported, "Phrase segmentation requires Florence-2 and a phrase.");
    }
}

Json worker_request(const Pixels& pixels, const VisionRequest& request) {
    auto boxes = Json::array();
    for (const auto& prompt : request.boxes) {
        const auto& r = prompt.region;
        if (!r.width || !r.height || r.x >= pixels.width || r.y >= pixels.height ||
            r.width > pixels.width - r.x || r.height > pixels.height - r.y) {
            throw Error(ErrorCode::invalid_argument, "The segmentation box lies outside the decoded image.");
        }
        boxes.push_back({{"label", prompt.label}, {"bbox", {r.x, r.y, r.x + r.width, r.y + r.height}}});
    }
    return {{"describe", request.describe}, {"detect_objects", request.detect_objects}, {"read_text", request.read_text},
            {"segment_phrase", request.segment_phrase}, {"query", request.query}, {"boxes", std::move(boxes)}};
}

ProcessResult run_worker(const Pixels& pixels, const LocalModelProfile& profile, const LocalModelRuntime& runtime,
                         std::span<const std::filesystem::path> files, Json request,
                         std::span<const std::int16_t> coefficients = {}) {
    detail::TempDirectory scratch;
    const auto path = scratch.path("request.json");
    auto paths = Json::array();
    if (files.size() != profile.artifacts.size()) throw Error(ErrorCode::invalid_argument, "Incomplete local model.");
    for (std::size_t i = 0; i < files.size(); ++i) {
        paths.push_back({{"file", profile.artifacts[i].file_name}, {"path", utf8(files[i])}});
    }
    auto input = detail::encode_rgb_ppm(pixels);
    request.update(Json{{"schema_version", 1}, {"backend", backend_name(profile.backend)}, {"device", runtime.device},
                        {"width", pixels.width}, {"height", pixels.height}, {"artifacts", std::move(paths)}});
    if (!coefficients.empty()) {
        request["raster_bytes"] = input.size();
        input.reserve(input.size() + coefficients.size() * 2);
        for (const auto value : coefficients) {
            const auto bits = static_cast<std::uint16_t>(value);
            input.push_back(static_cast<std::uint8_t>(bits));
            input.push_back(static_cast<std::uint8_t>(bits >> 8));
        }
    }
    const auto json = request.dump();
    detail::write_file(path, {reinterpret_cast<const std::uint8_t*>(json.data()), json.size()});
    ProcessRequest process{std::filesystem::absolute(runtime.python),
                           {"-I", std::filesystem::absolute(runtime.worker), path}, input, runtime.timeout};
    auto response = runtime.runner(process);
    if (response.exit_code != 0) {
        const auto code = response.exit_code == 3 ? ErrorCode::unavailable : ErrorCode::io;
        throw Error(code, "Local model worker failed. " + response.diagnostic);
    }
    if (response.output.size() > process.max_output_bytes) throw Error(ErrorCode::limit, "Local model response too large.");
    return response;
}

Json invoke(const Pixels& pixels, const LocalModelProfile& profile, const LocalModelRuntime& runtime,
            std::span<const std::filesystem::path> files, Json request) {
    const auto response = run_worker(pixels, profile, runtime, files, std::move(request));
    const auto result = Json::parse(response.output, nullptr, false);
    if (!result.is_object() || result.value("schema_version", 0) != 1) {
        throw Error(ErrorCode::malformed, "Local model worker returned an invalid response.");
    }
    return result;
}

double number(const Json& value) {
    if (!value.is_number()) throw Error(ErrorCode::malformed, "Invalid model coordinate or score.");
    const auto result = value.get<double>();
    if (!std::isfinite(result)) throw Error(ErrorCode::malformed, "Non-finite model coordinate or score.");
    return result;
}

ImagePoint point(const Json& pair, const Pixels& pixels) {
    if (!pair.is_array() || pair.size() != 2) throw Error(ErrorCode::malformed, "Invalid annotation point.");
    return {std::clamp(number(pair[0]), 0.0, static_cast<double>(pixels.width)),
            std::clamp(number(pair[1]), 0.0, static_cast<double>(pixels.height))};
}

std::optional<Region> region(const Json& box, const Pixels& pixels) {
    if (!box.is_array() || box.size() != 4) throw Error(ErrorCode::malformed, "Invalid annotation box.");
    const auto a = point(Json::array({box[0], box[1]}), pixels);
    const auto b = point(Json::array({box[2], box[3]}), pixels);
    if (b.x <= a.x || b.y <= a.y) return std::nullopt;
    const auto x = static_cast<std::size_t>(std::floor(a.x));
    const auto y = static_cast<std::size_t>(std::floor(a.y));
    return Region{x, y, static_cast<std::size_t>(std::ceil(b.x)) - x, static_cast<std::size_t>(std::ceil(b.y)) - y};
}

ImageMask mask(const Json& runs, const Pixels& pixels) {
    if (!runs.is_array() || runs.empty()) throw Error(ErrorCode::malformed, "Invalid annotation mask.");
    ImageMask out{pixels.width, pixels.height, {}};
    out.runs.reserve(runs.size());
    auto remaining = pixels.width * pixels.height;
    for (const auto& run : runs) {
        if (!run.is_number_unsigned() || run.get<std::uint64_t>() > remaining) {
            throw Error(ErrorCode::malformed, "Invalid annotation mask length.");
        }
        const auto length = run.get<std::size_t>();
        if (!length && !out.runs.empty()) throw Error(ErrorCode::malformed, "Zero-length mask run.");
        out.runs.push_back(length);
        remaining -= length;
    }
    if (remaining) throw Error(ErrorCode::malformed, "Incomplete annotation mask.");
    return out;
}

ImageDescription decode_description(const Json& data, const Pixels& pixels) {
    ImageDescription description{pixels.width, pixels.height, pixels.frame, data.value("caption", std::string{}), {}};
    const auto& annotations = data.at("annotations");
    if (!annotations.is_array() || annotations.size() > 512) throw Error(ErrorCode::malformed, "Invalid annotation list.");
    for (const auto& item : annotations) {
        if (!item.is_object()) throw Error(ErrorCode::malformed, "Invalid annotation.");
        ImageAnnotation annotation;
        annotation.label = item.value("label", std::string{});
        if (item.contains("bbox")) annotation.region = region(item.at("bbox"), pixels);
        if (item.contains("point")) annotation.point = point(item.at("point"), pixels);
        if (item.contains("score")) annotation.score = number(item.at("score"));
        if (item.contains("mask_rle")) annotation.mask = mask(item.at("mask_rle"), pixels);
        if (item.contains("polygons")) {
            const auto& polygons = item.at("polygons");
            if (!polygons.is_array()) throw Error(ErrorCode::malformed, "Invalid annotation polygons.");
            for (const auto& polygon : polygons) {
                if (!polygon.is_array() || polygon.size() < 3) continue;
                std::vector<ImagePoint> vertices;
                for (const auto& vertex : polygon) vertices.push_back(point(vertex, pixels));
                annotation.polygons.push_back(std::move(vertices));
            }
        }
        if (annotation.region || annotation.point || annotation.mask || !annotation.polygons.empty()) {
            description.annotations.push_back(std::move(annotation));
        }
    }
    return description;
}

ImageDescription execute_vision(const Pixels& pixels, const LocalModelProfile& profile, const LocalModelRuntime& runtime,
                                const VisionRequest& request, std::span<const std::filesystem::path> paths) {
    try {
        return decode_description(invoke(pixels, profile, runtime, paths, worker_request(pixels, request)), pixels);
    } catch (const Json::exception& error) {
        throw Error(ErrorCode::malformed, std::string("Invalid vision worker output: ") + error.what());
    }
}

void add_model_fields(AnalysisResult& result, const LocalModelProfile& profile) {
    result.fields.push_back({"model.id", profile.id, {}});
    result.fields.push_back({"model.revision", profile.revision, {}});
    result.fields.push_back({"model.backend", std::string(backend_name(profile.backend)), {}});
}

std::vector<std::filesystem::path> locate_model_files(const ModelStore& store, const LocalModelProfile& profile) {
    std::vector<std::filesystem::path> files;
    for (const auto& artifact : profile.artifacts) {
        auto path = store.locate(artifact);
        if (!path) throw Error(ErrorCode::unavailable, "Verified model artifact missing: " + artifact.file_name);
        files.push_back(std::move(*path));
    }
    return files;
}

struct RegionResponse {
    Json metadata;
    Map scores;
    Map labels;
};

RegionResponse region_response(const Pixels& pixels, const LocalModelProfile& profile, const LocalModelRuntime& runtime,
                               std::span<const std::filesystem::path> paths, const Json& request,
                               std::string score_name, std::string label_name, std::size_t max_labels) {
    const auto count = detail::sample_count(pixels.width, pixels.height, 1, Limits{.max_pixels = 4 * 1024 * 1024});
    const auto bytes = run_worker(pixels, profile, runtime, paths, request).output;
    if (bytes.size() < 4) throw Error(ErrorCode::malformed, "Missing regional model response header.");
    std::size_t header = 0;
    for (std::size_t i = 0; i < 4; ++i) header |= static_cast<std::size_t>(bytes[i]) << (i * 8);
    if (header > 16384 || bytes.size() != 4 + header + count * 3) {
        throw Error(ErrorCode::malformed, "Invalid regional model response size.");
    }
    auto json = Json::parse(bytes.begin() + 4, bytes.begin() + 4 + header, nullptr, false);
    if (!json.is_object() || !json.contains("schema_version") || json.at("schema_version") != 1) {
        throw Error(ErrorCode::malformed, "Invalid regional model response schema.");
    }
    RegionResponse result{std::move(json), {std::move(score_name), pixels.width, pixels.height, std::vector<float>(count)},
                           {std::move(label_name), pixels.width, pixels.height, std::vector<float>(count)}};
    const auto* data = bytes.data() + 4 + header;
    const auto* labels = data + 2 * count;
    for (std::size_t i = 0; i < count; ++i) {
        const auto label = labels[i];
        if (label > max_labels) throw Error(ErrorCode::malformed, "Regional model returned an out-of-range label.");
        const auto score = static_cast<unsigned>(data[2 * i]) | (static_cast<unsigned>(data[2 * i + 1]) << 8);
        result.scores.values[i] = static_cast<float>(score) / 65535.0f;
        result.labels.values[i] = label;
    }
    return result;
}

void validate_wam(const LocalModelProfile& profile, const LocalModelRuntime& runtime, const WamOptions& options) {
    validate_profile(profile);
    validate_runtime(runtime);
    if (profile.backend != LocalModelBackend::wam || !std::isfinite(options.detection_threshold) ||
        options.detection_threshold <= 0.0 || options.detection_threshold > 1.0 ||
        options.min_detection_pixels == 0 || options.min_detection_pixels > 256 * 256 ||
        options.hamming_tolerance > 8 || !options.max_messages || options.max_messages > 32) {
        throw Error(ErrorCode::invalid_argument, "Invalid WAM profile or detection settings.");
    }
}

WamResult execute_wam(const Pixels& pixels, const LocalModelProfile& profile, const LocalModelRuntime& runtime,
                      const WamOptions& options, std::span<const std::filesystem::path> paths) {
    auto result = region_response(pixels, profile, runtime, paths, {
        {"threshold", options.detection_threshold}, {"min_detection_pixels", options.min_detection_pixels},
        {"hamming_tolerance", options.hamming_tolerance}, {"max_messages", options.max_messages}
    }, "wam-detection-score", "wam-message-labels", options.max_messages);
    const auto* bits = result.metadata.contains("messages") ? &result.metadata.at("messages") : nullptr;
    if (!bits || !bits->is_array() || bits->size() > options.max_messages) {
        throw Error(ErrorCode::malformed, "Invalid WAM message list.");
    }
    struct Stats {
        std::size_t left, top;
        std::size_t right = 0, bottom = 0, area = 0;
        double score = 0;
    };
    std::vector<Stats> stats(bits->size(), Stats{pixels.width, pixels.height});
    for (std::size_t i = 0; i < result.labels.values.size(); ++i) {
        const auto label = static_cast<std::size_t>(result.labels.values[i]);
        if (label == 0) continue;
        if (label > stats.size()) throw Error(ErrorCode::malformed, "WAM label has no message.");
        auto& area = stats[label - 1];
        const auto x = i % pixels.width, y = i / pixels.width;
        area.left = std::min(area.left, x);
        area.top = std::min(area.top, y);
        area.right = std::max(area.right, x);
        area.bottom = std::max(area.bottom, y);
        ++area.area;
        area.score += result.scores.values[i];
    }
    WamResult out{std::move(result.scores), std::move(result.labels), {}};
    for (std::size_t i = 0; i < stats.size(); ++i) {
        const auto& message = bits->at(i);
        if (!message.is_string() || message.get_ref<const std::string&>().size() != 32 ||
            message.get_ref<const std::string&>().find_first_not_of("01") != std::string::npos) {
            throw Error(ErrorCode::malformed, "WAM returned invalid message bits.");
        }
        const auto& a = stats[i];
        if (!a.area) continue;
        out.messages.push_back({i + 1, message.get<std::string>(),
            {a.left, a.top, a.right - a.left + 1, a.bottom - a.top + 1}, a.area, a.score / a.area});
    }
    return out;
}

void validate_safire(const LocalModelProfile& profile, const LocalModelRuntime& runtime, const SafireOptions& options) {
    validate_profile(profile);
    validate_runtime(runtime);
    if (profile.backend != LocalModelBackend::safire || options.max_sources < 2 || options.max_sources > 16 ||
        options.points_per_side < 2 || options.points_per_side > 16 || options.points_per_batch < 1 ||
        options.points_per_batch > 32 || options.max_sources > options.points_per_side * options.points_per_side) {
        throw Error(ErrorCode::invalid_argument, "Invalid SAFIRE profile or partition settings.");
    }
}

SafireResult execute_safire(const Pixels& pixels, const LocalModelProfile& profile, const LocalModelRuntime& runtime,
                            const SafireOptions& options, std::span<const std::filesystem::path> paths) {
    auto result = region_response(pixels, profile, runtime, paths, {
        {"max_sources", options.max_sources}, {"points_per_side", options.points_per_side},
        {"points_per_batch", options.points_per_batch}
    }, "safire-relative-score", "safire-source-partition", options.max_sources);
    if (!result.metadata.contains("sources") || !result.metadata.at("sources").is_number_unsigned()) {
        throw Error(ErrorCode::malformed, "Invalid SAFIRE source count.");
    }
    const auto sources = result.metadata.at("sources").get<std::uint64_t>();
    if (sources > options.max_sources || std::ranges::any_of(result.labels.values, [sources](float label) {
            return label > static_cast<float>(sources) || (sources != 0 && label == 0);
        })) {
        throw Error(ErrorCode::malformed, "Invalid SAFIRE source labels.");
    }
    return {std::move(result.labels), std::move(result.scores), static_cast<std::size_t>(sources)};
}

} // namespace

std::vector<LocalModelProfile> load_model_catalog(const std::filesystem::path& path) {
    Limits limits;
    limits.max_file_bytes = 1024 * 1024;
    const auto file = Image::open(path, limits);
    try {
        const auto data = Json::parse(file.bytes());
        if (data.at("schema_version") != 1 || !data.at("profiles").is_array()) {
            throw Error(ErrorCode::malformed, "Unsupported model catalog schema.");
        }
        std::vector<LocalModelProfile> profiles;
        std::set<std::string> ids;
        for (const auto& item : data.at("profiles")) {
            LocalModelProfile profile{item.at("id").get<std::string>(), item.at("revision").get<std::string>(),
                                      parse_backend(item.at("backend").get<std::string>()), {}};
            const auto& artifacts = item.at("artifacts");
            if (!ids.insert(profile.id).second || !artifacts.is_array()) {
                throw Error(ErrorCode::malformed, "Duplicate profile or invalid artifact list.");
            }
            for (const auto& entry : artifacts) {
                profile.artifacts.push_back({profile.id, profile.revision, entry.at("file").get<std::string>(),
                                             entry.at("url").get<std::string>(), entry.at("sha256").get<std::string>(),
                                             entry.at("size").get<std::uint64_t>(), entry.at("license").get<std::string>()});
            }
            validate_profile(profile);
            profiles.push_back(std::move(profile));
        }
        return profiles;
    } catch (const Json::exception& error) {
        throw Error(ErrorCode::malformed, std::string("Invalid model catalog: ") + error.what());
    }
}

ImageDescription run_vision(const Pixels& pixels, const ModelStore& store, const LocalModelProfile& profile,
                            const LocalModelRuntime& runtime, const VisionRequest& request) {
    validate_runtime(runtime);
    validate_profile(profile);
    validate_request(profile.backend, request);
    const auto files = locate_model_files(store, profile);
    return execute_vision(pixels, profile, runtime, request, files);
}

std::shared_ptr<const Analyzer> make_vision_analyzer(LocalModelProfile profile, LocalModelRuntime runtime,
                                                     VisionRequest request, std::optional<LocalModelProfile> sam_refiner) {
    validate_runtime(runtime);
    validate_profile(profile);
    validate_request(profile.backend, request);
    auto artifacts = profile.artifacts;
    if (sam_refiner) {
        validate_profile(*sam_refiner);
        if (sam_refiner->backend != LocalModelBackend::sam2 || profile.backend == LocalModelBackend::sam2) {
            throw Error(ErrorCode::invalid_argument, "A SAM 2 refiner requires a vision-language primary model.");
        }
        artifacts.insert(artifacts.end(), sam_refiner->artifacts.begin(), sam_refiner->artifacts.end());
    }
    auto id = profile.id;
    return make_model_analyzer(std::move(id), Task::vision, std::move(artifacts),
        [profile = std::move(profile), runtime = std::move(runtime), request = std::move(request),
         sam_refiner = std::move(sam_refiner)](const AnalysisContext& context, std::span<const std::filesystem::path> paths) {
            AnalysisResult result;
            add_model_fields(result, profile);
            auto description = execute_vision(*context.pixels, profile, runtime, request, paths.first(profile.artifacts.size()));
            if (sam_refiner) {
                VisionRequest boxes;
                std::vector<std::size_t> positions;
                for (std::size_t i = 0; i < description.annotations.size() && boxes.boxes.size() < 64; ++i) {
                    const auto& item = description.annotations[i];
                    if (!item.region) continue;
                    boxes.boxes.push_back({*item.region, item.label});
                    positions.push_back(i);
                }
                if (!positions.empty()) {
                    try {
                        auto refined = execute_vision(*context.pixels, *sam_refiner, runtime, boxes,
                                                      paths.subspan(profile.artifacts.size()));
                        if (refined.annotations.size() != positions.size() ||
                            std::ranges::any_of(refined.annotations, [](const auto& item) { return !item.mask; })) {
                            throw Error(ErrorCode::malformed, "SAM 2 returned an incomplete mask list.");
                        }
                        for (std::size_t i = 0; i < positions.size(); ++i) {
                            description.annotations[positions[i]].mask = std::move(refined.annotations[i].mask);
                        }
                        result.fields.push_back({"vision.mask_model", sam_refiner->id + "@" + sam_refiner->revision, {}});
                    } catch (const Error& error) {
                        result.diagnostic = "SAM 2 refinement failed. " + std::string(error.what());
                    }
                }
            }
            if (description.caption.empty() && description.annotations.empty()) result.status = Status::inconclusive;
            result.vision = std::move(description);
            return result;
        });
}

std::shared_ptr<const Analyzer> make_synthetic_detector(LocalModelProfile profile, LocalModelRuntime runtime) {
    validate_runtime(runtime);
    validate_profile(profile);
    if (profile.backend != LocalModelBackend::dda && profile.backend != LocalModelBackend::univfd) {
        throw Error(ErrorCode::invalid_argument, "The profile is not a whole-image synthetic detector.");
    }
    auto id = profile.id;
    auto artifacts = profile.artifacts;
    return make_model_analyzer(std::move(id), Task::synthetic, std::move(artifacts),
        [profile = std::move(profile), runtime = std::move(runtime)](const AnalysisContext& context,
                                                                  std::span<const std::filesystem::path> paths) {
            const auto output = invoke(*context.pixels, profile, runtime, paths, Json::object());
            const auto score = number(output.at("synthetic_score"));
            if (score < 0 || score > 1) throw Error(ErrorCode::malformed, "Synthetic score is outside [0, 1].");
            AnalysisResult result;
            add_model_fields(result, profile);
            result.fields.push_back({"model.logit", std::to_string(number(output.at("logit"))), {}});
            result.findings.push_back({"synthetic-model-score", "Uncalibrated sigmoid of the classifier logit.", {}, {}, score});
            return result;
        });
}

std::shared_ptr<const Analyzer> make_catnet_analyzer(LocalModelProfile profile, LocalModelRuntime runtime,
                                                    CatNetOptions options) {
    validate_runtime(runtime);
    validate_profile(profile);
    if (profile.backend != LocalModelBackend::catnet2 || options.tile_side < 128 || options.tile_side > 1024 ||
        options.tile_side % 32 || options.overlap % 32 || options.overlap >= options.tile_side / 2) {
        throw Error(ErrorCode::invalid_argument, "Invalid CAT-Net profile or tile configuration.");
    }
    auto id = profile.id;
    auto artifacts = profile.artifacts;
    return make_model_analyzer(std::move(id), Task::manipulation, std::move(artifacts),
        [profile = std::move(profile), runtime = std::move(runtime), options](
            const AnalysisContext& context, std::span<const std::filesystem::path> paths) {
            const auto& pixels = *context.pixels;
            if (pixels.frame != 0) throw Error(ErrorCode::unsupported, "CAT-Net requires the primary JPEG frame.");
            const auto count = detail::sample_count(pixels.width, pixels.height, 1, Limits{.max_pixels = 4 * 1024 * 1024});
            const auto jpeg = read_jpeg_coefficients(context.image, context.decode.limits);
            if (!jpeg.luminance_first || jpeg.width != pixels.width || jpeg.height != pixels.height ||
                jpeg.components.empty()) {
                throw Error(ErrorCode::unsupported, "CAT-Net requires a JPEG whose luminance and RGB raster share a grid.");
            }
            const auto& component = jpeg.components.front();
            if (component.block_width != (pixels.width + 7) / 8 || component.block_height != (pixels.height + 7) / 8) {
                throw Error(ErrorCode::unsupported, "CAT-Net requires a full-resolution JPEG luminance component.");
            }
            const Json request{{"quantization", component.quantization}, {"tile_side", options.tile_side},
                               {"overlap", options.overlap}};
            const auto bytes = run_worker(pixels, profile, runtime, paths, request, component.coefficients).output;
            if (bytes.size() != count * 2) throw Error(ErrorCode::malformed, "CAT-Net returned an incomplete heatmap.");
            Map map{"catnet-manipulation-score", pixels.width, pixels.height, std::vector<float>(count)};
            for (std::size_t i = 0; i < count; ++i) {
                const auto value = static_cast<unsigned>(bytes[2 * i]) | (static_cast<unsigned>(bytes[2 * i + 1]) << 8);
                map.values[i] = static_cast<float>(value) / 65535.0f;
            }
            AnalysisResult result;
            add_model_fields(result, profile);
            result.fields.push_back({"catnet.tile_side", std::to_string(options.tile_side), {}});
            result.fields.push_back({"catnet.tile_overlap", std::to_string(options.overlap), {}});
            result.maps.push_back(std::move(map));
            return result;
        });
}

WamResult run_wam(const Pixels& pixels, const ModelStore& store, const LocalModelProfile& profile,
                  const LocalModelRuntime& runtime, WamOptions options) {
    validate_wam(profile, runtime, options);
    return execute_wam(pixels, profile, runtime, options, locate_model_files(store, profile));
}

std::shared_ptr<const Analyzer> make_wam_analyzer(LocalModelProfile profile, LocalModelRuntime runtime, WamOptions options) {
    validate_wam(profile, runtime, options);
    auto id = profile.id;
    auto artifacts = profile.artifacts;
    return make_model_analyzer(std::move(id), Task::hidden_data, std::move(artifacts),
        [profile = std::move(profile), runtime = std::move(runtime), options](
            const AnalysisContext& ctx, std::span<const std::filesystem::path> paths) {
            auto detection = execute_wam(*ctx.pixels, profile, runtime, options, paths);
            AnalysisResult result;
            add_model_fields(result, profile);
            result.fields.push_back({"wam.message_count", std::to_string(detection.messages.size()), {}});
            for (const auto& message : detection.messages) {
                const auto key = "wam.message." + std::to_string(message.label);
                result.fields.push_back({key + ".bits", message.bits, {}});
                result.fields.push_back({key + ".area", std::to_string(message.area), {}});
                result.findings.push_back({key, "Candidate WAM watermark with decoded bits.",
                                           message.region, {}, message.mean_detection_score});
            }
            result.maps.push_back(std::move(detection.detection));
            result.maps.push_back(std::move(detection.labels));
            return result;
        });
}

SafireResult run_safire(const Pixels& pixels, const ModelStore& store, const LocalModelProfile& profile,
                         const LocalModelRuntime& runtime, SafireOptions options) {
    validate_safire(profile, runtime, options);
    return execute_safire(pixels, profile, runtime, options, locate_model_files(store, profile));
}

std::shared_ptr<const Analyzer> make_safire_analyzer(LocalModelProfile profile, LocalModelRuntime runtime,
                                                    SafireOptions options) {
    validate_safire(profile, runtime, options);
    auto id = profile.id;
    auto artifacts = profile.artifacts;
    return make_model_analyzer(std::move(id), Task::manipulation, std::move(artifacts),
        [profile = std::move(profile), runtime = std::move(runtime), options](
            const AnalysisContext& ctx, std::span<const std::filesystem::path> paths) {
            auto partition = execute_safire(*ctx.pixels, profile, runtime, options, paths);
            AnalysisResult result;
            add_model_fields(result, profile);
            result.fields.push_back({"safire.source_groups", std::to_string(partition.sources), {}});
            result.fields.push_back({"safire.points_per_side", std::to_string(options.points_per_side), {}});
            if (partition.sources < 2) {
                result.status = Status::inconclusive;
                result.diagnostic = "The model returned fewer than two candidate source groups.";
            }
            result.maps.push_back(std::move(partition.partition));
            result.maps.push_back(std::move(partition.confidence));
            return result;
        });
}

} // namespace cyimagelab
