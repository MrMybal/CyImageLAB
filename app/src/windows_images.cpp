#include "services.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wincrypt.h>
#include <wrl/client.h>

#include <algorithm>

namespace cyimagelab::app {
namespace {
using Microsoft::WRL::ComPtr;

class ComApartment {
public:
    ComApartment() : result_(CoInitializeEx(nullptr, COINIT_MULTITHREADED)) {
        if (FAILED(result_) && result_ != RPC_E_CHANGED_MODE) {
            throw Error(ErrorCode::unavailable, "Could not initialize Windows imaging.");
        }
    }
    ~ComApartment() { if (SUCCEEDED(result_)) CoUninitialize(); }
private:
    HRESULT result_;
};

void check(HRESULT result, const char* error) {
    if (FAILED(result)) throw Error(ErrorCode::io, error);
}

ComPtr<IWICImagingFactory> factory() {
    ComPtr<IWICImagingFactory> result;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(result.GetAddressOf())), "Windows imaging is unavailable.");
    return result;
}

class WicDecoder final : public Decoder {
public:
    std::string_view id() const noexcept override { return "windows-imaging"; }
    std::vector<std::string> formats() const override { return {"wic-installed-codecs", "tiff", "ico"}; }

    std::optional<Pixels> decode(const Image& image, const DecodeOptions& options) const override {
        if (image.bytes().empty() || image.bytes().size() > MAXDWORD || options.frame > MAXUINT) return std::nullopt;
        ComApartment com;
        const auto imaging = factory();
        ComPtr<IWICStream> stream;
        check(imaging->CreateStream(&stream), "Could not open the Windows imaging stream.");
        check(stream->InitializeFromMemory(const_cast<BYTE*>(image.bytes().data()),
              static_cast<DWORD>(image.bytes().size())), "Could not access source bytes.");
        ComPtr<IWICBitmapDecoder> decoder;
        if (FAILED(imaging->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder))) {
            return std::nullopt;
        }
        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(decoder->GetFrame(static_cast<UINT>(options.frame), &frame))) return std::nullopt;
        UINT width = 0, height = 0;
        check(frame->GetSize(&width, &height), "Could not read the frame dimensions.");
        const auto& limits = options.limits;
        if (height == 0 || width == 0 || width > limits.max_pixels / height
            || width > limits.max_samples / height / 4 || width > MAXUINT / height / 4) {
            throw Error(ErrorCode::limit, "The Windows imaging frame exceeds the decoding limit.");
        }
        ComPtr<IWICFormatConverter> converter;
        check(imaging->CreateFormatConverter(&converter), "Could not create the Windows imaging converter.");
        check(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                    nullptr, 0.0, WICBitmapPaletteTypeCustom), "Could not convert the frame to RGBA.");
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(width) * height * 4);
        check(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(bytes.size()), bytes.data()),
              "Could not read the frame pixels.");
        return Pixels{width, height, 4, std::move(bytes), {"R", "G", "B", "A"}, options.frame, {},
                      std::string(format_name(image.format()))};
    }
};
} // namespace

std::shared_ptr<const Decoder> make_wic_decoder() {
    return std::make_shared<WicDecoder>();
}

namespace {

void write_png(IWICImagingFactory& imaging, IStream* stream, std::size_t width, std::size_t height,
               std::span<const std::uint8_t> rgba) {
    ComPtr<IWICBitmapEncoder> encoder;
    check(imaging.CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "Could not create a PNG encoder.");
    check(encoder->Initialize(stream, WICBitmapEncoderNoCache), "Could not initialize the PNG encoder.");
    ComPtr<IWICBitmapFrameEncode> frame;
    check(encoder->CreateNewFrame(&frame, nullptr), "Could not create a PNG frame.");
    check(frame->Initialize(nullptr), "Could not initialize the PNG frame.");
    check(frame->SetSize(static_cast<UINT>(width), static_cast<UINT>(height)), "Could not set the PNG dimensions.");
    auto format = GUID_WICPixelFormat32bppBGRA;
    check(frame->SetPixelFormat(&format), "Could not set the PNG pixel format.");
    if (!IsEqualGUID(format, GUID_WICPixelFormat32bppBGRA)) throw Error(ErrorCode::unsupported, "32-bit PNG is unavailable.");
    std::vector<BYTE> bgra(rgba.begin(), rgba.end());
    for (std::size_t offset = 0; offset < bgra.size(); offset += 4) std::swap(bgra[offset], bgra[offset + 2]);
    check(frame->WritePixels(static_cast<UINT>(height), static_cast<UINT>(width * 4),
          static_cast<UINT>(bgra.size()), bgra.data()), "Could not write the PNG pixels.");
    check(frame->Commit(), "Could not finish the PNG frame.");
    check(encoder->Commit(), "Could not finish the PNG file.");
}

void validate_png(std::size_t width, std::size_t height, std::span<const std::uint8_t> rgba) {
    if (width == 0 || height == 0 || width > MAXUINT / height / 4 || rgba.size() != width * height * 4) {
        throw Error(ErrorCode::invalid_argument, "Invalid RGBA image for PNG encoding.");
    }
}

} // namespace

void save_png(const std::filesystem::path& path, std::size_t width, std::size_t height, std::span<const std::uint8_t> rgba) {
    validate_png(width, height, rgba);
    ComApartment com;
    const auto imaging = factory();
    auto temporary = path;
    temporary += L".tmp";
    {
        ComPtr<IWICStream> stream;
        check(imaging->CreateStream(&stream), "Could not create the PNG file stream.");
        check(stream->InitializeFromFilename(temporary.c_str(), GENERIC_WRITE), "Could not create the PNG file.");
        write_png(*imaging.Get(), stream.Get(), width, height, rgba);
    }
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary, error);
        throw Error(ErrorCode::io, "Could not replace the PNG file.");
    }
}

std::string encode_png_base64(std::size_t width, std::size_t height, std::span<const std::uint8_t> rgba) {
    validate_png(width, height, rgba);
    ComApartment com;
    const auto imaging = factory();
    ComPtr<IStream> stream;
    check(CreateStreamOnHGlobal(nullptr, TRUE, &stream), "Could not allocate an image attachment.");
    write_png(*imaging.Get(), stream.Get(), width, height, rgba);
    STATSTG stat{};
    check(stream->Stat(&stat, STATFLAG_NONAME), "Could not read the PNG size.");
    if (stat.cbSize.QuadPart == 0 || stat.cbSize.QuadPart > 16 * 1024 * 1024) {
        throw Error(ErrorCode::limit, "The encoded PNG exceeds the attachment limit.");
    }
    std::vector<BYTE> png(static_cast<std::size_t>(stat.cbSize.QuadPart));
    ULONG read = 0;
    check(stream->Seek({}, STREAM_SEEK_SET, nullptr), "Could not rewind the PNG stream.");
    check(stream->Read(png.data(), static_cast<ULONG>(png.size()), &read), "Could not read the PNG data.");
    if (read != png.size()) throw Error(ErrorCode::io, "The PNG attachment is incomplete.");
    DWORD size = 0;
    constexpr auto flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    if (!CryptBinaryToStringA(png.data(), read, flags, nullptr, &size)) {
        throw Error(ErrorCode::io, "Could not encode the image attachment.");
    }
    std::string result(size, '\0');
    if (!CryptBinaryToStringA(png.data(), read, flags, result.data(), &size)) {
        throw Error(ErrorCode::io, "Could not encode the image attachment.");
    }
    result.resize(size); // On success the API excludes the terminal NUL.
    return result;
}

} // namespace cyimagelab::app
