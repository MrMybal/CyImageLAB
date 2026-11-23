#include "manual.hpp"

#include <cyimagelab/forensic.hpp>

#include <algorithm>

namespace cyimagelab::app {
namespace {

const char* tool_name(Tool tool) {
    switch (tool) {
    case Tool::ela: return "manual-ela";
    case Tool::noise: return "manual-noise";
    case Tool::difference: return "manual-difference";
    case Tool::bit_plane: return "manual-bit-plane";
    case Tool::extract_bits: return "manual-extract-bits";
    case Tool::spectrum: return "manual-spectrum";
    case Tool::repeated_blocks: return "manual-blocks";
    case Tool::jpeg_sweep: return "manual-jpeg-sweep";
    case Tool::gpu_tiles: return "manual-tiles";
    case Tool::installed: return "manual-analyzer";
    case Tool::filters: return "manual-filters";
    case Tool::shader: return "manual-shader";
    }
    return "manual-tool";
}

std::string hex_preview(std::span<const std::uint8_t> bytes) {
    static constexpr std::string_view digits = "0123456789abcdef";
    std::string hex;
    hex.reserve(bytes.size() * 3);
    for (auto byte : bytes) {
        if (!hex.empty()) hex += ' ';
        hex += digits[byte >> 4];
        hex += digits[byte & 15];
    }
    return hex;
}

} // namespace

Report run_tool(const WorkspaceEngine& runtime, const ToolRequest& request, const Image& image, const Pixels* pixels,
                const Image* reference, const Pixels* reference_pixels) {
    if (request.tool == Tool::filters || request.tool == Tool::shader)
        throw Error(ErrorCode::invalid_argument, "Image processing runs in the processing lab.");
    if (request.tool == Tool::installed) {
        if (request.analyzer.empty()) throw Error(ErrorCode::invalid_argument, "Select an installed analyzer.");
        AnalysisOptions options;
        options.decode.frame = pixels ? pixels->frame : 0;
        options.reference = reference;
        options.models = runtime.model_store ? &*runtime.model_store : nullptr;
        options.analyzers = {request.analyzer};
        return runtime.engine.analyze(image, options);
    }
    if (!pixels) throw Error(ErrorCode::unsupported, "This tool needs decoded pixels.");
    if (request.use_gpu && !runtime.gpu) throw Error(ErrorCode::unavailable, "Vulkan compute is not configured.");
    const auto* gpu = request.use_gpu ? runtime.gpu.get() : nullptr;
    AnalysisResult result;
    result.analyzer = tool_name(request.tool);
    result.task = Task::forensic;
    const auto field = [&](const char* key, auto value) { result.fields.push_back({key, std::to_string(value), {}}); };
    switch (request.tool) {
    case Tool::ela:
        result.task = Task::manipulation;
        result.maps.push_back(gpu ? gpu->jpeg_error_levels(*pixels, request.quality)
                                  : jpeg_error_levels(*pixels, request.quality));
        field("jpeg.quality", request.quality);
        break;
    case Tool::noise:
        result.task = Task::manipulation;
        result.maps.push_back(gpu ? gpu->noise(*pixels) : noise_residual(*pixels));
        break;
    case Tool::difference:
        if (!reference_pixels) throw Error(ErrorCode::invalid_argument, "Open a decodable reference image.");
        result.task = Task::manipulation;
        if (reference) result.fields.push_back({"image.reference", reference->name(), {}});
        result.maps.push_back(gpu ? gpu->difference(*pixels, *reference_pixels) : difference(*pixels, *reference_pixels));
        break;
    case Tool::bit_plane:
    case Tool::extract_bits: {
        result.task = Task::hidden_data;
        field("pixel.channel", request.channel);
        field("pixel.bit", request.bit);
        const auto channel = static_cast<std::size_t>(request.channel);
        const auto bit = static_cast<unsigned>(request.bit);
        if (request.tool == Tool::bit_plane) {
            result.maps.push_back(bit_plane(*pixels, channel, bit));
            break;
        }
        const auto limit = static_cast<std::size_t>(std::clamp(request.byte_limit, 1, 4096));
        const auto data = extract_bits(*pixels, BitStreamOptions{
            .selection = {{channel, bit}},
            .order = request.column_major ? PixelOrder::column_major : PixelOrder::row_major,
            .packing = request.lsb_first ? BitPacking::least_significant_first : BitPacking::most_significant_first,
            .start_pixel = static_cast<std::size_t>(request.offset),
            .max_bytes = limit});
        field("stream.start_pixel", request.offset);
        field("stream.bytes", data.size());
        result.fields.push_back({"stream.order", request.column_major ? "column-major" : "row-major", {}});
        result.fields.push_back({"stream.packing", request.lsb_first ? "lsb-first" : "msb-first", {}});
        result.fields.push_back({"stream.hex", hex_preview(data), {}});
        std::string ascii;
        ascii.reserve(data.size());
        for (auto byte : data) ascii += byte >= 32 && byte <= 126 ? static_cast<char>(byte) : '.';
        result.fields.push_back({"stream.ascii", std::move(ascii), {}});
        break;
    }
    case Tool::spectrum: {
        auto spectral = analyze_frequency(*pixels, static_cast<std::size_t>(request.fft_side));
        result.maps.push_back(std::move(spectral.log_spectrum));
        field("fft.max_side", request.fft_side);
        for (std::size_t i = 0; i < spectral.radial_power.size(); ++i)
            result.fields.push_back({"frequency.band." + std::to_string(i), std::to_string(spectral.radial_power[i]), {}});
        break;
    }
    case Tool::repeated_blocks: {
        result.task = Task::manipulation;
        const auto matches = repeated_blocks(*pixels, static_cast<std::size_t>(request.block_side),
                                             static_cast<std::size_t>(request.match_limit));
        field("blocks.side", request.block_side);
        field("blocks.matches", matches.size());
        for (std::size_t i = 0; i < matches.size(); ++i) {
            const auto key = std::to_string(i + 1);
            result.findings.push_back({"block." + key + ".a", "Repeated block " + key + " (A)", matches[i].first, {}, {}});
            result.findings.push_back({"block." + key + ".b", "Repeated block " + key + " (B)", matches[i].second, {}, {}});
        }
        break;
    }
    case Tool::jpeg_sweep: {
        auto sweep = sweep_jpeg_recompression(*pixels, request.qualities);
        result.maps = {std::move(sweep.best_quality), std::move(sweep.error_spread)};
        for (std::size_t i = 0; i < request.qualities.size(); ++i)
            result.fields.push_back({"jpeg.mean_error." + std::to_string(request.qualities[i]), std::to_string(sweep.mean_error[i]), {}});
        break;
    }
    case Tool::gpu_tiles: {
        if (!runtime.gpu) throw Error(ErrorCode::unavailable, "Vulkan compute is not configured.");
        auto tiles = runtime.gpu->tile_statistics(*pixels, static_cast<std::size_t>(request.tile_side));
        field("tile.side", tiles.tile_side);
        result.maps.push_back(std::move(tiles.mean));
        result.maps.push_back(std::move(tiles.variance));
        result.maps.push_back(std::move(tiles.minimum));
        result.maps.push_back(std::move(tiles.maximum));
        break;
    }
    case Tool::installed:
    case Tool::filters:
    case Tool::shader: break;
    }
    if (gpu || request.tool == Tool::gpu_tiles)
        result.fields.push_back({"gpu.device", std::string(runtime.gpu->device_name()), {}});
    Report report{image.name(), image.digest(), image.format(), image.bytes().size(), {}};
    report.results.push_back(std::move(result));
    return report;
}

} // namespace cyimagelab::app
