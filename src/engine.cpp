#include "detail.hpp"

#include <cyimagelab/forensic.hpp>
#include <cyimagelab/jpeg_forensic.hpp>

#include <algorithm>
#include <array>
#include <set>
#include <utility>

namespace cyimagelab {
namespace {

class DownloadedModel final : public Analyzer {
public:
    DownloadedModel(std::string name, Task task, std::vector<ModelArtifact> artifacts, ModelInference inference)
        : name_(std::move(name)), task_(task), artifacts_(std::move(artifacts)), inference_(std::move(inference)) {}

    std::string_view id() const noexcept override { return name_; }
    Task task() const noexcept override { return task_; }
    bool needs_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        if (!context.models) throw Error(ErrorCode::unavailable, "No model store has been configured.");
        std::vector<std::filesystem::path> verified;
        verified.reserve(artifacts_.size());
        for (const auto& artifact : artifacts_) {
            auto path = context.models->locate(artifact);
            if (!path) {
                throw Error(ErrorCode::unavailable, "Verified model artifact missing: " + artifact.id +
                            "/" + artifact.version + "/" + artifact.file_name);
            }
            verified.push_back(std::move(*path));
        }
        return inference_(context, verified);
    }

private:
    std::string name_;
    Task task_;
    std::vector<ModelArtifact> artifacts_;
    ModelInference inference_;
};

Status status_for(const Error& error) {
    switch (error.code()) {
    case ErrorCode::unsupported: return Status::unsupported;
    case ErrorCode::unavailable: return Status::unavailable;
    default: return Status::failed;
    }
}

class Structure final : public Analyzer {
public:
    std::string_view id() const noexcept override { return "file-structure"; }
    Task task() const noexcept override { return Task::metadata; }
    AnalysisResult analyze(const AnalysisContext& context) const override {
        auto inspection = inspect_file(context.image, context.decode.limits);
        AnalysisResult result;
        result.fields = std::move(inspection.fields);
        for (const auto& warning : inspection.warnings) {
            result.findings.push_back({"structure-warning", warning, {}, {}, {}});
        }
        for (const auto& segment : inspection.segments) {
            result.fields.push_back({"segment." + segment.type,
                                     segment.checksum_valid ?
                                         (*segment.checksum_valid ? "CRC valid" : "CRC mismatch") : "present",
                                     segment.bytes});
        }
        if (inspection.trailing) {
            result.findings.push_back({"trailing-data", "Bytes are present after the main image stream.",
                                       {}, inspection.trailing, {}});
        }
        return result;
    }
};

class PixelInspection final : public Analyzer {
public:
    std::string_view id() const noexcept override { return "pixel-inspection"; }
    Task task() const noexcept override { return Task::manipulation; }
    bool needs_pixels() const noexcept override { return true; }
    AnalysisResult analyze(const AnalysisContext& context) const override {
        const auto& pixels = *context.pixels;
        AnalysisResult result;
        result.maps.push_back(noise_residual(pixels));
        if (context.image.format() == ImageFormat::jpeg) {
            result.maps.push_back(jpeg_error_levels(pixels));
            result.fields.push_back({"jpeg.recompression_quality", "90", {}});
        }
        for (const auto& block : repeated_blocks(pixels)) {
            const auto number = std::to_string(result.findings.size() / 2);
            result.findings.push_back({"repeated-block." + number + ".first",
                                       "First region in an exact repeated luminance block.", block.first, {}, {}});
            result.findings.push_back({"repeated-block." + number + ".second",
                                       "Second region in an exact repeated luminance block.", block.second, {}, {}});
        }
        if (context.reference_pixels) {
            try {
                result.maps.push_back(difference(pixels, *context.reference_pixels));
            } catch (const Error& error) {
                result.findings.push_back({"reference-comparison-unavailable", error.what(), {}, {}, {}});
            }
        } else if (context.reference) {
            result.findings.push_back({"reference-decode-unavailable",
                                       "The reference could not be decoded with the requested options.", {}, {}, {}});
        }
        return result;
    }
};

class HiddenData final : public Analyzer {
public:
    std::string_view id() const noexcept override { return "decoded-bit-plane"; }
    Task task() const noexcept override { return Task::hidden_data; }
    bool needs_pixels() const noexcept override { return true; }
    AnalysisResult analyze(const AnalysisContext& context) const override {
        if (context.image.format() != ImageFormat::png && context.image.format() != ImageFormat::bmp) {
            throw Error(ErrorCode::unsupported, "The automated bit-plane preview is available for PNG and BMP.");
        }
        AnalysisResult result;
        result.maps.push_back(bit_plane(*context.pixels, 0, 0));
        result.fields.push_back({"decoded.channel", "0", {}});
        result.fields.push_back({"decoded.bit", "0", {}});
        return result;
    }
};

} // namespace

namespace detail {

std::string_view task_name(Task task) {
    switch (task) {
    case Task::metadata: return "metadata";
    case Task::provenance: return "provenance";
    case Task::manipulation: return "manipulation";
    case Task::camera: return "camera";
    case Task::synthetic: return "synthetic";
    case Task::hidden_data: return "hidden-data";
    case Task::barcode: return "barcode";
    case Task::ocr: return "ocr";
    case Task::vision: return "vision";
    case Task::forensic: return "forensic";
    }
    return "unknown";
}

static std::vector<std::shared_ptr<const Analyzer>> builtin_analyzers(
    AdvancedForensicOptions options, [[maybe_unused]] RegistrationOptions registration) {
    std::vector<std::shared_ptr<const Analyzer>> analyzers{
        std::make_shared<Structure>(), std::make_shared<PixelInspection>(), std::make_shared<HiddenData>(),
        make_advanced_forensic_analyzer(std::move(options))
    };
#ifdef CYIMAGELAB_WITH_OPENCV
    analyzers.push_back(make_geometric_forensic_analyzer(registration));
#endif
#ifdef CYIMAGELAB_WITH_JPEG
    analyzers.push_back(make_double_jpeg_analyzer());
#endif
    return analyzers;
}
} // namespace detail

Engine::Engine() : Engine(AdvancedForensicOptions{}) {}

Engine::Engine(AdvancedForensicOptions options) : Engine(std::move(options), RegistrationOptions{}) {}

Engine::Engine(AdvancedForensicOptions options, RegistrationOptions registration)
    : decoders_{detail::make_stb_decoder()}, analyzers_(detail::builtin_analyzers(std::move(options), registration)) {}

void Engine::add_decoder(std::shared_ptr<const Decoder> decoder, bool prefer) {
    if (!decoder || decoder->id().empty() ||
        std::ranges::any_of(decoders_, [&](const auto& item) { return item->id() == decoder->id(); })) {
        throw Error(ErrorCode::invalid_argument, "A decoder must have a unique, nonempty identifier.");
    }
    decoders_.insert(prefer ? decoders_.begin() : decoders_.end(), std::move(decoder));
}

void Engine::add_analyzer(std::shared_ptr<const Analyzer> analyzer) {
    add_analyzers({&analyzer, 1});
}

void Engine::add_analyzers(std::span<const std::shared_ptr<const Analyzer>> analyzers) {
    std::set<std::string_view> ids;
    for (const auto& existing : analyzers_) ids.insert(existing->id());
    for (const auto& analyzer : analyzers) {
        if (!analyzer || analyzer->id().empty() || !ids.insert(analyzer->id()).second) {
            throw Error(ErrorCode::invalid_argument, "An analyzer must have a unique, nonempty identifier.");
        }
    }
    analyzers_.insert(analyzers_.end(), analyzers.begin(), analyzers.end());
}

std::vector<std::string> Engine::decoder_formats() const {
    std::vector<std::string> result;
    for (const auto& decoder : decoders_) {
        auto formats = decoder->formats();
        result.insert(result.end(), formats.begin(), formats.end());
    }
    std::ranges::sort(result);
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

bool Engine::has_analyzer(Task task) const noexcept {
    return std::ranges::any_of(analyzers_, [task](const auto& analyzer) { return analyzer->task() == task; });
}

std::vector<std::pair<std::string, Task>> Engine::analyzer_catalog() const {
    std::vector<std::pair<std::string, Task>> result;
    result.reserve(analyzers_.size());
    for (const auto& analyzer : analyzers_) result.emplace_back(analyzer->id(), analyzer->task());
    return result;
}

Pixels Engine::decode(const Image& image, DecodeOptions options) const {
    if (image.bytes().size() > options.limits.max_file_bytes) {
        throw Error(ErrorCode::limit, "The image exceeds the byte limit.");
    }
    std::optional<Error> decoder_error;
    for (const auto& decoder : decoders_) {
        try {
            if (auto pixels = decoder->decode(image, options)) {
                detail::validate_pixels(*pixels, options.limits);
                pixels->decoder = decoder->id();
                pixels->frame = options.frame;
                return std::move(*pixels);
            }
        } catch (const Error& error) {
            if (error.code() == ErrorCode::limit) throw;
            if (!decoder_error) decoder_error = error;
        }
    }
    if (decoder_error) throw *decoder_error;
    throw Error(ErrorCode::unsupported, "No registered decoder accepts this image and frame.");
}

Report Engine::analyze(const Image& image, const AnalysisOptions& options) const {
    if (image.bytes().size() > options.decode.limits.max_file_bytes) {
        throw Error(ErrorCode::limit, "The image exceeds the byte limit.");
    }
    const auto selected = [&](Task task) {
        return options.tasks.empty() || std::ranges::find(options.tasks, task) != options.tasks.end();
    };
    const auto enabled = [&](const Analyzer& analyzer) {
        return selected(analyzer.task()) && (options.analyzers.empty() ||
               std::ranges::find(options.analyzers, analyzer.id()) != options.analyzers.end());
    };
    for (const auto& id : options.analyzers) {
        if (std::ranges::none_of(analyzers_, [&](const auto& analyzer) { return analyzer->id() == id; })) {
            throw Error(ErrorCode::unavailable, "No analyzer is registered with ID: " + id);
        }
    }
    Report report{image.name(), image.digest(), image.format(), image.bytes().size(), {}};
    std::optional<Pixels> pixels;
    std::optional<Pixels> reference;
    std::optional<Error> decode_error;
    if (std::ranges::any_of(analyzers_, [&](const auto& analyzer) {
            return enabled(*analyzer) && analyzer->needs_pixels();
        })) {
        try {
            pixels = decode(image, options.decode);
        } catch (const Error& error) {
            decode_error = error;
        }
    }
    if (options.reference && ((pixels && selected(Task::manipulation)) ||
        std::ranges::any_of(analyzers_, [&](const auto& analyzer) {
            return enabled(*analyzer) && analyzer->needs_reference_pixels();
        }))) {
        try {
            reference = decode(*options.reference, options.decode);
        } catch (const Error&) {
            // The image remains usable for analyses that do not need the reference.
        }
    }
    const AnalysisContext context{image, pixels ? &*pixels : nullptr, options.reference,
                                  reference ? &*reference : nullptr, options.models, options.decode};
    for (const auto& analyzer : analyzers_) {
        const auto task = analyzer->task();
        if (!enabled(*analyzer)) continue;
        AnalysisResult result;
        try {
            if (analyzer->needs_pixels() && decode_error) throw *decode_error;
            result = analyzer->analyze(context);
        } catch (const Error& error) {
            result.status = status_for(error);
            result.diagnostic = error.what();
        } catch (const std::exception& error) {
            result.status = Status::failed;
            result.diagnostic = error.what();
        }
        result.analyzer = analyzer->id();
        result.task = task;
        report.results.push_back(std::move(result));
    }
    static constexpr std::array all_tasks{Task::metadata, Task::provenance, Task::manipulation, Task::camera,
                                          Task::synthetic, Task::hidden_data, Task::barcode, Task::ocr, Task::vision,
                                          Task::forensic};
    for (const auto task : all_tasks) {
        if (options.analyzers.empty() && selected(task) &&
            std::ranges::none_of(report.results, [=](const auto& result) { return result.task == task; })) {
            AnalysisResult result;
            result.analyzer = detail::task_name(task);
            result.task = task;
            result.status = Status::unavailable;
            result.diagnostic = "No analyzer is registered for this task.";
            report.results.push_back(std::move(result));
        }
    }
    return report;
}

std::shared_ptr<const Analyzer> make_model_analyzer(std::string id, Task task,
                                                    std::vector<ModelArtifact> artifacts, ModelInference inference) {
    if (id.empty() || artifacts.empty() || !inference) {
        throw Error(ErrorCode::invalid_argument, "A model analyzer requires an identifier, artifacts and an inference engine.");
    }
    return std::make_shared<DownloadedModel>(std::move(id), task, std::move(artifacts), std::move(inference));
}

} // namespace cyimagelab
