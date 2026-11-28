#pragma once

#include <filesystem>
#include <memory>
#include <string_view>

#ifdef _WIN32
#include <windows.h>
#include <d3d11.h>
#include <wrl/client.h>
#else
struct SDL_Window;
#endif

namespace cyimagelab::app {
#ifdef _WIN32
using NativeWindow = HWND;
using NativeRenderer = ID3D11Device;
using PreviewTexture = Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>;
#else
using NativeWindow = SDL_Window*;
using NativeRenderer = void;
class PreviewTexture {
public:
    PreviewTexture() = default;
    explicit PreviewTexture(unsigned int);
    void Reset() { value_.reset(); }
    [[nodiscard]] void* Get() const;
    explicit operator bool() const { return bool(value_); }
private:
    std::shared_ptr<unsigned int> value_;
};
#endif

// Open an encoded URI or local path through the platform's registered handler.
[[nodiscard]] bool open_external(std::string_view);
[[nodiscard]] bool open_external(const std::filesystem::path&);
void request_window_close(NativeWindow);
// 1 = save, 0 = discard, -1 = cancel.
[[nodiscard]] int confirm_save(NativeWindow, std::string_view question);
} // namespace cyimagelab::app
