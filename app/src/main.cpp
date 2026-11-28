#include "desktop.hpp"

#include <cyui/CyUI.h>
#include <cyimagelab/ui/workspace.hpp>

#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <shellapi.h>
#include <wrl/client.h>

#include <algorithm>
#include <utility>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
namespace fs = std::filesystem;
namespace app = cyimagelab::app;
using Microsoft::WRL::ComPtr;

static_assert(CYUI_VERSION_NUM >= 10300, "CyImageLab requires CyUI 1.3.0 or newer.");

constexpr wchar_t window_class[] = L"CyImageLab.Desktop";

struct WindowEvents {
    UINT width = 0, height = 0;
    float dpi = 0;
    fs::path dropped;
    bool close_requested = false;
};

LRESULT CALLBACK window_proc(HWND window, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (msg == WM_NCCREATE) {
        const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
    }
    auto* events = reinterpret_cast<WindowEvents*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (ImGui_ImplWin32_WndProcHandler(window, msg, wparam, lparam)) return 1;
    switch (msg) {
    case WM_SIZE:
        if (events && wparam != SIZE_MINIMIZED) {
            events->width = LOWORD(lparam);
            events->height = HIWORD(lparam);
        }
        return 0;
    case WM_DPICHANGED:
        if (events) events->dpi = static_cast<float>(HIWORD(wparam)) / 96.0f;
        if (const auto* rect = reinterpret_cast<const RECT*>(lparam)) {
            SetWindowPos(window, nullptr, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return 0;
    case WM_GETMINMAXINFO:
        if (auto* info = reinterpret_cast<MINMAXINFO*>(lparam)) {
            const auto dpi = GetDpiForWindow(window);
            info->ptMinTrackSize = {MulDiv(620, dpi ? dpi : 96, 96), MulDiv(500, dpi ? dpi : 96, 96)};
        }
        return 0;
    case WM_DROPFILES: {
        const auto drop = reinterpret_cast<HDROP>(wparam);
        const auto size = DragQueryFileW(drop, 0, nullptr, 0);
        if (events && size) {
            try {
                std::wstring path(size + 1, L'\0');
                if (DragQueryFileW(drop, 0, path.data(), size + 1) == size) {
                    path.resize(size);
                    events->dropped = std::move(path);
                }
            } catch (const std::exception&) {}
        }
        DragFinish(drop);
        return 0;
    }
    case WM_SYSCOMMAND:
        if ((wparam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_CLOSE:
        if (events) {
            events->close_requested = true;
            return 0;
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, wparam, lparam);
}

class Window {
public:
    Window(HINSTANCE instance, WindowEvents& events) : instance_(instance) {
        WNDCLASSEXW cls{};
        cls.cbSize = sizeof(cls);
        cls.style = CS_CLASSDC;
        cls.lpfnWndProc = window_proc;
        cls.hInstance = instance;
        cls.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cls.lpszClassName = window_class;
        if (!RegisterClassExW(&cls)) throw std::runtime_error("Could not register the application window.");
        RECT area{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
        const auto width = std::min<LONG>(1440, area.right - area.left);
        const auto height = std::min<LONG>(900, area.bottom - area.top);
        handle = CreateWindowExW(0, window_class, L"CyImageLab", WS_OVERLAPPEDWINDOW,
            area.left + (area.right - area.left - width) / 2, area.top + (area.bottom - area.top - height) / 2,
            width, height, nullptr, nullptr, instance, &events);
        if (!handle) {
            UnregisterClassW(window_class, instance_);
            throw std::runtime_error("Could not create the application window.");
        }
        DragAcceptFiles(handle, TRUE);
    }
    ~Window() {
        if (IsWindow(handle)) DestroyWindow(handle);
        UnregisterClassW(window_class, instance_);
    }
    HWND handle = nullptr;
private:
    HINSTANCE instance_;
};

struct Renderer {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> swap_chain;
    ComPtr<ID3D11RenderTargetView> target;

    explicit Renderer(HWND window) {
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount = 2;
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = window;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        const auto create = [&](D3D_DRIVER_TYPE type) {
            return D3D11CreateDeviceAndSwapChain(nullptr, type, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
                &desc, swap_chain.ReleaseAndGetAddressOf(), device.ReleaseAndGetAddressOf(), nullptr,
                context.ReleaseAndGetAddressOf());
        };
        if (FAILED(create(D3D_DRIVER_TYPE_HARDWARE)) && FAILED(create(D3D_DRIVER_TYPE_WARP))) {
            throw std::runtime_error("Could not initialize Direct3D 11.");
        }
        create_target();
    }

    void create_target() {
        ComPtr<ID3D11Texture2D> buffer;
        if (FAILED(swap_chain->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf())))
            || FAILED(device->CreateRenderTargetView(buffer.Get(), nullptr, target.ReleaseAndGetAddressOf()))) {
            throw std::runtime_error("Could not create the render target.");
        }
    }

    void resize(UINT width, UINT height) {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        target.Reset();
        if (FAILED(swap_chain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0))) {
            throw std::runtime_error("Could not resize the render target.");
        }
        create_target();
    }

    void draw() {
        const ImVec4 background = ImGui::ColorConvertU32ToFloat4(cyui::palette().bg0);
        const float color[]{background.x, background.y, background.z, 1};
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        context->ClearRenderTargetView(target.Get(), color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (FAILED(swap_chain->Present(1, 0))) throw std::runtime_error("Direct3D could not present the window.");
    }
};

class UiContext {
public:
    UiContext(HWND window, const Renderer& renderer) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        if (!ImGui_ImplWin32_Init(window)) {
            ImGui::DestroyContext();
            throw std::runtime_error("Could not initialize the ImGui window backend.");
        }
        if (!ImGui_ImplDX11_Init(renderer.device.Get(), renderer.context.Get())) {
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
            throw std::runtime_error("Could not initialize the ImGui render backend.");
        }
        cyui::Config style;
        style.dpiScale = ImGui_ImplWin32_GetDpiScaleForHwnd(window);
        cyui::apply(style);
        cyui::loadFonts();
        cyimagelab::ui::register_translations();
    }
    ~UiContext() {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
    }
};

int run(HINSTANCE instance, int show, const app::AppConfig& config, const fs::path& source, app::Installer& installer,
        std::optional<app::Installer::Reply> startup, std::string updated_from, bool smoke) {
    ImGui_ImplWin32_EnableDpiAwareness();
    WindowEvents events;
    const Window window(instance, events);
    Renderer renderer(window.handle);
    const UiContext ui(window.handle, renderer);
    app::Desktop desktop(window.handle, renderer.device.Get(), config, installer, std::move(startup), std::move(updated_from));
    if (!source.empty()) desktop.open(source);
    ShowWindow(window.handle, show);
    UpdateWindow(window.handle);

    unsigned rendered_frames = 0;
    for (;;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return static_cast<int>(msg.wParam);
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (std::exchange(events.close_requested, false) && desktop.prepare_close()) return 0;
        if (!events.dropped.empty()) {
            desktop.open(events.dropped);
            events.dropped.clear();
        }
        if (IsIconic(window.handle)) {
            desktop.poll_installer();
            MsgWaitForMultipleObjectsEx(0, nullptr, 250, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            continue;
        }
        if (events.width && events.height) {
            renderer.resize(events.width, events.height);
            events.width = events.height = 0;
        }
        if (events.dpi > 0) {
            cyui::applyDpi(events.dpi);
            events.dpi = 0;
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        desktop.draw();
        cyui::renderNotifications();
        ImGui::Render();
        renderer.draw();
        desktop.poll_installer();
        if (smoke && ++rendered_frames >= 120) return 0;
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    try {
        int argc = 0;
        const auto release = [](wchar_t** value) { LocalFree(value); };
        const std::unique_ptr<wchar_t*, decltype(release)> argv(CommandLineToArgvW(GetCommandLineW(), &argc), release);
        fs::path config, source;
        std::string updated_from;
        bool smoke = false;
        if (!argv) throw std::runtime_error("Could not read the command line.");
        for (int i = 1; i < argc; ++i) {
            const auto argument = std::wstring_view(argv.get()[i]);
            if (argument == L"--config" && i + 1 < argc) config = argv.get()[++i];
            else if (argument == L"--smoke-test") smoke = true;
            else if (argument == L"--cy-updated-from" && i + 1 < argc)
                updated_from = app::path_utf8(fs::path(argv.get()[++i]));
            else if (!argument.starts_with(L"--") && source.empty()) source = argument;
            else throw std::runtime_error("Usage: CyImageLab [--config FILE] [--cy-updated-from VERSION] [IMAGE]");
        }
        app::Installer installer;
        auto startup = installer.startup();
        if (startup && startup->code == 103 && installer.show_window(true, startup->message)) return 0;
        return run(instance, show, app::load_config(config), source, installer, std::move(startup), std::move(updated_from), smoke);
    } catch (const std::exception& error) {
        const std::string_view utf8 = error.what();
        try {
            const auto message = fs::path(std::u8string(utf8.begin(), utf8.end())).wstring();
            MessageBoxW(nullptr, message.c_str(), L"CyImageLab", MB_OK | MB_ICONERROR);
        } catch (const std::exception&) {
            MessageBoxA(nullptr, error.what(), "CyImageLab", MB_OK | MB_ICONERROR);
        }
        return 1;
    }
}
