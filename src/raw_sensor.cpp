#include <cyimagelab/sensor.hpp>

#include "detail.hpp"

#ifdef CYIMAGELAB_WITH_LIBRAW
#include "shared_library.hpp"
#include <libraw/libraw.h>

#include <algorithm>
#include <limits>

namespace cyimagelab {
namespace {

std::string bounded_string(const char* value, std::size_t size) {
    return {value, std::find(value, value + size, '\0')};
}

} // namespace

RawSensorImage read_raw_sensor(const Image& image, const std::filesystem::path& runtime, RawReadOptions options) {
    if (image.bytes().size() > options.limits.max_file_bytes) throw Error(ErrorCode::limit, "RAW file exceeds the byte limit.");
    if (options.frame > std::numeric_limits<unsigned>::max()) throw Error(ErrorCode::unsupported, "RAW frame out of range.");
    const detail::SharedLibrary library(runtime);
#define RAW_API(name) const auto name = library.symbol<decltype(&::name)>(#name)
    RAW_API(libraw_versionNumber);
    RAW_API(libraw_init);
    RAW_API(libraw_close);
    RAW_API(libraw_open_buffer);
    RAW_API(libraw_unpack);
    RAW_API(libraw_COLOR);
    RAW_API(libraw_unpack_thumb);
    RAW_API(libraw_strerror);
#undef RAW_API
    if ((libraw_versionNumber() & 0xffff00) != (LIBRAW_VERSION & 0xffff00)) {
        throw Error(ErrorCode::unavailable, "LibRaw runtime and build headers have different major/minor versions.");
    }
    const auto close = [&](libraw_data_t* ptr) { libraw_close(ptr); };
    const std::unique_ptr<libraw_data_t, decltype(close)> raw(libraw_init(0), close);
    if (!raw) throw Error(ErrorCode::io, "Cannot initialize LibRaw.");

    raw->rawparams.shot_select = static_cast<unsigned>(options.frame);
    raw->rawparams.max_raw_memory_mb = static_cast<unsigned>(
        std::clamp(options.limits.max_samples / (512 * 1024), std::size_t{1}, std::size_t{1024}));
    const auto open_status = libraw_open_buffer(raw.get(), image.bytes().data(), image.bytes().size());
    if (open_status != LIBRAW_SUCCESS) {
        throw Error(open_status == LIBRAW_FILE_UNSUPPORTED ? ErrorCode::unsupported : ErrorCode::malformed,
                    "LibRaw could not open the image. " + std::string(libraw_strerror(open_status)));
    }
    if (options.frame >= raw->idata.raw_count) throw Error(ErrorCode::unsupported, "RAW frame is absent.");
    const auto& sizes = raw->sizes;
    const auto check_size = [&] {
        return detail::sample_count(sizes.raw_width, sizes.raw_height, 1, options.limits);
    };
    (void)check_size();
    const auto status = libraw_unpack(raw.get());
    if (status != LIBRAW_SUCCESS) {
        throw Error(status == LIBRAW_TOO_BIG ? ErrorCode::limit : ErrorCode::malformed,
                    "LibRaw could not unpack the sensor data. " + std::string(libraw_strerror(status)));
    }
    const auto count = check_size();
    if (!raw->rawdata.raw_image) {
        throw Error(ErrorCode::unsupported, "LibRaw did not return a single-plane integer sensor raster.");
    }
    const auto stride_bytes = sizes.raw_pitch;
    if (stride_bytes % sizeof(std::uint16_t) || stride_bytes / sizeof(std::uint16_t) < sizes.raw_width ||
        sizes.left_margin + sizes.width > sizes.raw_width || sizes.top_margin + sizes.height > sizes.raw_height) {
        throw Error(ErrorCode::malformed, "Invalid LibRaw sensor dimensions or stride.");
    }
    const auto stride = stride_bytes / sizeof(std::uint16_t);
    auto samples = std::vector<std::uint16_t>(count);
    for (std::size_t y = 0; y < sizes.raw_height; ++y) {
        std::copy_n(raw->rawdata.raw_image + y * stride, sizes.raw_width, samples.begin() + y * sizes.raw_width);
    }
    RawSensorImage result;
    result.mosaic = {sizes.raw_width, sizes.raw_height, 1, std::move(samples), {"sensor"}, options.frame, "LibRaw", "RAW"};
    result.active_area = {sizes.left_margin, sizes.top_margin, sizes.width, sizes.height};
    result.black_level = raw->color.black;
    result.white_level = raw->color.maximum;
    std::copy_n(raw->color.cblack, result.channel_black_level.size(), result.channel_black_level.begin());
    result.orientation = sizes.flip;
    result.camera_make = bounded_string(raw->idata.make, sizeof(raw->idata.make));
    result.camera_model = bounded_string(raw->idata.model, sizeof(raw->idata.model));
    if (raw->idata.filters != 0) {
        result.cfa_width = raw->idata.filters == 9 ? 6 : raw->idata.filters == 1 ? 16 : 2;
        result.cfa_height = raw->idata.filters == 9 ? 6 : raw->idata.filters == 1 ? 16 : 8;
        const auto pattern = [&](std::size_t rows) {
            std::string colors;
            for (std::size_t y = 0; y < rows; ++y) {
                for (std::size_t x = 0; x < result.cfa_width; ++x) {
                    const auto color = libraw_COLOR(raw.get(), static_cast<int>(y), static_cast<int>(x));
                    colors.push_back(color >= 0 && color < 4 && raw->idata.cdesc[color] ? raw->idata.cdesc[color] : '?');
                }
            }
            return colors;
        };
        result.cfa_pattern = pattern(result.cfa_height);
        const auto repeated_bayer = [&] {
            if (result.cfa_width != 2) return false;
            for (std::size_t i = 4; i < result.cfa_pattern.size(); ++i) {
                if (result.cfa_pattern[i] != result.cfa_pattern[i % 4]) return false;
            }
            return true;
        };
        if (repeated_bayer()) {
            result.cfa_height = 2;
            result.cfa_pattern.resize(4);
        }
    }
    if (options.include_preview && libraw_unpack_thumb(raw.get()) == LIBRAW_SUCCESS) {
        const auto& thumb = raw->thumbnail;
        if (thumb.tlength > options.limits.max_file_bytes) throw Error(ErrorCode::limit, "RAW preview exceeds the byte limit.");
        const auto* bytes = reinterpret_cast<const std::uint8_t*>(thumb.thumb);
        if (bytes && thumb.tlength > 0 && thumb.tformat == LIBRAW_THUMBNAIL_JPEG) {
            result.preview.encoded.emplace(std::vector<std::uint8_t>(bytes, bytes + thumb.tlength), "raw-preview.jpg", options.limits);
        }
        if (bytes && thumb.tformat == LIBRAW_THUMBNAIL_BITMAP && (thumb.tcolors == 1 || thumb.tcolors == 3)) {
            const auto channels = static_cast<std::size_t>(thumb.tcolors);
            const auto samples_count = detail::sample_count(thumb.twidth, thumb.theight, channels, options.limits);
            if (thumb.tlength != samples_count) throw Error(ErrorCode::malformed, "Invalid RAW preview buffer.");
            result.preview.pixels = Pixels{thumb.twidth, thumb.theight, channels,
                std::vector<std::uint8_t>(bytes, bytes + samples_count), {}, 0, "LibRaw", "RAW preview"};
        }
    }
    return result;
}

} // namespace cyimagelab
#else
namespace cyimagelab {
RawSensorImage read_raw_sensor(const Image&, const std::filesystem::path&, RawReadOptions) {
    throw Error(ErrorCode::unavailable, "Build with CYIMAGELAB_WITH_LIBRAW to read native RAW sensor values.");
}
} // namespace cyimagelab
#endif

namespace cyimagelab {
namespace {

class RawAnalyzer final : public Analyzer {
public:
    explicit RawAnalyzer(std::filesystem::path path) : path_(std::move(path)) {}

    std::string_view id() const noexcept override { return "native-raw-sensor"; }
    Task task() const noexcept override { return Task::forensic; }

    AnalysisResult analyze(const AnalysisContext& ctx) const override {
        const auto raw = read_raw_sensor(ctx.image, path_, {ctx.decode.limits, ctx.decode.frame, true});
        AnalysisResult out;
        out.fields = {{"raw.make", raw.camera_make, {}}, {"raw.model", raw.camera_model, {}},
                      {"raw.width", std::to_string(raw.mosaic.width), {}},
                      {"raw.height", std::to_string(raw.mosaic.height), {}},
                      {"raw.orientation", std::to_string(raw.orientation), {}},
                      {"raw.cfa_pattern", raw.cfa_pattern, {}},
                      {"raw.cfa_width", std::to_string(raw.cfa_width), {}},
                      {"raw.cfa_height", std::to_string(raw.cfa_height), {}},
                      {"raw.black_level", std::to_string(raw.black_level), {}},
                      {"raw.white_level", std::to_string(raw.white_level), {}}};
        if (raw.preview.encoded) out.fields.push_back({"raw.preview.sha256", raw.preview.encoded->digest(), {}});
        out.findings.push_back({"raw.active-area", "Active sensor area in the unpacked RAW raster.", raw.active_area, {}, {}});
        return out;
    }
private:
    std::filesystem::path path_;
};

} // namespace

std::shared_ptr<const Analyzer> make_raw_sensor_analyzer(std::filesystem::path runtime) {
    if (runtime.empty()) throw Error(ErrorCode::invalid_argument, "A LibRaw runtime path is required.");
    return std::make_shared<RawAnalyzer>(std::move(runtime));
}

} // namespace cyimagelab
