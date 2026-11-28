#include "services.hpp"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>
#include <limits>

namespace cyimagelab::app {
std::shared_ptr<const Decoder> make_wic_decoder() { return {}; }

namespace {
std::string png_bytes(std::size_t width, std::size_t height, std::span<const std::uint8_t> rgba) {
    constexpr auto maximum = static_cast<std::size_t>(std::numeric_limits<int>::max());
    if (!width || !height || width > maximum / 4 || height > maximum || width > maximum / height / 4 || rgba.size() != width * height * 4)
        throw Error(ErrorCode::invalid_argument, "Invalid RGBA image for PNG encoding.");
    struct Output { std::string bytes; bool failed = false; } output;
    const auto append = [](void* context, void* data, int size) {
        auto& result = *static_cast<Output*>(context);
        try { if (!result.failed) result.bytes.append(static_cast<const char*>(data), static_cast<std::size_t>(size)); }
        catch (...) { result.failed = true; }
    };
    if (!stbi_write_png_to_func(append, &output, static_cast<int>(width), static_cast<int>(height), 4, rgba.data(), static_cast<int>(width * 4)) || output.failed)
        throw Error(ErrorCode::io, "Could not encode the PNG image.");
    return std::move(output.bytes);
}
}

std::string encode_png_base64(std::size_t width, std::size_t height, std::span<const std::uint8_t> rgba) {
    const auto bytes = png_bytes(width, height, rgba);
    if (bytes.size() > 16 * 1024 * 1024) throw Error(ErrorCode::limit, "The encoded PNG exceeds the attachment limit.");
    constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string output;
    output.reserve((bytes.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const auto a = static_cast<unsigned char>(bytes[i]);
        const auto b = i + 1 < bytes.size() ? static_cast<unsigned char>(bytes[i + 1]) : 0;
        const auto c = i + 2 < bytes.size() ? static_cast<unsigned char>(bytes[i + 2]) : 0;
        output += alphabet[a >> 2]; output += alphabet[((a & 3) << 4) | (b >> 4)];
        output += i + 1 < bytes.size() ? alphabet[((b & 15) << 2) | (c >> 6)] : '=';
        output += i + 2 < bytes.size() ? alphabet[c & 63] : '=';
    }
    return output;
}
void save_png(const std::filesystem::path& path, std::size_t width, std::size_t height, std::span<const std::uint8_t> rgba) {
    save_file_bytes(path, png_bytes(width, height, rgba));
}
} // namespace cyimagelab::app
