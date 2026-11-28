#include "detail.hpp"

#include <picosha2.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <utility>

namespace cyimagelab {
namespace {

bool matches(std::span<const std::uint8_t> bytes, std::size_t pos, std::string_view magic) noexcept {
    return pos <= bytes.size() && magic.size() <= bytes.size() - pos &&
           std::equal(magic.begin(), magic.end(), bytes.begin() + pos,
                      [](char character, std::uint8_t byte) {
                          return static_cast<std::uint8_t>(character) == byte;
                      });
}

bool brand(std::span<const std::uint8_t> bytes, std::string_view value) noexcept {
    if (matches(bytes, 8, value)) {
        return true;
    }
    const auto end = std::min({bytes.size(), std::size_t{256}, std::size_t{detail::be32(bytes, 0)}});
    for (auto position = std::size_t{16}; position + 4 <= end; position += 4) {
        if (matches(bytes, position, value)) {
            return true;
        }
    }
    return false;
}

} // namespace

Error::Error(ErrorCode code, std::string message)
    : std::runtime_error(std::move(message)), code_(code) {}

std::string_view format_name(ImageFormat format) noexcept {
    static constexpr std::array names{
        "unknown", "jpeg", "png", "gif", "bmp", "tiff", "webp", "avif", "heif", "jpeg2000",
        "jpegxl", "openexr", "hdr", "psd", "ico", "dds", "pnm", "svg", "tga", "camera-raw", "other"
    };
    const auto index = static_cast<std::size_t>(format);
    return index < names.size() ? names[index] : names.front();
}

ImageFormat identify(std::span<const std::uint8_t> bytes) noexcept {
    using F = ImageFormat;
    if (matches(bytes, 0, "\xFF\xD8\xFF")) return F::jpeg;
    if (matches(bytes, 0, "\x89PNG\r\n\x1a\n")) return F::png;
    if (matches(bytes, 0, "GIF87a") || matches(bytes, 0, "GIF89a")) return F::gif;
    if (matches(bytes, 0, "BM")) return F::bmp;
    if (matches(bytes, 0, "RIFF") && matches(bytes, 8, "WEBP")) return F::webp;
    if (matches(bytes, 0, "FUJIFILMCCD-RAW") || matches(bytes, 0, "IIRO") ||
        (matches(bytes, 0, std::string_view{"II*\0", 4}) && matches(bytes, 8, "CR\x02"))) {
        return F::camera_raw;
    }
    if (matches(bytes, 0, std::string_view{"II*\0", 4}) ||
        matches(bytes, 0, std::string_view{"MM\0*", 4}) ||
        matches(bytes, 0, std::string_view{"II+\0", 4}) ||
        matches(bytes, 0, std::string_view{"MM\0+", 4})) return F::tiff;
    if (bytes.size() >= 16 && matches(bytes, 4, "ftyp")) {
        if (brand(bytes, "avif") || brand(bytes, "avis")) return F::avif;
        if (brand(bytes, "crx ")) return F::camera_raw;
        if (brand(bytes, "heic") || brand(bytes, "heix") || brand(bytes, "hevc") ||
            brand(bytes, "hevx") || brand(bytes, "mif1") || brand(bytes, "msf1")) return F::heif;
    }
    if (matches(bytes, 0, std::string_view{"\0\0\0\x0cjP  \r\n\x87\n", 12}) ||
        matches(bytes, 0, "\xff\x4f\xff\x51")) return F::jpeg2000;
    if (matches(bytes, 0, std::string_view{"\0\0\0\x0cJXL \r\n\x87\n", 12}) ||
        matches(bytes, 0, "\xff\x0a")) return F::jpegxl;
    if (matches(bytes, 0, "\x76\x2f\x31\x01")) return F::openexr;
    if (matches(bytes, 0, "#?RADIANCE") || matches(bytes, 0, "#?RGBE")) return F::hdr;
    if (matches(bytes, 0, "8BPS")) return F::psd;
    if (matches(bytes, 0, std::string_view{"\0\0\1\0", 4})) return F::ico;
    if (matches(bytes, 0, "DDS ")) return F::dds;
    if (bytes.size() >= 3 && bytes[0] == 'P' && bytes[1] >= '1' && bytes[1] <= '7' &&
        (bytes[2] == ' ' || bytes[2] == '\t' || bytes[2] == '\r' || bytes[2] == '\n')) return F::pnm;
    if (bytes.size() >= 26 && matches(bytes, bytes.size() - 18, std::string_view{"TRUEVISION-XFILE.\0", 18})) {
        return F::tga;
    }
    if (!bytes.empty()) {
        std::string_view prefix(reinterpret_cast<const char*>(bytes.data()), std::min(bytes.size(), std::size_t{512}));
        if (prefix.starts_with("\xef\xbb\xbf")) prefix.remove_prefix(3);
        const auto start = prefix.find_first_not_of(" \t\r\n");
        if (start != std::string_view::npos) {
            prefix.remove_prefix(start);
            if (prefix.starts_with("<svg") ||
                (prefix.starts_with("<?xml") && prefix.find("<svg") != std::string_view::npos)) return F::svg;
        }
    }
    return F::unknown;
}

std::string sha256(std::span<const std::uint8_t> bytes) {
    picosha2::hash256_one_by_one hash;
    if (!bytes.empty()) {
        hash.process(bytes.begin(), bytes.end());
    }
    hash.finish();
    return picosha2::get_hash_hex_string(hash);
}

Image::Image(std::vector<std::uint8_t> bytes, std::string name, Limits limits)
    : bytes_(std::move(bytes)), name_(std::move(name)), format_(ImageFormat::unknown) {
    if (bytes_.empty()) throw Error(ErrorCode::malformed, "The image is empty.");
    if (bytes_.size() > limits.max_file_bytes) throw Error(ErrorCode::limit, "The image exceeds the byte limit.");
    format_ = identify(bytes_);
    digest_ = sha256(bytes_);
}

Image Image::open(const std::filesystem::path& path, Limits limits) {
#ifdef _WIN32
    auto file_path = path;
    // Private MCP snapshots can exceed MAX_PATH after moving a portable installation.
    // Use the extended form locally without changing the name exposed in reports.
    auto absolute = std::filesystem::absolute(path).lexically_normal().make_preferred().native();
    if (absolute.size() >= 248 && !absolute.starts_with(L"\\\\?\\")) {
        file_path = absolute.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + absolute.substr(2) : L"\\\\?\\" + absolute;
    }
    std::ifstream file(file_path, std::ios::binary | std::ios::ate);
#else
    std::ifstream file(path, std::ios::binary | std::ios::ate);
#endif
    if (!file) throw Error(ErrorCode::io, "Cannot open the image file.");
    const auto length = file.tellg();
    if (length < 0) throw Error(ErrorCode::io, "Cannot determine the image file size.");
    if (static_cast<std::uintmax_t>(length) > limits.max_file_bytes ||
        static_cast<std::uintmax_t>(length) > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) {
        throw Error(ErrorCode::limit, "The image exceeds the byte limit.");
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(length));
    file.seekg(0);
    if ((!bytes.empty() && !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) ||
        file.peek() != std::char_traits<char>::eof() || file.bad()) {
        throw Error(ErrorCode::io, "Cannot read a consistent image file.");
    }

    const auto name = path.filename().u8string();
    return Image(std::move(bytes), std::string(name.begin(), name.end()), limits);
}

namespace detail {

std::uint16_t be16(std::span<const std::uint8_t> bytes, std::size_t pos) {
    return static_cast<std::uint16_t>((bytes[pos] << 8) | bytes[pos + 1]);
}

std::uint32_t be32(std::span<const std::uint8_t> bytes, std::size_t pos) {
    return (std::uint32_t{bytes[pos]} << 24) | (std::uint32_t{bytes[pos + 1]} << 16) |
           (std::uint32_t{bytes[pos + 2]} << 8) | bytes[pos + 3];
}

std::size_t sample_count(std::size_t width, std::size_t height, std::size_t channels, const Limits& limits) {
    if (width == 0 || height == 0 || channels == 0) {
        throw Error(ErrorCode::malformed, "Invalid image dimensions or channel count.");
    }
    if (width > limits.max_pixels / height || width * height > limits.max_samples / channels) {
        throw Error(ErrorCode::limit, "The decoded image exceeds the pixel or sample limit.");
    }
    return width * height * channels;
}

void validate_pixels(const Pixels& pixels, const Limits& limits) {
    const auto expected = sample_count(pixels.width, pixels.height, pixels.channels, limits);
    if (std::visit([](const auto& values) { return values.size(); }, pixels.samples) != expected ||
        (!pixels.channel_names.empty() && pixels.channel_names.size() != pixels.channels)) {
        throw Error(ErrorCode::malformed, "The decoder returned an inconsistent sample buffer.");
    }
}

} // namespace detail
} // namespace cyimagelab
