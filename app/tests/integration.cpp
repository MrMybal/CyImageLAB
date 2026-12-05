#include "../src/ai.hpp"
#include "../src/case_file.hpp"
#include "../src/filters.hpp"
#include "../src/html_report.hpp"
#include "../src/manual.hpp"
#include "../src/processing_lab.hpp"
#include "../src/shader_lab.hpp"
#include "../src/structure_view.hpp"

#include <cyui/Core.h>
#include <cymodelhub/client.hpp>

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <future>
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
#ifdef _WIN32
    DWORD size = 0;
    check(CryptStringToBinaryA(encoded.c_str(), 0, CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr) != 0,
          "The attachment must contain valid base64.");
    std::vector<std::uint8_t> png(size);
    check(CryptStringToBinaryA(encoded.c_str(), 0, CRYPT_STRING_BASE64, png.data(), &size, nullptr, nullptr) != 0,
          "The attachment must decode.");
    return png;
#else
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<std::uint8_t> png;
    unsigned int bits = 0, count = 0;
    for (const char value : encoded) {
        if (value == '=') break;
        const auto digit = alphabet.find(value);
        check(digit != std::string_view::npos, "The attachment must contain valid base64.");
        bits = (bits << 6) | static_cast<unsigned int>(digit); count += 6;
        if (count >= 8) { count -= 8; png.push_back(static_cast<std::uint8_t>(bits >> count)); }
    }
    return png;
#endif
}

#ifdef _WIN32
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
    const bool managed = fs::exists(executable.parent_path().parent_path() / "_cyinstall/app-install.json");
    if (managed) command += L" --smoke-test";
    check(CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE, 0,
                         nullptr, nullptr, &startup, &process.info) != 0, "Could not launch CyImageLab.");
    if (managed) {
        check(WaitForSingleObject(process.info.hProcess, 30000) == WAIT_OBJECT_0, "The managed application did not complete its render check.");
        DWORD status = 1;
        check(GetExitCodeProcess(process.info.hProcess, &status) != 0 && status == 0, "The managed application failed.");
        return;
    }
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
    // Closing joins background services; concurrent GPU/vision tests can delay them.
    check(WaitForSingleObject(process.info.hProcess, 15000) == WAIT_OBJECT_0, "The application did not close.");
    DWORD status = 1;
    check(GetExitCodeProcess(process.info.hProcess, &status) != 0 && status == 0, "The application failed.");
}
#else
void check_desktop(const fs::path& executable, const fs::path& config, const fs::path& image) {
    cyimagelab::ProcessRequest request;
    request.executable = executable;
    request.arguments = {"--smoke-test", "--config", config, image};
    request.timeout = 30s;
    const auto result = cyimagelab::native_process_runner()(request);
    check(result.exit_code == 0, result.diagnostic.c_str());
    const std::string output(result.output.begin(), result.output.end());
    check(output.find("120 frames rendered") != std::string::npos, "The Linux desktop did not render successfully.");
}
#endif

void check_model_hub(const fs::path& directory, const fs::path& python, const std::string& download_url) {
    constexpr auto repository = "example/cyimagelab-fixture";
    constexpr auto revision = "0123456789abcdef0123456789abcdef01234567";
    constexpr auto hash = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    const auto catalog = directory / "profiles.json";
    const auto profile = [&](const char* id, const char* repo) {
        return Json{{"id", id}, {"backend", "dda"}, {"revision", revision},
                    {"artifacts", Json::array({{{"file", "fixture.bin"}, {"size", 3}, {"sha256", hash},
                        {"license", "MIT"}, {"url", std::string("https://huggingface.co/") + repo +
                            "/resolve/" + revision + "/fixture.bin"}}})}};
    };
    auto profiles_json = Json::array({profile("hub-fixture", repository), profile("absent-fixture", "example/absent")});
    if (!download_url.empty()) {
        auto downloadable = profile("download-fixture", "example/download");
        downloadable["artifacts"][0]["url"] = download_url;
        downloadable["artifacts"][0]["file"] = "downloaded.bin";
        downloadable["artifacts"][0]["sha256"] = "cb8379ac2098aa165029e3938a51da0bcecfc008fd6795f401178647f96c5b34";
        profiles_json.push_back(std::move(downloadable));
    }
    std::ofstream(catalog) << Json{{"schema_version", 1}, {"profiles", std::move(profiles_json)}};
    app::AppConfig config{{{"catalog", app::path_utf8(catalog)}, {"python", app::path_utf8(python)},
                           {"model_profiles", {"hub-fixture"}}}, {}, directory / "cyimagelab", directory / "settings.json"};
    if (download_url.empty()) {
        config.data["cymodelhub_service"] = app::path_utf8(directory / "missing-service.exe");
        const auto missing = app::query_model_hub(config);
        check(!missing.total && missing.error.find(app::model_hub_setup_url) != std::string::npos,
              "The unavailable service did not point to the official installer.");
        return;
    }

    const auto root = directory / "hub" / "models" / "shared-fixture";
    fs::create_directories(root);
    const auto weight = root / "fixture.bin";
    std::ofstream(weight, std::ios::binary) << "abc";
    cymodelhub::Options options;
    options.start_service = false;
    cymodelhub::Client hub(options);
    hub.connect();
    cymodelhub::Package package;
    package.name = "Shared fixture";
    package.repository = repository;
    package.revision = revision;
    package.entry = "fixture.bin";
    package.files = {{"fixture.bin", 3, hash, "weights"}};
    check(hub.wait(hub.register_model(root, package)).state == "ready", "Fixture registration failed.");

    const auto inventory = app::query_model_hub(config);
    check(inventory.total && *inventory.total >= 1 && inventory.error.empty(), "Catalogue query failed.");
    check(inventory.ready("hub-fixture") && inventory.profiles.at("hub-fixture").files.front() == weight,
          "Strict resolution did not return the registered shared path.");
    check(inventory.profiles.at("absent-fixture").status == "absent", "An absent model was not identified.");
    app::install_model(config, "hub-fixture"); // Reuses the verified model without a download.
    auto first = std::async(std::launch::async, [&] { app::install_model(config, "download-fixture"); });
    app::install_model(config, "download-fixture");
    first.get();
    const auto downloaded = app::query_model_hub(config);
    check(downloaded.ready("download-fixture") &&
          downloaded.profiles.at("download-fixture").files.front() == directory / "hub" / "models" / "downloaded.bin",
          "The delegated download did not publish a ready model in the shared store.");

    const auto worker = directory / "stub-inference.py";
    std::ofstream(worker) <<
        "import json, sys\nfrom pathlib import Path\n"
        "p = Path(json.loads(Path(sys.argv[1]).read_text())['artifacts'][0]['path'])\n"
        "assert p.parent.name == 'shared-fixture' and p.read_bytes() == b'abc'\n"
        "sys.stdin.buffer.read()\n"
        "print(json.dumps({'schema_version': 1, 'synthetic_score': 0.8, 'logit': 1.4}))\n";
    config.data["worker"] = app::path_utf8(worker);
    const app::WorkspaceEngine workspace(config, inventory);
    check(workspace.model_store.has_value(), "The workspace did not activate the shared model.");
    const auto profiles = app::model_profiles(config);
    check(workspace.model_store->locate(profiles.front().artifacts.front()) == weight,
          "The model store did not pass through the shared path.");
    const cyimagelab::Image image(png_bytes(), "test.png");
    cyimagelab::AnalysisOptions analysis;
    analysis.tasks = {cyimagelab::Task::synthetic};
    analysis.models = &*workspace.model_store;
    const auto report = workspace.engine.analyze(image, analysis);
    check(std::ranges::any_of(report.results, [](const auto& result) {
        return result.analyzer == "hub-fixture" && result.status == cyimagelab::Status::completed;
    }), "The analyzer did not read the shared weights through the worker.");
    check(!fs::exists(app::cache_directory(config)), "The shared model was copied into a private cache.");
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
bool close_to(float a, float b, float tolerance = 1e-4f) { return std::abs(a - b) <= tolerance; }

app::RgbaImage test_image(std::size_t width, std::size_t height) {
    app::RgbaImage image{width, height, std::vector<float>(width * height * 4)};
    for (std::size_t y = 0; y < height; ++y) {
        for (std::size_t x = 0; x < width; ++x) {
            auto* p = &image.rgba[(y * width + x) * 4];
            p[0] = static_cast<float>(x) / static_cast<float>(width - 1);
            p[1] = static_cast<float>(y) / static_cast<float>(height - 1);
            p[2] = static_cast<float>((x * 7 + y * 3) % 11) / 10.0f;
            p[3] = 0.75f;
        }
    }
    return image;
}

app::RgbaImage flat_image(std::size_t width, std::size_t height, float value) {
    app::RgbaImage image{width, height, std::vector<float>(width * height * 4, value)};
    for (std::size_t i = 3; i < image.rgba.size(); i += 4) image.rgba[i] = 1;
    return image;
}

void check_filters() {
    using app::FilterKind;
    const auto source = test_image(17, 13);
    // Every filter keeps the size and alpha and produces finite values, alone and in every preset.
    for (const auto& info : app::filter_catalog()) {
        auto image = source;
        const std::array steps{app::make_filter_step(info.kind)};
        check(app::apply_filters(image, steps), "A filter did not finish.");
        check(image.width == 17 && image.height == 13 && image.rgba.size() == source.rgba.size(), "A filter changed the size.");
        for (std::size_t i = 0; i < image.rgba.size(); ++i) {
            check(std::isfinite(image.rgba[i]), "A filter produced a non-finite value.");
            if (i % 4 == 3) check(close_to(image.rgba[i], 0.75f), "A filter changed the alpha channel.");
        }
    }
    for (const auto& preset : app::filter_presets()) {
        auto image = source;
        check(!preset.steps.empty() && app::apply_filters(image, preset.steps), "A preset did not run.");
    }

    auto levels = flat_image(4, 4, 0.25f);
    auto step = app::make_filter_step(FilterKind::levels);
    step.values = {0, 0.5f, 1};
    check(app::apply_filters(levels, std::array{step}) && close_to(levels.rgba[0], 0.5f), "Levels did not stretch the range.");
    step.enabled = false;
    auto skipped = flat_image(4, 4, 0.25f);
    check(app::apply_filters(skipped, std::array{step}) && close_to(skipped.rgba[0], 0.25f), "A disabled filter ran.");

    auto inverted = flat_image(3, 3, 0.2f);
    check(app::apply_filters(inverted, std::array{app::make_filter_step(FilterKind::invert)}) && close_to(inverted.rgba[0], 0.8f),
          "Invert is wrong.");

    auto impulse = flat_image(9, 9, 0.2f);
    for (std::size_t c = 0; c < 3; ++c) impulse.rgba[(4 * 9 + 4) * 4 + c] = 1;
    auto median = app::make_filter_step(FilterKind::median);
    median.values[0] = 1;
    check(app::apply_filters(impulse, std::array{median}) && close_to(impulse.rgba[(4 * 9 + 4) * 4], 0.2f, 0.003f),
          "The median did not remove an isolated value.");

    auto flat = flat_image(12, 10, 0.4f);
    check(app::apply_filters(flat, std::array{app::make_filter_step(FilterKind::noise)}) && close_to(flat.rgba[40], 0, 0.05f),
          "A flat image has noise.");
    auto edges = flat_image(12, 10, 0.4f);
    check(app::apply_filters(edges, std::array{app::make_filter_step(FilterKind::edges)}) && close_to(edges.rgba[40], 0),
          "A flat image has edges.");

    auto chroma = flat_image(4, 4, 0.6f);
    auto channel = app::make_filter_step(FilterKind::channel);
    channel.flag = false;
    check(channel.option == 6 && app::apply_filters(chroma, std::array{channel}) && close_to(chroma.rgba[0], 0.5f),
          "The red chroma of a gray image is not neutral.");

    auto halves = flat_image(8, 2, 0.2f);
    for (std::size_t x = 4; x < 8; ++x)
        for (std::size_t y = 0; y < 2; ++y)
            for (std::size_t c = 0; c < 3; ++c) halves.rgba[(y * 8 + x) * 4 + c] = 0.6f;
    auto equalize = app::make_filter_step(FilterKind::equalize);
    equalize.option = 0;
    check(app::apply_filters(halves, std::array{equalize}) && close_to(halves.rgba[(0 * 8 + 7) * 4], 1, 0.01f) &&
          close_to(halves.rgba[0], 0.5f, 0.01f), "Global equalization is wrong.");

    auto threshold = flat_image(2, 2, 0.3f);
    check(app::apply_filters(threshold, std::array{app::make_filter_step(FilterKind::threshold)}) && threshold.rgba[0] == 0,
          "The threshold is wrong.");

    std::atomic<bool> cancelled{true};
    auto stopped = source;
    check(!app::apply_filters(stopped, std::array{app::make_filter_step(FilterKind::edges)}, &cancelled),
          "A cancelled chain reported success.");

    // Conversions.
    cyimagelab::Pixels gray;
    gray.width = 4;
    gray.height = 2;
    gray.channels = 1;
    gray.channel_names = {"Y"};
    gray.samples = std::vector<std::uint16_t>(8, 65535);
    const auto rgba = app::to_rgba(gray);
    check(rgba.width == 4 && close_to(rgba.rgba[0], 1) && close_to(rgba.rgba[2], 1) && close_to(rgba.rgba[3], 1),
          "A gray 16-bit raster was not converted.");
    check(app::to_rgba(gray, 2).width == 2, "The preview side limit was ignored.");
    const auto small = app::shrink_to(flat_image(100, 100, 0.5f), 2500);
    check(small.width * small.height <= 2500 && close_to(small.rgba[0], 0.5f), "The reduction is wrong.");
    const auto pixels = app::to_pixels(source);
    check(pixels.channels == 4 && std::get<std::vector<std::uint8_t>>(pixels.samples).size() == 17 * 13 * 4,
          "The 8-bit conversion is wrong.");
    const auto counts = app::histogram(source);
    std::uint64_t total = 0;
    for (const auto bin : counts.bins[3]) total += bin;
    check(total == 17 * 13, "The histogram does not count every pixel.");

    // Shader parameter declarations.
    const auto parsed = app::parse_shader_parameters(
        "// @param gain 0.5 20 4\n// @param offset -1 1\nint x; /* @param no */\n");
    check(parsed.error.empty() && parsed.parameters.size() == 2 && parsed.parameters[0].name == "gain" &&
          parsed.parameters[0].initial == 4 && parsed.parameters[1].initial == -1, "Shader parameters were not parsed.");
    check(!app::parse_shader_parameters("// @param load 0 1").error.empty(), "A reserved parameter name was accepted.");
    check(!app::parse_shader_parameters("// @param a 1 0").error.empty(), "An empty range was accepted.");
    check(!app::parse_shader_parameters("// @param a 0 1\n// @param a 0 1").error.empty(), "A duplicate parameter was accepted.");
    const auto program = app::shader_program("vec4 process(ivec2 p) { return load(p) * gain; }",
                                             cyimagelab::ShaderLanguage::glsl, parsed.parameters);
    check(program.find("#define gain (cy_settings[0])") != std::string::npos && program.find("#line 1\n") != std::string::npos,
          "The shader program is incomplete.");
}

template<class Draw>
void frame(ImVec2 size, Draw draw) {
    auto& io = ImGui::GetIO();
    io.DisplaySize = size;
    io.DeltaTime = 1.0f / 60;
    ImGui::NewFrame();
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("Host", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings |
                                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
    draw();
    ImGui::End();
    ImGui::Render();
    check(ImGui::GetDrawData()->TotalVtxCount > 0, "The panel emitted no draw vertices.");
}

struct HeadlessContext {
    HeadlessContext() {
        ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures;
        cyui::apply();
        cyui::loadFonts();
    }
    ~HeadlessContext() { ImGui::DestroyContext(); }
};

void check_structure_hex(const fs::path& directory, const cyimagelab::Image& png) {
    const HeadlessContext context;
    app::register_structure_translations();
    cyui::setLocale("fr");
    std::vector<std::uint8_t> bytes(4099);
    for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] = static_cast<std::uint8_t>(i * 41);
    const cyimagelab::Image source(std::move(bytes), "hex-fixture.bin");
    const cyimagelab::ByteRange block{701, 23};
    app::StructureHexView hex;
    app::StructureHexView::Ranges ranges;
    const auto draw = [&] {
        frame({840, 540}, [&] { ranges = hex.draw(source.bytes(), block, {790, 310}); });
    };
    const auto visible = [&](std::size_t offset) {
        return offset >= ranges.displayed.offset && offset - ranges.displayed.offset < ranges.displayed.length;
    };

    hex.reset(block.offset);
    draw();
    check(visible(block.offset) && ranges.displayed.length < source.bytes().size() && !ranges.selection,
          "Selecting a block did not reveal its absolute address in the paged view.");

    check(hex.go_to("1337", source.bytes().size()), "A decimal file address was rejected.");
    draw();
    check(visible(1337) && ranges.selection && ranges.selection->offset == 1337,
          "Decimal navigation did not reveal and select the requested byte.");
    for (const auto input : {"-1", "0x", "4099", "0x1003", "1337z", "0xFFFFFFFFFFFFFFFFF"})
        check(!hex.go_to(input, source.bytes().size()), "An invalid or out-of-file address was accepted.");
    draw();
    check(visible(1337) && ranges.selection && ranges.selection->offset == 1337,
          "Invalid navigation moved the current selection.");

    check(hex.go_to("0X1002", source.bytes().size()), "A hexadecimal address at EOF was rejected.");
    draw();
    check(visible(4098) && ranges.displayed.offset + ranges.displayed.length == source.bytes().size() &&
          ranges.selection && ranges.selection->offset == 4098 && ranges.selection->length == 1,
          "The final partial row or byte selection is incorrect.");
    const auto export_matches = [&](const char* filename, cyimagelab::ByteRange range) {
        const auto path = directory / filename;
        app::save_byte_range(path, source, range);
        std::ifstream stream(path, std::ios::binary);
        const std::string exported((std::istreambuf_iterator<char>(stream)), {});
        const auto expected = source.bytes().subspan(range.offset, range.length);
        return exported == std::string(reinterpret_cast<const char*>(expected.data()), expected.size());
    };
    check(export_matches("hex-displayed.bin", ranges.displayed), "Displayed range export changed the original bytes.");
    check(export_matches("hex-selected.bin", *ranges.selection), "Selection export changed the original bytes.");

    hex.reset();
    draw();
    check(visible(0) && !ranges.selection, "Changing the file did not clear the byte selection and scroll position.");

    app::StructureView structure;
    frame({880, 660}, [&] {
        check(!structure.draw(&source, nullptr, {}, 1), "Drawing an unsupported format unexpectedly requested an export.");
    });
    const auto inspection = cyimagelab::inspect_file(png);
    frame({1200, 760}, [&] {
        check(!structure.draw(&png, &inspection, {}, 2), "Drawing PNG blocks unexpectedly requested an export.");
    });
}

// Draws the processing page headlessly in both languages and waits for its background results.
void check_processing_page(const app::WorkspaceEngine& runtime) {
    const HeadlessContext context;
    app::register_processing_translations();
    const auto source = std::make_shared<const cyimagelab::Pixels>(app::to_pixels(test_image(64, 48)));
    for (const auto* locale : {"en", "fr"}) {
        cyui::setLocale(locale);
        app::ProcessingLab lab;
        for (const auto mode : {app::LabMode::filters, app::LabMode::shader}) {
            frame({1100, 760}, [&] { (void)lab.draw_panel(runtime, nullptr, 0, mode, false); lab.draw_histogram(90); });
            frame({1100, 760}, [&] { (void)lab.draw_panel(runtime, source, 1, mode, false); lab.draw_histogram(90); });
        }
        check(!lab.preview(), "An empty filter chain produced a result.");
        const auto presets = app::filter_presets();
        lab.set_filters(presets[7].steps);
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        while (std::chrono::steady_clock::now() < deadline) {
            frame({1100, 760}, [&] { (void)lab.draw_panel(runtime, source, 1, app::LabMode::filters, false); lab.draw_histogram(90); });
            if (lab.preview() && !lab.running()) break;
            std::this_thread::sleep_for(5ms);
        }
        const auto* shown = lab.preview();
        check(shown && shown->width == 64 && shown->height == 48 && lab.result_pixels(), "The filter chain produced no preview.");
        check(!lab.describe().empty() && !lab.shader_shown() && lab.shown_shader_code().empty(), "The processing is not described.");
        const auto rendered = lab.renderer()(*source);
        check(app::to_rgba8(rendered) == shown->rgba, "The full-resolution export differs from the preview.");
        frame({1100, 760}, [&] {
            cyimagelab::ui::ViewerState viewer;
            cyimagelab::ui::ViewerInput input;
            input.image.pixels = lab.result_pixels();
            input.image.texture.width = 64;
            input.image.texture.height = 48;
            input.reference.pixels = source.get();
            input.reference.texture.width = 64;
            input.reference.texture.height = 48;
            input.image_label = "Processed";
            input.reference_label = "Original";
            viewer.mode = cyimagelab::ui::ViewMode::compare;
            (void)cyimagelab::ui::draw_viewer("##lab", viewer, input, {700, 500});
        });
        // A new source revision drops the previous result until it is recomputed.
        for (int i = 0; i < 2000; ++i) {
            frame({1100, 760}, [&] { (void)lab.draw_panel(runtime, source, 2, app::LabMode::filters, false); });
            if (!lab.running()) break;
            std::this_thread::sleep_for(5ms);
        }
        check(!lab.running() && lab.preview(), "The new source revision was not processed.");
    }
    cyui::setLocale("en");
}

// Compiles and runs every shader template on the GPU in both languages.
void check_shaders(const fs::path& glslang) {
    const auto device = cyimagelab::make_vulkan_gpu();
    const cyimagelab::ShaderCompiler compiler{glslang, cyimagelab::native_process_runner()};
    const auto source = test_image(23, 19);
    for (const auto language : {cyimagelab::ShaderLanguage::glsl, cyimagelab::ShaderLanguage::hlsl}) {
        for (const auto& item : app::shader_templates()) {
            const auto shader = app::compile_user_shader(device, compiler,
                language == cyimagelab::ShaderLanguage::hlsl ? item.hlsl : item.glsl, language);
            const auto output = app::run_user_shader(shader, source, {});
            check(output.image.width == 23 && output.image.height == 19 && !output.reduced, "A shader template returned another size.");
            if (std::string_view(item.name) == "Invert") {
                for (std::size_t i = 0; i < source.rgba.size(); ++i)
                    check(close_to(output.image.rgba[i], i % 4 == 3 ? source.rgba[i] : 1 - source.rgba[i]), "The invert shader is wrong.");
            }
            if (std::string_view(item.name) == "Levels") {
                const std::array values{0.0f, 0.5f, 1.0f};
                const auto stretched = app::run_user_shader(shader, source, values);
                check(shader.parameters.size() == 3 &&
                      close_to(stretched.image.rgba[4], std::min(1.0f, source.rgba[4] * 2)), "The levels shader ignored its parameters.");
            }
        }
        try {
            (void)app::compile_user_shader(device, compiler, language == cyimagelab::ShaderLanguage::hlsl ?
                "float4 process(int2 p) {\n  return undefined_name;\n}\n" : "vec4 process(ivec2 p) {\n  return undefined_name;\n}\n",
                language);
            check(false, "Invalid shader code compiled.");
        } catch (const cyimagelab::Error& error) {
            check(std::string_view(error.what()).find("line 2") != std::string_view::npos, "The compiler error has no user line number.");
        }
        std::cout << (language == cyimagelab::ShaderLanguage::hlsl ? "HLSL" : "GLSL") << " user shaders passed\n";
    }
}

} // namespace

int integration_main(int argc, const std::vector<fs::path>& argv) {
    try {
        if (argc == 5 && argv[1] == "--model-hub") {
            check_model_hub(argv[2], argv[3], app::path_utf8(argv[4]));
            return 0;
        }
        if (argc == 4 && argv[1] == "--vision") {
            check_vision(app::path_utf8(argv[2]), app::path_utf8(argv[3]));
            return 0;
        }
        if (argc == 3 && argv[1] == "--shader") {
            check_shaders(argv[2]);
            return 0;
        }
        check_filters();
        check(argc == 2, "Pass the desktop executable or --vision and a fixture endpoint.");
#ifdef _WIN32
        wchar_t temporary[MAX_PATH]{};
        check(GetTempFileNameW(fs::temp_directory_path().c_str(), L"cil", 0, temporary) != 0,
              "Could not reserve the test directory name.");
        const fs::path directory = temporary;
#else
        auto temporary = (fs::temp_directory_path() / "cyimagelab-test-XXXXXX").string();
        check(mkdtemp(temporary.data()) != nullptr, "Could not reserve the test directory name.");
        const fs::path directory = temporary;
#endif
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
        const auto file = directory / app::utf8_path("référence.png");
        const auto png = png_bytes();
        std::ofstream image(file, std::ios::binary);
        image.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        image.close();
        check(static_cast<bool>(image), "Could not write the test image.");
        const auto source = cyimagelab::Image::open(file);
        check_structure_hex(directory, source);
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
        const auto native_decoder = app::make_wic_decoder();
        const auto wic = native_decoder ? native_decoder->decode(source, {}) : std::optional{cyimagelab::Engine().decode(source)};
        check(wic && wic->width == 2 && wic->height == 2 && wic->channels == 4, "WIC could not decode the test PNG.");
        auto options = app::load_config(settings);
        options.data["model_profiles"] = Json::array();
        options.data["setup_done"] = true;
        app::save_config(options);
        check(app::load_config(settings).data == options.data, "Desktop settings did not persist.");
        const app::WorkspaceEngine runtime(options);
        check_processing_page(runtime);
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

        // Investigation file: pieces are keyed by SHA-256, a changed file is journaled, and the file round-trips.
        app::CaseFile investigation;
        investigation.start();
        investigation.title = "Test <case>";
        check(investigation.add_item(source, file) == 0 && investigation.add_item(source, file) == 0 &&
              investigation.items.size() == 1, "The same image was recorded twice.");
        cyimagelab::Image altered(std::vector<std::uint8_t>(png.begin(), png.end() - 1), "altered.png");
        bool mismatch = false;
        check(investigation.add_item(altered, file, &mismatch) == app::no_piece && mismatch,
              "Different bytes at a recorded path were not detected.");
        investigation.items[0].notes = "Observed";
        const auto case_path = directory / app::utf8_path("enquête.cycase");
        app::save_case(investigation, case_path);
        const auto reloaded = app::load_case(case_path);
        check(reloaded.title == "Test <case>" && reloaded.items.size() == 1 && reloaded.items[0].sha256 == source.digest() &&
              reloaded.items[0].notes == "Observed" && reloaded.journal.size() == investigation.journal.size(),
              "The investigation file did not round-trip.");
        investigation.log("Autosave", "check");
        check(app::load_case(case_path).journal.size() == investigation.journal.size(), "A saved investigation was not autosaved.");

        // HTML report: self-contained, escaped, with the piece, its maps and the journal.
        request.tool = app::Tool::noise;
        const auto noise = app::run_tool(runtime, request, source, &*wic, nullptr, nullptr);
        app::HtmlReportSources sources;
        sources.file = std::make_shared<cyimagelab::Image>(source);
        sources.pixels = std::make_shared<cyimagelab::Pixels>(*wic);
        sources.report = std::make_shared<cyimagelab::Report>(report);
        sources.tool_report = std::make_shared<cyimagelab::Report>(noise);
        sources.case_file = &investigation;
        sources.processing = app::HtmlProcessing{"Filters : Levels", "vec4 process(ivec2 p) { return p.x < 1 ? 1 : 0; }",
                                                 "GLSL", 2, 2, std::vector<std::uint8_t>(16, 200)};
        const auto html_path = directory / "report.html";
        app::write_html_report(html_path, app::make_html_document(sources));
        std::ifstream html_stream(html_path, std::ios::binary);
        const std::string html((std::istreambuf_iterator<char>(html_stream)), {});
        check(html.starts_with("<!DOCTYPE html>") && html.find(source.digest()) != std::string::npos &&
              html.find("Test &lt;case&gt;") != std::string::npos && html.find("Test <case>") == std::string::npos &&
              html.find("data:image/png;base64,") != std::string::npos && html.find("Observed") != std::string::npos &&
              html.find("Autosave") != std::string::npos, "The HTML report is incomplete or unescaped.");
        check(html.find("Filters : Levels") != std::string::npos && html.find("p.x &lt; 1") != std::string::npos &&
              html.find("p.x < 1") == std::string::npos, "The processed image section is missing or unescaped.");
        check_desktop(argv[1], settings, file);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) { return integration_main(argc, {argv, argv + argc}); }
#else
int main(int argc, char** argv) { return integration_main(argc, {argv, argv + argc}); }
#endif
