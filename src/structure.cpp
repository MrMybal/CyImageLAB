#include "detail.hpp"

#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>

namespace cyimagelab {
namespace {

using Bytes = std::span<const std::uint8_t>;

std::string as_string(Bytes bytes) {
    return {bytes.begin(), bytes.end()};
}

void add_field(FileInspection& result, std::string name, std::string value, ByteRange bytes) {
    result.fields.push_back({std::move(name), std::move(value), bytes});
}

void add_segment(FileInspection& result, const Limits& limits, Segment segment) {
    if (result.segments.size() >= limits.max_segments) {
        throw Error(ErrorCode::limit, "The file exceeds the segment inspection limit.");
    }
    result.segments.push_back(std::move(segment));
}

constexpr auto make_crc_table() {
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t value = 0; value < table.size(); ++value) {
        auto remainder = value;
        for (auto bit = 0; bit < 8; ++bit) {
            remainder = (remainder >> 1) ^ ((remainder & 1) ? 0xedb88320u : 0u);
        }
        table[value] = remainder;
    }
    return table;
}

std::uint32_t crc32(Bytes bytes) {
    static constexpr auto table = make_crc_table();
    auto crc = std::uint32_t{0xffffffffu};
    for (auto byte : bytes) crc = (crc >> 8) ^ table[(crc ^ byte) & 0xff];
    return ~crc;
}

void png_text(Bytes data, std::size_t offset, std::string_view type, FileInspection& result) {
    const auto separator = std::find(data.begin(), data.end(), 0);
    const auto keyword_length = static_cast<std::size_t>(separator - data.begin());
    if (separator == data.end() || keyword_length == 0 || keyword_length > 79) {
        result.warnings.push_back("Invalid PNG text keyword.");
        return;
    }
    const auto keyword = as_string(data.first(keyword_length));
    auto text_pos = keyword_length + 1;
    if (type == "iTXt") {
        if (data.size() - text_pos < 2 || data[text_pos] > 1 || data[text_pos + 1] != 0) {
            result.warnings.push_back("Invalid PNG international text header.");
            return;
        }
        if (data[text_pos] != 0) {
            add_field(result, "PNG." + keyword, "[compressed iTXt]", {offset, data.size()});
            return;
        }
        text_pos += 2;
        for (auto field = 0; field < 2; ++field) {
            const auto end = std::find(data.begin() + text_pos, data.end(), 0);
            if (end == data.end()) {
                result.warnings.push_back("Truncated PNG international text header.");
                return;
            }
            text_pos = static_cast<std::size_t>(end - data.begin()) + 1;
        }
    }
    if (type == "zTXt") {
        add_field(result, "PNG." + keyword, "[compressed zTXt]", {offset, data.size()});
        return;
    }
    constexpr std::size_t max_text = 64 * 1024;
    if (data.size() - text_pos > max_text) {
        result.warnings.push_back("PNG text display limited to the first 65536 bytes.");
    }
    const auto text = data.subspan(text_pos, std::min(data.size() - text_pos, max_text));
    add_field(result, "PNG." + keyword, as_string(text), {offset + text_pos, data.size() - text_pos});
}

void record_end(FileInspection& result, Bytes bytes, std::size_t end) {
    if (end < bytes.size()) result.trailing = ByteRange{end, bytes.size() - end};
}

FileInspection inspect_png(Bytes bytes, const Limits& limits) {
    FileInspection result;
    add_segment(result, limits, {"PNG signature", {0, 8}, std::nullopt});
    for (std::size_t pos = 8; bytes.size() - pos >= 12;) {
        const auto size = std::size_t{detail::be32(bytes, pos)};
        if (size > bytes.size() - pos - 12) {
            result.warnings.push_back("PNG chunk extends beyond the file.");
            return result;
        }
        const auto type = as_string(bytes.subspan(pos + 4, 4));
        const auto data = bytes.subspan(pos + 8, size);
        const auto checksum = crc32(bytes.subspan(pos + 4, size + 4)) == detail::be32(bytes, pos + 8 + size);
        add_segment(result, limits, {type, {pos, size + 12}, checksum});
        if (!checksum) result.warnings.push_back("PNG chunk CRC mismatch at " + std::to_string(pos) + ".");

        if (pos == 8 && type != "IHDR") result.warnings.push_back("PNG does not start with IHDR.");
        if (type == "IHDR" && size == 13) {
            add_field(result, "PNG.Width", std::to_string(detail::be32(data, 0)), {pos + 8, 4});
            add_field(result, "PNG.Height", std::to_string(detail::be32(data, 4)), {pos + 12, 4});
            add_field(result, "PNG.BitDepth", std::to_string(data[8]), {pos + 16, 1});
            add_field(result, "PNG.ColorType", std::to_string(data[9]), {pos + 17, 1});
        } else if (type == "tEXt" || type == "iTXt" || type == "zTXt") {
            png_text(data, pos + 8, type, result);
        }
        pos += size + 12;
        if (type == "IEND" && size == 0) {
            record_end(result, bytes, pos);
            return result;
        }
    }
    result.warnings.push_back("PNG has no complete IEND chunk.");
    return result;
}

std::string jpeg_marker(std::uint8_t marker) {
    switch (marker) {
    case 0xd8: return "SOI";
    case 0xd9: return "EOI";
    case 0xda: return "SOS";
    case 0xdb: return "DQT";
    case 0xdd: return "DRI";
    case 0xc4: return "DHT";
    case 0xfe: return "COM";
    default:
        if (marker >= 0xe0 && marker <= 0xef) return "APP" + std::to_string(marker - 0xe0);
        std::ostringstream name;
        name << "FF" << std::hex << std::uppercase << static_cast<unsigned>(marker);
        return name.str();
    }
}

void jpeg_fields(Bytes data, std::size_t offset, std::uint8_t marker, FileInspection& result) {
    if (marker == 0xfe) add_field(result, "JPEG.Comment", as_string(data), {offset, data.size()});
    if (marker >= 0xc0 && marker <= 0xcf && marker != 0xc4 && marker != 0xc8 && marker != 0xcc &&
        data.size() >= 6) {
        add_field(result, "JPEG.Width", std::to_string(detail::be16(data, 3)), {offset + 3, 2});
        add_field(result, "JPEG.Height", std::to_string(detail::be16(data, 1)), {offset + 1, 2});
        add_field(result, "JPEG.Precision", std::to_string(data[0]), {offset, 1});
    }
    if (marker == 0xdb) {
        for (std::size_t pos = 0; pos < data.size();) {
            const auto precision = data[pos] >> 4;
            const auto size = std::size_t{1} + 64u * (precision + 1u);
            if (precision > 1 || size > data.size() - pos) {
                result.warnings.push_back("Invalid JPEG quantization table.");
                return;
            }
            std::string values;
            for (std::size_t entry = pos + 1; entry < pos + size; entry += precision + 1u) {
                if (!values.empty()) values += ',';
                values += std::to_string(precision ? detail::be16(data, entry) : data[entry]);
            }
            add_field(result, "JPEG.Quantization." + std::to_string(data[pos] & 0xf),
                      std::move(values), {offset + pos, size});
            pos += size;
        }
    }
    if (marker >= 0xe0 && marker <= 0xef && !data.empty()) {
        const auto value = as_string(data.first(std::min(std::size_t{32}, data.size())));
        for (std::string_view id : {"Exif", "http://ns.adobe.com/xap/1.0/", "JFIF", "ICC_PROFILE", "MPF",
                                    "Photoshop 3.0", "JP"}) {
            if (value.starts_with(id)) {
                add_field(result, "JPEG." + jpeg_marker(marker) + ".Identifier", std::string(id),
                          {offset, id.size()});
                return;
            }
        }
    }
}

FileInspection inspect_jpeg(Bytes bytes, const Limits& limits) {
    FileInspection result;
    add_segment(result, limits, {"SOI", {0, 2}, std::nullopt});
    auto pos = std::size_t{2};
    auto scan = false;
    std::size_t scan_start = 0;
    while (pos < bytes.size()) {
        const auto start = pos;
        if (bytes[pos++] != 0xff) {
            if (scan) continue;
            result.warnings.push_back("Unexpected byte outside JPEG scan data.");
            return result;
        }
        while (pos < bytes.size() && bytes[pos] == 0xff) ++pos;
        if (pos == bytes.size()) break;
        const auto marker = bytes[pos++];
        if (scan && (marker == 0 || (marker >= 0xd0 && marker <= 0xd7))) continue;
        if (scan && start > scan_start)
            add_segment(result, limits, {"JPEG scan data", {scan_start, start - scan_start}, {}});
        scan = false;
        if (marker == 0xd9 || marker == 0x01) {
            add_segment(result, limits, {jpeg_marker(marker), {start, pos - start}, std::nullopt});
            if (marker == 0xd9) {
                record_end(result, bytes, pos);
                return result;
            }
            continue;
        }
        if (marker == 0 || (marker >= 0xd0 && marker <= 0xd8) || bytes.size() - pos < 2) {
            result.warnings.push_back("Invalid or truncated JPEG marker.");
            return result;
        }
        const auto length = std::size_t{detail::be16(bytes, pos)};
        if (length < 2 || length > bytes.size() - pos) {
            result.warnings.push_back("Invalid or truncated JPEG segment length.");
            return result;
        }
        add_segment(result, limits, {jpeg_marker(marker), {start, pos + length - start}, std::nullopt});
        jpeg_fields(bytes.subspan(pos + 2, length - 2), pos + 2, marker, result);
        pos += length;
        scan = marker == 0xda;
        if (scan) scan_start = pos;
    }
    if (scan && scan_start < bytes.size())
        add_segment(result, limits, {"JPEG scan data", {scan_start, bytes.size() - scan_start}, {}});
    result.warnings.push_back("JPEG has no complete EOI marker.");
    return result;
}

std::uint32_t little(Bytes bytes) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i) value |= std::uint32_t(bytes[i]) << (8 * i);
    return value;
}

FileInspection inspect_webp(Bytes bytes, const Limits& limits) {
    FileInspection result;
    add_segment(result, limits, {"WebP RIFF header", {0, 12}, {}});
    const auto size = std::uint64_t(little(bytes.subspan(4, 4))) + 8;
    add_field(result, "WebP.ContainerSize", std::to_string(size), {4, 4});
    if (size < 12) {
        result.warnings.push_back("WebP RIFF size is smaller than its header.");
        return result;
    }
    const auto end = static_cast<std::size_t>(std::min<std::uint64_t>(size, bytes.size()));
    if (size > bytes.size()) result.warnings.push_back("WebP RIFF container extends beyond the file.");
    std::size_t pos = 12;
    while (end - pos >= 8) {
        const auto type = as_string(bytes.subspan(pos, 4));
        const auto payload = little(bytes.subspan(pos + 4, 4));
        const auto padded = std::uint64_t(payload) + (payload & 1u);
        if (padded > end - pos - 8) {
            result.warnings.push_back("WebP chunk extends beyond the RIFF boundary.");
            return result;
        }
        const auto length = static_cast<std::size_t>(padded) + 8;
        add_segment(result, limits, {type, {pos, length}, {}});
        if ((payload & 1u) && bytes[pos + length - 1] != 0)
            result.warnings.push_back("WebP chunk has a nonzero padding byte at " + std::to_string(pos + length - 1) + ".");
        if (type == "VP8X" && payload == 10) {
            add_field(result, "WebP.Width", std::to_string(little(bytes.subspan(pos + 12, 3)) + 1), {pos + 12, 3});
            add_field(result, "WebP.Height", std::to_string(little(bytes.subspan(pos + 15, 3)) + 1), {pos + 15, 3});
        }
        pos += length;
    }
    if (pos != end) result.warnings.push_back("WebP has an incomplete chunk header.");
    if (size <= bytes.size()) record_end(result, bytes, end);
    return result;
}

bool skip_gif_subblocks(Bytes bytes, std::size_t& pos) {
    while (pos < bytes.size()) {
        const auto size = bytes[pos++];
        if (!size) return true;
        if (size > bytes.size() - pos) break;
        pos += size;
    }
    return false;
}

FileInspection inspect_gif(Bytes bytes, const Limits& limits) {
    FileInspection result;
    add_segment(result, limits, {"GIF header", {0, 6}, {}});
    if (bytes.size() < 13) {
        result.warnings.push_back("GIF has an incomplete logical screen descriptor.");
        return result;
    }
    add_segment(result, limits, {"GIF screen descriptor", {6, 7}, {}});
    add_field(result, "GIF.Width", std::to_string(little(bytes.subspan(6, 2))), {6, 2});
    add_field(result, "GIF.Height", std::to_string(little(bytes.subspan(8, 2))), {8, 2});
    std::size_t pos = 13;
    const auto palette = [&](std::uint8_t flags, const char* type) {
        if (!(flags & 0x80)) return true;
        const auto size = std::size_t{3} << ((flags & 7) + 1);
        if (size > bytes.size() - pos) {
            result.warnings.push_back("GIF color table extends beyond the file.");
            return false;
        }
        add_segment(result, limits, {type, {pos, size}, {}});
        pos += size;
        return true;
    };
    if (!palette(bytes[10], "GIF global palette")) return result;
    while (pos < bytes.size()) {
        const auto start = pos;
        switch (bytes[pos++]) {
        case 0x3b:
            add_segment(result, limits, {"GIF trailer", {start, 1}, {}});
            record_end(result, bytes, pos);
            return result;
        case 0x21: {
            if (pos == bytes.size()) break;
            const auto label = bytes[pos++];
            if (!skip_gif_subblocks(bytes, pos)) break;
            const auto type = label == 0xf9 ? "GIF frame control" : label == 0xfe ? "GIF comment" :
                              label == 0xff ? "GIF application extension" : "GIF extension";
            add_segment(result, limits, {type, {start, pos - start}, {}});
            continue;
        }
        case 0x2c: {
            if (bytes.size() - pos < 9) break;
            add_segment(result, limits, {"GIF image descriptor", {start, 10}, {}});
            const auto flags = bytes[pos + 8];
            pos += 9;
            if (!palette(flags, "GIF local palette")) return result;
            const auto data = pos;
            if (pos == bytes.size()) break;
            ++pos; // Minimum LZW code size.
            if (!skip_gif_subblocks(bytes, pos)) break;
            add_segment(result, limits, {"GIF image data", {data, pos - data}, {}});
            continue;
        }
        default:
            result.warnings.push_back("Unexpected byte between GIF blocks.");
            return result;
        }
        result.warnings.push_back("GIF has an incomplete data block.");
        return result;
    }
    result.warnings.push_back("GIF has no trailer.");
    return result;
}

} // namespace

FileInspection inspect_file(const Image& image, Limits limits) {
    if (image.bytes().size() > limits.max_file_bytes) {
        throw Error(ErrorCode::limit, "The image exceeds the byte limit.");
    }
    switch (image.format()) {
    case ImageFormat::png: return inspect_png(image.bytes(), limits);
    case ImageFormat::jpeg: return inspect_jpeg(image.bytes(), limits);
    case ImageFormat::webp: return inspect_webp(image.bytes(), limits);
    case ImageFormat::gif: return inspect_gif(image.bytes(), limits);
    default: throw Error(ErrorCode::unsupported, "Structured parsing is available for PNG, JPEG, WebP and GIF.");
    }
}

} // namespace cyimagelab
