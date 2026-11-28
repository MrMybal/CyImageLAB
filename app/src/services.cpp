#include "services.hpp"

#include <cyimagelab/embedded.hpp>
#include <cyimagelab/gpu.hpp>
#include <cyimagelab/plugins.hpp>
#include <cyimagelab/sensor.hpp>
#include <cyimagelab/vision.hpp>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <cstdlib>
#include <cerrno>
#endif

#include <algorithm>
#include <array>
#include <fstream>

namespace cyimagelab::app {
namespace fs = std::filesystem;

fs::path utf8_path(std::string_view value) {
    return fs::path(std::u8string(value.begin(), value.end()));
}

std::string path_utf8(const fs::path& path) {
    const auto value = path.u8string();
    return {value.begin(), value.end()};
}

namespace {

fs::path profile_directory() {
    const auto application_root = executable_directory().parent_path();
    std::ifstream portable_file(application_root / "_cyinstall/portable.json", std::ios::binary);
    if (portable_file) {
        const auto marker = Json::parse(portable_file, nullptr, false);
        if (marker.is_object() && marker.value("portable_format", 0) == 1 && marker.value("app_id", "") == "mrmybal.cyimagelab") {
            const auto configuration = fs::weakly_canonical(application_root / "UserData/config");
            const auto relative = configuration.lexically_relative(fs::weakly_canonical(application_root));
            if (relative.empty() || *relative.begin() == "..") throw std::runtime_error("Portable settings escape the application folder.");
            return configuration;
        }
    }
#ifdef _WIN32
    std::wstring local(32768, L'\0');
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", local.data(), static_cast<DWORD>(local.size()));
    if (size && size < local.size()) {
        local.resize(size);
        return fs::path(local) / L"CyImageLab";
    }
    return executable_directory();
#else
    if (const auto* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && fs::path(xdg).is_absolute()) return fs::path(xdg) / "CyImageLab";
    if (const auto* home = std::getenv("HOME"); home && fs::path(home).is_absolute()) return fs::path(home) / ".config/CyImageLab";
    throw std::runtime_error("Set HOME or XDG_CONFIG_HOME to an absolute directory.");
#endif
}

const LocalModelProfile& lookup(const std::vector<LocalModelProfile>& catalog, std::string_view id) {
    const auto item = std::ranges::find(catalog, id, &LocalModelProfile::id);
    if (item == catalog.end()) throw std::runtime_error("Unknown model profile: " + std::string(id));
    return *item;
}

} // namespace

fs::path executable_directory() {
#ifdef _WIN32
    std::wstring name(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
    if (size == 0 || size == name.size()) throw std::runtime_error("Could not locate the application.");
    name.resize(size);
    return fs::path(name).parent_path();
#else
    return fs::canonical("/proc/self/exe").parent_path();
#endif
}

AppConfig load_config(const fs::path& override_path) {
    AppConfig result;
    result.data_directory = executable_directory() / "CyImageLab-data";
    result.profile_directory = profile_directory();
    auto file = override_path.empty() ? result.profile_directory / "config.json" : fs::absolute(override_path);
    if (override_path.empty()) {
        const auto portable = result.data_directory / "config.json";
        if (fs::is_regular_file(portable)) file = portable;
    }
    result.config_file = file;
    if (override_path.empty() && !fs::exists(file)) return result;

    std::ifstream stream(file, std::ios::binary);
    if (!stream) throw std::runtime_error("Could not open configuration: " + path_utf8(file));
    std::string bytes(128 * 1024 + 1, '\0');
    stream.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (stream.bad()) throw std::runtime_error("Could not read configuration.");
    bytes.resize(static_cast<std::size_t>(stream.gcount()));
    if (bytes.size() > 128 * 1024) throw std::runtime_error("The configuration exceeds 128 KiB.");
    result.data = Json::parse(bytes, [](int depth, Json::parse_event_t, Json&) {
        if (depth > 64) throw std::runtime_error("The configuration exceeds the JSON nesting limit.");
        return true;
    });
    if (!result.data.is_object()) throw std::runtime_error("The application configuration must be a JSON object.");
    return result;
}

fs::path AppConfig::path(std::string_view key, fs::path fallback) const {
    const auto value = data.find(std::string(key));
    if (value == data.end()) return fallback;
    if (!value->is_string()) throw std::runtime_error("Expected a path for " + std::string(key));
    const auto parsed = utf8_path(value->get_ref<const std::string&>());
    return parsed.empty() || parsed.is_absolute() ? parsed : config_file.parent_path() / parsed;
}

fs::path cache_directory(const AppConfig& config) {
    const bool portable = config.profile_directory.filename() == "config" && config.profile_directory.parent_path().filename() == "UserData";
    auto fallback = portable ? config.profile_directory.parent_path() / "cache/models" : config.profile_directory / "models";
    if (portable) {
        const auto root = fs::weakly_canonical(executable_directory().parent_path());
        fallback = fs::weakly_canonical(fallback);
        const auto relative = fallback.lexically_relative(root);
        if (relative.empty() || *relative.begin() == "..") throw std::runtime_error("Portable model cache escapes the application folder.");
    }
    return config.path("model_cache", fallback);
}

std::vector<LocalModelProfile> model_profiles(const AppConfig& config) {
    return load_model_catalog(config.path("catalog", config.data_directory / "vision-catalog.json"));
}

bool model_files_present(const AppConfig& config, const LocalModelProfile& profile) {
    const auto cache = cache_directory(config);
    return std::ranges::all_of(profile.artifacts, [&](const auto& artifact) {
        std::error_code error;
        const auto path = cache / artifact.id / artifact.version / artifact.sha256 / artifact.file_name;
        return fs::file_size(path, error) == artifact.size && !error;
    });
}

fs::path tool_path(const AppConfig& config, std::string_view key, std::string_view executable) {
    if (config.data.contains(std::string(key))) {
        const auto configured = config.path(key);
        std::error_code error;
        if (!configured.empty() && !fs::is_regular_file(configured, error)) {
            throw std::runtime_error("Executable not found: " + path_utf8(configured));
        }
        return configured;
    }
    const auto bundled = config.data_directory / "tools" / (std::string(executable)
#ifdef _WIN32
        + ".exe"
#endif
    );
    std::error_code ignored;
    if (fs::is_regular_file(bundled, ignored)) return bundled;
#ifdef _WIN32
    std::wstring search(32768, L'\0');
    const auto size = GetEnvironmentVariableW(L"PATH", search.data(), static_cast<DWORD>(search.size()));
    if (!size || size >= search.size()) return {};
    const auto name = utf8_path(executable).wstring() + L".exe";
    std::wstring found(32768, L'\0');
    const auto length = SearchPathW(search.c_str(), name.c_str(), nullptr, static_cast<DWORD>(found.size()),
                                    found.data(), nullptr);
    if (!length || length >= found.size()) return {};
    found.resize(length);
    return fs::absolute(found);
#else
    const auto* environment = std::getenv("PATH");
    if (!environment) return {};
    const auto name = executable == "python" ? "python3" : std::string(executable);
    const std::string_view search(environment);
    for (std::size_t offset = 0; offset <= search.size();) {
        const auto end = search.find(':', offset);
        const auto directory = search.substr(offset, end == std::string_view::npos ? search.size() - offset : end - offset);
        if (!directory.empty() && fs::path(directory).is_absolute()) {
            const auto candidate = fs::path(directory) / name;
            if (fs::is_regular_file(candidate, ignored) && ::access(candidate.c_str(), X_OK) == 0) return candidate;
        }
        if (end == std::string_view::npos) break;
        offset = end + 1;
    }
    return {};
#endif
}

WorkspaceEngine::WorkspaceEngine(const AppConfig& config, ModelHubCatalog hub) : model_hub(std::move(hub)) {
    if (auto decoder = make_wic_decoder()) engine.add_decoder(std::move(decoder));
    const auto runner = native_process_runner();
    const auto configure = [this](std::string_view name, const auto& add) {
        try { add(); }
        catch (const std::exception& error) { diagnostics.push_back(std::string(name) + " — " + error.what()); }
    };

    configure("ImageMagick", [&] {
        const auto executable = tool_path(config, "imagemagick", "magick");
        if (!executable.empty()) engine.add_decoder(make_imagemagick_decoder(executable, runner));
    });
    configure("ExifTool", [&] {
        const auto executable = tool_path(config, "exiftool", "exiftool");
        if (!executable.empty()) {
            engine.add_analyzer(make_exiftool_analyzer(executable, runner));
            engine.add_analyzer(make_embedded_previews_analyzer(executable, runner));
        }
    });
    configure("C2PA", [&] {
        const auto executable = tool_path(config, "c2patool", "c2patool");
        if (!executable.empty()) engine.add_analyzer(make_c2pa_analyzer(executable, runner, config.path("c2pa_trust")));
    });
    configure("Tesseract", [&] {
        const auto executable = tool_path(config, "tesseract", "tesseract");
        if (!executable.empty()) engine.add_analyzer(make_tesseract_analyzer(executable, runner,
            config.data.value("ocr_languages", std::string("eng")), config.path("tessdata")));
    });
    engine.add_analyzer(make_sensor_consistency_analyzer());
    configure("LibRaw", [&] {
        const auto library = config.path("libraw");
        if (!library.empty()) engine.add_analyzer(make_raw_sensor_analyzer(library));
    });
    configure("libheif", [&] {
        const auto library = config.path("libheif");
        if (!library.empty()) engine.add_analyzer(make_heif_images_analyzer(library));
    });
    try { engine.add_analyzer(make_barcode_analyzer()); }
    catch (const Error& error) {
        if (error.code() != ErrorCode::unavailable) throw;
    }
    configure("Vulkan", [&] {
        const auto glslang = config.path("glslang");
        if (glslang.empty()) return;
        const auto language = config.data.value("shader_language", std::string("glsl"));
        if (language != "hlsl" && language != "glsl") throw std::runtime_error("Expected glsl or hlsl.");
        // Room for a user shader on a 4096-pixel preview: RGBA floats in and out.
        const auto device = make_vulkan_gpu({.max_dispatch_bytes = std::size_t{1} << 30});
        const ShaderCompiler compiler{glslang, runner};
        const auto chosen = language == "hlsl" ? ShaderLanguage::hlsl : ShaderLanguage::glsl;
        gpu = std::make_shared<GpuForensics>(device, compiler, chosen);
        gpu_device = device;
        shader_compiler = compiler;
        shader_language = chosen;
        engine.add_analyzer(make_gpu_forensic_analyzer(gpu));
    });

    configure("Plugins", [&] {
        for (const auto& value : config.data.value("plugins", std::vector<std::string>{})) {
            configure(value, [&] {
                const auto plugin = utf8_path(value);
                register_plugin(engine, load_plugin(config.config_file.parent_path() / plugin));
            });
        }
    });
    configure("Models", [&] {
        auto ids = config.data.value("model_profiles", std::vector<std::string>{});
        if (!config.data.contains("model_profiles")) {
            for (const auto& profile : model_profiles(config)) {
                if ((profile.backend == LocalModelBackend::dda || profile.backend == LocalModelBackend::univfd
                    || profile.backend == LocalModelBackend::florence2) &&
                    (model_hub.ready(profile.id) || model_files_present(config, profile)))
                    ids.push_back(profile.id);
            }
        }
        if (ids.empty()) return;
        const auto python = tool_path(config, "python", "python");
        if (python.empty()) throw std::runtime_error("Configure the Python interpreter for local models.");
        LocalModelRuntime runtime{python, config.path("worker", config.data_directory / "workers/local_models.py"),
            runner, config.data.value("device", std::string("cpu"))};
        const auto catalog = model_profiles(config);
        std::map<std::string, fs::path, std::less<>> shared;
        for (const auto& profile : catalog) {
            if (!model_hub.ready(profile.id)) continue;
            const auto& files = model_hub.profiles.at(profile.id).files;
            if (files.size() != profile.artifacts.size()) continue;
            for (std::size_t i = 0; i < profile.artifacts.size(); ++i)
                shared.emplace(profile.id + "/" + profile.artifacts[i].file_name, files[i]);
        }
        model_store.emplace(cache_directory(config), [paths = std::move(shared)](const ModelArtifact& artifact)
            -> std::optional<fs::path> {
            const auto found = paths.find(artifact.id + "/" + artifact.file_name);
            if (found == paths.end()) return {};
            return found->second;
        });
        for (const auto& id : ids) {
            configure(id, [&] {
                const auto& profile = lookup(catalog, id);
                if (!model_hub.ready(id) && !model_files_present(config, profile)) {
                    if (!model_hub.error.empty()) throw std::runtime_error(model_hub.error);
                    const auto status = model_hub.profiles.find(id);
                    throw std::runtime_error(status == model_hub.profiles.end()
                        ? "Model files are missing or incomplete." : "CyModelHub: " + status->second.status);
                }
                switch (profile.backend) {
                case LocalModelBackend::florence2:
                case LocalModelBackend::qwen25vl: {
                    const auto sam = config.data.value("sam_refiner", std::string());
                    engine.add_analyzer(make_vision_analyzer(profile, runtime, {},
                        sam.empty() ? std::nullopt : std::optional{lookup(catalog, sam)}));
                    break;
                }
                case LocalModelBackend::dda:
                case LocalModelBackend::univfd: engine.add_analyzer(make_synthetic_detector(profile, runtime)); break;
                case LocalModelBackend::catnet2: engine.add_analyzer(make_catnet_analyzer(profile, runtime)); break;
                case LocalModelBackend::wam: engine.add_analyzer(make_wam_analyzer(profile, runtime)); break;
                case LocalModelBackend::safire: engine.add_analyzer(make_safire_analyzer(profile, runtime)); break;
                case LocalModelBackend::sam2:
                    throw std::runtime_error("Set sam_refiner with a Florence-2 or Qwen2.5-VL profile.");
                }
            });
        }
    });
}

namespace {
void replace_file(const fs::path& path, std::string_view contents, bool replace = true) {
#ifdef _WIN32
    std::array<unsigned char, 16> random{};
    if (BCryptGenRandom(nullptr, random.data(), static_cast<ULONG>(random.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        throw std::runtime_error("Could not create a temporary output name.");
    std::wstring token;
    for (const auto byte : random) {
        token += L"0123456789abcdef"[byte >> 4];
        token += L"0123456789abcdef"[byte & 15];
    }
    auto temporary = path;
    temporary += L"." + token + L".tmp";
    try {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        stream.close();
        if (!stream) throw std::runtime_error("Could not write the selected file.");
        const DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
        if (!MoveFileExW(temporary.c_str(), path.c_str(), flags)) {
            if (!replace && fs::exists(path)) throw std::runtime_error("A file already exists at the selected path.");
            throw std::runtime_error("Could not replace the selected file.");
        }
    } catch (...) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw;
    }
#else
    auto name = path.string() + ".XXXXXX";
    const int descriptor = mkstemp(name.data());
    if (descriptor < 0) throw std::runtime_error("Could not create a temporary output file.");
    int opened = descriptor;
    try {
        std::size_t offset = 0;
        while (offset < contents.size()) {
            const auto size = ::write(descriptor, contents.data() + offset, contents.size() - offset);
            if (size < 0 && errno == EINTR) continue;
            if (size <= 0) throw std::runtime_error("Could not write the selected file.");
            offset += static_cast<std::size_t>(size);
        }
        if (::fsync(descriptor) != 0) throw std::runtime_error("Could not flush the selected file.");
        ::close(descriptor); opened = -1;
        if ((replace ? ::rename(name.c_str(), path.c_str()) : ::link(name.c_str(), path.c_str())) != 0)
            throw std::runtime_error(!replace && errno == EEXIST ? "A file already exists at the selected path." : "Could not replace the selected file.");
        if (!replace) ::unlink(name.c_str());
    } catch (...) {
        if (opened >= 0) ::close(opened);
        ::unlink(name.c_str());
        throw;
    }
#endif
}
} // namespace

void save_file_bytes(const fs::path& path, std::string_view bytes) { replace_file(path, bytes); }

void save_report(const fs::path& path, const Report& report, bool include_map_values) {
    replace_file(path, report_json(report, include_map_values));
}

void save_byte_range(const fs::path& path, const Image& image, ByteRange range) {
    const auto bytes = image.bytes();
    if (!range.length || range.offset > bytes.size() || range.length > bytes.size() - range.offset)
        throw Error(ErrorCode::invalid_argument, "The byte range is outside the original file.");
    replace_file(path, {reinterpret_cast<const char*>(bytes.data() + range.offset), range.length}, false);
}

void save_config(const AppConfig& config) {
    fs::create_directories(config.config_file.parent_path());
    replace_file(config.config_file, config.data.dump(2) + "\n");
}

} // namespace cyimagelab::app
