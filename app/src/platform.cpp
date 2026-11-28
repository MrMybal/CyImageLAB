#include "platform.hpp"
#include "services.hpp"
#include <cyui/Locale.h>

#ifdef _WIN32
#include <shellapi.h>
#else
#include <SDL.h>
#include <SDL_opengl.h>
#endif

namespace cyimagelab::app {
#ifndef _WIN32
PreviewTexture::PreviewTexture(unsigned int texture)
    : value_(new unsigned int(texture), [](unsigned int* value) { glDeleteTextures(1, value); delete value; }) {}
void* PreviewTexture::Get() const {
    return reinterpret_cast<void*>(value_ ? static_cast<std::uintptr_t>(*value_) : 0);
}
#endif

bool open_external(std::string_view uri) {
#ifdef _WIN32
    const auto value = utf8_path(uri).wstring();
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", value.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
#else
    return SDL_OpenURL(std::string(uri).c_str()) == 0;
#endif
}
bool open_external(const std::filesystem::path& path) {
#ifdef _WIN32
    return open_external(std::string_view(path_utf8(path)));
#else
    // URI-encode UTF-8 bytes. Keep path separators and the file URI prefix intact.
    std::string uri = "file://";
    constexpr char hex[] = "0123456789ABCDEF";
    for (const unsigned char byte : path_utf8(std::filesystem::absolute(path))) {
        if ((byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
            (byte >= '0' && byte <= '9') || byte == '/' || byte == '-' || byte == '_' || byte == '.' || byte == '~') uri += char(byte);
        else { uri += '%'; uri += hex[byte >> 4]; uri += hex[byte & 15]; }
    }
    return open_external(std::string_view(uri));
#endif
}
void request_window_close(NativeWindow window) {
#ifdef _WIN32
    PostMessageW(window, WM_CLOSE, 0, 0);
#else
    SDL_Event event{};
    event.type = SDL_WINDOWEVENT;
    event.window.windowID = SDL_GetWindowID(window);
    event.window.event = SDL_WINDOWEVENT_CLOSE;
    SDL_PushEvent(&event);
#endif
}
int confirm_save(NativeWindow window, std::string_view question) {
#ifdef _WIN32
    const auto text = utf8_path(question).wstring();
    const auto answer = MessageBoxW(window, text.c_str(), L"CyImageLab", MB_YESNOCANCEL | MB_ICONQUESTION);
    return answer == IDYES ? 1 : answer == IDNO ? 0 : -1;
#else
    const bool french = cyui::locale() == "fr";
    const SDL_MessageBoxButtonData buttons[] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, french ? "Enregistrer" : "Save"},
        {0, 0, french ? "Ignorer" : "Discard"},
        {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, -1, french ? "Annuler" : "Cancel"}
    };
    const auto text = std::string(question);
    const SDL_MessageBoxData data{SDL_MESSAGEBOX_INFORMATION, window, "CyImageLab", text.c_str(), 3, buttons, nullptr};
    int answer = -1;
    return SDL_ShowMessageBox(&data, &answer) == 0 ? answer : -1;
#endif
}
} // namespace cyimagelab::app
