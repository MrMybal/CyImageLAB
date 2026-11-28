#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace cyimagelab {

enum class ErrorCode { invalid_argument, io, unsupported, malformed, limit, integrity, unavailable };

class Error : public std::runtime_error {
public:
    Error(ErrorCode code, std::string message);
    [[nodiscard]] ErrorCode code() const noexcept { return code_; }

private:
    ErrorCode code_;
};

struct Limits {
    std::size_t max_file_bytes = 256 * 1024 * 1024;
    std::size_t max_pixels = 32 * 1024 * 1024;
    std::size_t max_samples = 128 * 1024 * 1024;
    std::size_t max_segments = 16384;
};

enum class ImageFormat {
    unknown, jpeg, png, gif, bmp, tiff, webp, avif, heif, jpeg2000, jpegxl,
    openexr, hdr, psd, ico, dds, pnm, svg, tga, camera_raw, other
};

[[nodiscard]] std::string_view format_name(ImageFormat format) noexcept;
[[nodiscard]] ImageFormat identify(std::span<const std::uint8_t> bytes) noexcept;
[[nodiscard]] std::string sha256(std::span<const std::uint8_t> bytes);

class Image {
public:
    explicit Image(std::vector<std::uint8_t> bytes, std::string name = {}, Limits limits = {});
    [[nodiscard]] static Image open(const std::filesystem::path& path, Limits limits = {});

    [[nodiscard]] const std::string& name() const noexcept { return name_; }
    [[nodiscard]] std::span<const std::uint8_t> bytes() const noexcept { return bytes_; }
    [[nodiscard]] ImageFormat format() const noexcept { return format_; }
    [[nodiscard]] const std::string& digest() const noexcept { return digest_; }

private:
    std::vector<std::uint8_t> bytes_;
    std::string name_;
    ImageFormat format_;
    std::string digest_;
};

using Samples = std::variant<std::vector<std::uint8_t>, std::vector<std::uint16_t>, std::vector<float>>;

struct Pixels {
    std::size_t width = 0;
    std::size_t height = 0;
    std::size_t channels = 0;
    Samples samples; // Interleaved, top to bottom, in decoder channel order.
    std::vector<std::string> channel_names;
    std::size_t frame = 0;
    std::string decoder;
    std::string format;
};

struct DecodeOptions {
    Limits limits;
    std::size_t frame = 0;
};

class Decoder {
public:
    virtual ~Decoder() = default;
    [[nodiscard]] virtual std::string_view id() const noexcept = 0;
    [[nodiscard]] virtual std::vector<std::string> formats() const = 0;
    // A disengaged value permits the next decoder to try. Throw Error for failures.
    [[nodiscard]] virtual std::optional<Pixels> decode(const Image&, const DecodeOptions&) const = 0;
};

struct Region {
    std::size_t x = 0;
    std::size_t y = 0;
    std::size_t width = 0;
    std::size_t height = 0;
};

struct ByteRange {
    std::size_t offset = 0;
    std::size_t length = 0;
};

struct Segment {
    std::string type;
    ByteRange bytes;
    std::optional<bool> checksum_valid;
};

struct Field {
    std::string name;
    std::string value;
    std::optional<ByteRange> bytes;
};

struct FileInspection {
    std::vector<Segment> segments;
    std::vector<Field> fields;
    std::vector<std::string> warnings;
    std::optional<ByteRange> trailing;
};

[[nodiscard]] FileInspection inspect_file(const Image&, Limits limits = {});

struct Map {
    std::string name;
    std::size_t width = 0;
    std::size_t height = 0;
    std::vector<float> values;
};

[[nodiscard]] Map bit_plane(const Pixels&, std::size_t channel, unsigned bit);
[[nodiscard]] Map noise_residual(const Pixels&);
[[nodiscard]] Map jpeg_error_levels(const Pixels&, int quality = 90);
[[nodiscard]] Map difference(const Pixels&, const Pixels&);

// Packs the chosen plane in row-major order, most significant bit first in each byte.
[[nodiscard]] std::vector<std::uint8_t> extract_bits(
    const Pixels&, std::size_t channel, unsigned bit, std::size_t max_bytes = 1024 * 1024);

struct BitSelection {
    std::size_t channel;
    unsigned bit;
};

enum class PixelOrder { row_major, column_major };
enum class BitPacking { most_significant_first, least_significant_first };

struct BitStreamOptions {
    std::vector<BitSelection> selection{{0, 0}};
    PixelOrder order = PixelOrder::row_major;
    BitPacking packing = BitPacking::most_significant_first;
    std::size_t start_pixel = 0;
    std::size_t max_bytes = 1024 * 1024;
};

[[nodiscard]] std::vector<std::uint8_t> extract_bits(const Pixels&, const BitStreamOptions&);

struct RepeatedBlock {
    Region first;
    Region second;
};

[[nodiscard]] std::vector<RepeatedBlock> repeated_blocks(
    const Pixels&, std::size_t block_size = 8, std::size_t max_matches = 256);

struct CameraFingerprint {
    std::size_t width = 0;
    std::size_t height = 0;
    std::size_t reference_count = 0;
    std::vector<float> values;
};

// Experimental, for aligned images from the same acquisition pipeline.
[[nodiscard]] CameraFingerprint estimate_camera_fingerprint(std::span<const Pixels> references);
[[nodiscard]] double camera_correlation(const Pixels&, const CameraFingerprint&);

enum class Status { completed, unavailable, unsupported, inconclusive, failed };
enum class Task { metadata, provenance, manipulation, camera, synthetic, hidden_data, barcode, ocr, vision, forensic };

struct Finding {
    std::string id;
    std::string description;
    std::optional<Region> region;
    std::optional<ByteRange> bytes;
    std::optional<double> score;
};

struct ImagePoint {
    double x;
    double y;
};

struct ImageMask {
    std::size_t width;
    std::size_t height;
    std::vector<std::size_t> runs; // Alternating background and foreground lengths, row-major.
};

struct ImageAnnotation {
    std::string label;
    std::optional<Region> region;
    std::optional<ImagePoint> point;
    std::vector<std::vector<ImagePoint>> polygons;
    std::optional<ImageMask> mask;
    std::optional<double> score;
};

struct ImageDescription {
    std::size_t width;
    std::size_t height;
    std::size_t frame;
    std::string caption;
    std::vector<ImageAnnotation> annotations;
};

struct AnalysisResult {
    std::string analyzer;
    Task task = Task::metadata;
    Status status = Status::completed;
    std::string diagnostic;
    std::vector<Field> fields;
    std::vector<Finding> findings;
    std::vector<Map> maps;
    std::optional<ImageDescription> vision;
};

class ModelStore;

struct AnalysisContext {
    const Image& image;
    const Pixels* pixels;
    const Image* reference;
    const Pixels* reference_pixels;
    const ModelStore* models;
    DecodeOptions decode;
};

class Analyzer {
public:
    virtual ~Analyzer() = default;
    [[nodiscard]] virtual std::string_view id() const noexcept = 0;
    [[nodiscard]] virtual Task task() const noexcept = 0;
    [[nodiscard]] virtual bool needs_pixels() const noexcept { return false; }
    [[nodiscard]] virtual bool needs_reference_pixels() const noexcept { return false; }
    [[nodiscard]] virtual AnalysisResult analyze(const AnalysisContext&) const = 0;
};

[[nodiscard]] std::shared_ptr<const Analyzer> make_camera_analyzer(std::shared_ptr<const CameraFingerprint>);

struct AnalysisOptions {
    DecodeOptions decode;
    std::vector<Task> tasks;
    const Image* reference = nullptr;
    const ModelStore* models = nullptr;
    std::vector<std::string> analyzers; // Optional exact analyzer IDs, intersected with tasks.
};

struct Report {
    std::string name;
    std::string sha256;
    ImageFormat format;
    std::size_t byte_size;
    std::vector<AnalysisResult> results;
};

enum class OriginVerdict { insufficient, declared_generation, declared_ai_edit, synthetic_indicators, mixed_indicators };
enum class CredentialStatus { unchecked, absent, unverified, invalid, valid, trusted };

struct OriginSummary {
    OriginVerdict verdict = OriginVerdict::insufficient;
    CredentialStatus credential = CredentialStatus::unchecked;
    std::string issuer;
    std::vector<std::pair<std::string, double>> classifier_scores;
};

[[nodiscard]] OriginSummary summarize_origin(const Report&);
[[nodiscard]] std::string report_json(const Report&, bool include_maps = true);

struct AdvancedForensicOptions;
struct RegistrationOptions;

class Engine {
public:
    Engine();
    explicit Engine(AdvancedForensicOptions);
    Engine(AdvancedForensicOptions, RegistrationOptions);
    void add_decoder(std::shared_ptr<const Decoder> decoder, bool prefer = false);
    void add_analyzer(std::shared_ptr<const Analyzer> analyzer);
    void add_analyzers(std::span<const std::shared_ptr<const Analyzer>> analyzers);
    [[nodiscard]] bool has_analyzer(Task task) const noexcept;
    [[nodiscard]] std::vector<std::pair<std::string, Task>> analyzer_catalog() const;
    [[nodiscard]] std::vector<std::string> decoder_formats() const;
    [[nodiscard]] Pixels decode(const Image&, DecodeOptions options = {}) const;
    // Empty tasks runs every registered analyzer. Each analyzer reports its own status.
    [[nodiscard]] Report analyze(const Image&, const AnalysisOptions& options = {}) const;

private:
    std::vector<std::shared_ptr<const Decoder>> decoders_;
    std::vector<std::shared_ptr<const Analyzer>> analyzers_;
};

struct ModelArtifact {
    std::string id;
    std::string version;
    std::string file_name;
    std::string url;
    std::string sha256;
    std::uint64_t size;
    std::string license;
};

using ModelInference = std::function<AnalysisResult(
    const AnalysisContext&, std::span<const std::filesystem::path> verified_artifacts)>;

[[nodiscard]] std::shared_ptr<const Analyzer> make_model_analyzer(
    std::string id, Task task, std::vector<ModelArtifact> artifacts, ModelInference inference);

// The fetcher synchronously streams an HTTPS response to sink, or throws.
// The sink throws if the artifact exceeds its expected size.
using DownloadSink = std::function<void(std::span<const std::uint8_t>)>;
using ModelFetcher = std::function<void(std::string_view url, const DownloadSink& sink)>;

class ModelStore {
public:
    using SharedPaths = std::function<std::optional<std::filesystem::path>(const ModelArtifact&)>;

    explicit ModelStore(std::filesystem::path directory);
    // Shared paths are read-only and undergo the same size and SHA-256 checks as cached files.
    ModelStore(std::filesystem::path directory, SharedPaths shared_paths);
    [[nodiscard]] std::optional<std::filesystem::path> locate(const ModelArtifact&) const;
    [[nodiscard]] std::filesystem::path install(const ModelArtifact&, const ModelFetcher&) const;

private:
    std::filesystem::path directory_;
    SharedPaths shared_paths_;
};

} // namespace cyimagelab
