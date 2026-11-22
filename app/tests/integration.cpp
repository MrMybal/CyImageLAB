#include "../src/ai.hpp"
#include "../src/manual.hpp"

#include <windows.h>
#include <wincrypt.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <thread>

namespace {
namespace app = cyimagelab::app;
namespace fs = std::filesystem;
using app::Json;
using namespace std::chrono_literals;

void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

std::vector<std::uint8_t> png_bytes() {
    constexpr std::array<std::uint8_t, 16> rgba{255,0,0,255, 0,255,0,255, 0,0,255,255, 32,64,128,128};
    const auto encoded = app::encode_png_base64(2, 2, rgba);
    DWORD size = 0;
    check(CryptStringToBinaryA(encoded.c_str(), 0, CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr) != 0,
          "The attachment must contain valid base64.");
    std::vector<std::uint8_t> png(size);
    check(CryptStringToBinaryA(encoded.c_str(), 0, CRYPT_STRING_BASE64, png.data(), &size, nullptr, nullptr) != 0,
          "The attachment must decode.");
    return png;
}

struct NativeProcess {
    PROCESS_INFORMATION info{};
    ~NativeProcess() {
        if (info.hProcess) {
            if (WaitForSingleObject(info.hProcess, 0) == WAIT_TIMEOUT) TerminateProcess(info.hProcess, 1);
            CloseHandle(info.hProcess);
        }
        if (info.hThread) CloseHandle(info.hThread);
    }
};

void check_desktop(const fs::path& executable, const fs::path& config, const fs::path& image) {
    NativeProcess process;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    auto command = L"\"" + executable.wstring() + L"\" --config \"" + config.wstring()
        + L"\" \"" + image.wstring() + L"\"";
    check(CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                         nullptr, nullptr, &startup, &process.info) != 0, "Could not launch CyImageLab.");
    struct Search { DWORD pid; HWND found; };
    Search search{process.info.dwProcessId, nullptr};
    const auto find = [](HWND window, LPARAM data) -> BOOL {
        auto& result = *reinterpret_cast<Search*>(data);
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (pid != result.pid) return TRUE;
        wchar_t name[64]{};
        if (!GetClassNameW(window, name, 64) || std::wstring_view(name) != L"CyImageLab.Desktop") return TRUE;
        result.found = window;
        return FALSE;
    };
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    while (!search.found && std::chrono::steady_clock::now() < deadline) {
        EnumWindows(find, reinterpret_cast<LPARAM>(&search));
        if (!search.found) std::this_thread::sleep_for(50ms);
    }
    check(search.found != nullptr, "The application did not create its desktop window.");
    check(WaitForSingleObject(process.info.hProcess, 400) == WAIT_TIMEOUT && IsWindow(search.found),
          "The application failed during startup.");
    PostMessageW(search.found, WM_CLOSE, 0, 0);
    check(WaitForSingleObject(process.info.hProcess, 5000) == WAIT_OBJECT_0, "The application did not close.");
    DWORD status = 1;
    check(GetExitCodeProcess(process.info.hProcess, &status) != 0 && status == 0, "The application failed.");
}

void check_vision(const std::string& endpoint, const std::string& provider_id) {
    const auto config = app::load_config();
    const auto providers = app::vision_providers();
    for (const auto id : {"openai-compatible", "lmstudio", "llama.cpp", "openai", "anthropic", "openrouter", "ollama"})
        check(std::ranges::find(providers, id, &app::VisionProvider::id) != providers.end(), "A vision provider is missing.");
    const auto provider = std::ranges::find(providers, provider_id, &app::VisionProvider::id);
    check(provider != providers.end(), "Unknown fixture provider.");
    cyimagelab::Pixels pixels{8, 6, 4, std::vector<std::uint8_t>(8 * 6 * 4, 64)};
    pixels.frame = 3;
    const auto credential = provider->credential_required ? "CYIMAGELAB_TEST_VISION_KEY" : "";
    const auto result = app::describe_image(config, pixels,
        {*provider, "fixture-vision", endpoint, {}, credential, true}, {});
    check(result.status == cyimagelab::Status::completed && result.vision && result.vision->caption == "Deux pixels.",
          "The model response could not be displayed.");
    check(result.vision->annotations.size() == 1, "Invalid annotations were accepted.");
    check(result.vision->width == 8 && result.vision->height == 6 && result.vision->frame == 3,
          "The annotations lost their frame or source dimensions.");
    const auto& box = *result.vision->annotations[0].region;
    check(box.x == 4 && box.y == 0 && box.width == 4 && box.height == 3, "The annotation was not located correctly.");
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc == 4 && std::wstring_view(argv[1]) == L"--vision") {
            check_vision(app::path_utf8(argv[2]), app::path_utf8(argv[3]));
            return 0;
        }
        check(argc == 2, "Pass the desktop executable or --vision and a fixture endpoint.");
        wchar_t temporary[MAX_PATH]{};
        check(GetTempFileNameW(fs::temp_directory_path().c_str(), L"cil", 0, temporary) != 0,
              "Could not reserve the test directory name.");
        const fs::path directory = temporary;
        fs::remove(directory);
        fs::create_directory(directory);
        struct Cleanup {
            fs::path directory;
            ~Cleanup() {
                std::error_code ignored;
                fs::remove_all(directory, ignored);
            }
        } cleanup{directory};
        const auto settings = directory / "test.json";
        std::ofstream(settings) << "{}";
        const auto file = directory / L"référence.png";
        const auto png = png_bytes();
        std::ofstream image(file, std::ios::binary);
        image.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        image.close();
        check(static_cast<bool>(image), "Could not write the test image.");
        const auto source = cyimagelab::Image::open(file);
        const auto byte_export = directory / "signature.bin";
        app::save_byte_range(byte_export, source, {0, 8});
        std::ifstream block(byte_export, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(block)), {});
        check(bytes == std::string(reinterpret_cast<const char*>(png.data()), 8), "The byte export changed the data.");
        block.close();
        bool refused = false;
        try { app::save_byte_range(byte_export, source, {8, 8}); }
        catch (const std::runtime_error&) { refused = true; }
        check(refused, "The byte export overwrote an existing file.");
        const auto wic = app::make_wic_decoder()->decode(source, {});
        check(wic && wic->width == 2 && wic->height == 2 && wic->channels == 4, "WIC could not decode the test PNG.");
        auto options = app::load_config(settings);
        options.data["model_profiles"] = Json::array();
        app::save_config(options);
        check(app::load_config(settings).data == options.data, "Desktop settings did not persist.");
        const app::WorkspaceEngine runtime(options);
        app::ToolRequest request;
        request.tool = app::Tool::bit_plane;
        request.channel = 2;
        request.bit = 7;
        const auto bits = app::run_tool(runtime, request, source, &*wic, nullptr, nullptr);
        check(bits.results[0].maps[0].values == std::vector<float>{0, 0, 1, 1},
              "The manual bit-plane did not respect the selected channel and bit.");
        request.tool = app::Tool::difference;
        const auto difference = app::run_tool(runtime, request, source, &*wic, &source, &*wic);
        check(difference.results[0].maps[0].values == std::vector<float>{0, 0, 0, 0},
              "The manual difference did not use the selected reference.");
        const auto report = cyimagelab::Engine().analyze(source);
        const auto output = directory / "report.json";
        app::save_report(output, report, false);
        std::ifstream stream(output);
        const auto saved = Json::parse(stream);
        check(saved.at("sha256") == source.digest(), "The saved report refers to the wrong image.");
        check_desktop(argv[1], settings, file);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
