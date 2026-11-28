#include "installer.hpp"

#include "services.hpp"

#include <cyimagelab/tools.hpp>
#include <fstream>
#include <sstream>
#ifndef _WIN32
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cerrno>
extern char** environ;
#endif

namespace cyimagelab::app {
namespace fs = std::filesystem;

Installer::Installer() {
    const auto directory = executable_directory().parent_path() / "_cyinstall";
    std::error_code error;
    if (!fs::is_directory(directory, error)) return;
    directory_ = directory;
    std::ifstream stream(directory_ / "cyinstaller.json", std::ios::binary);
    if (!stream) return;
    const auto manifest = Json::parse(stream, nullptr, false);
    const auto update = manifest.is_object() ? manifest.value("update", Json::object()) : Json();
    // CyInstaller 0.1 treats a zero interval as unthrottled. For this app it opts out
    // of automatic checks, while a manual check still reaches the configured feed.
    if (update.is_object()) {
        const auto interval = update.find("check_interval_hours");
        automatic_checks_ = interval == update.end() || (interval->is_number_integer() && *interval > 0);
    }
}

Installer::~Installer() {
    cancelled_ = true;
    if (pending_.valid()) pending_.wait();
#ifdef _WIN32
    if (window_process_) CloseHandle(window_process_);
#else
    if (window_process_) ::waitpid(window_process_, nullptr, WNOHANG);
#endif
}

bool Installer::ready() const {
#ifdef _WIN32
    return managed() && !pending_.valid()
        && (!window_process_ || WaitForSingleObject(window_process_, 0) == WAIT_OBJECT_0);
#else
    if (!managed() || pending_.valid()) return false;
    if (!window_process_) return true;
    const auto state = ::waitpid(window_process_, nullptr, WNOHANG);
    return state == window_process_ || (state == -1 && errno == ECHILD);
#endif
}

std::optional<Installer::Reply> Installer::startup() {
    // Count the launch before loading settings or initializing graphics. No window exists yet.
    start(Operation::startup);
    if (!pending_.valid()) return std::nullopt;
    return pending_.get();
}

void Installer::start(Operation operation) {
    if (!ready() || (operation == Operation::automatic_check && !automatic_checks_)) return;
    pending_ = std::async(std::launch::async, [this, operation] {
        Reply reply{operation, -1, {}, {}};
        try {
            ProcessRequest request;
            request.executable = directory_ /
#ifdef _WIN32
                "cyinstall.exe";
#else
                "cyinstall";
#endif
            request.arguments = {"--json"};
            switch (operation) {
            case Operation::startup: request.arguments.emplace_back("startup"); break;
            case Operation::confirm: request.arguments.emplace_back("confirm"); break;
            case Operation::automatic_check: request.arguments.insert(request.arguments.end(), {"check", "--auto"}); break;
            case Operation::manual_check: request.arguments.emplace_back("check"); break;
            }
            request.timeout = operation == Operation::startup ? std::chrono::seconds(8) : std::chrono::seconds(90);
            request.max_output_bytes = 1024 * 1024;
            const auto result = native_process_runner([this] { return cancelled_.load(); })(request);
            std::istringstream events(std::string(result.output.begin(), result.output.end()));
            Json final;
            for (std::string line; std::getline(events, line);) {
                auto event = Json::parse(line, nullptr, false);
                if (event.is_object() && event.contains("type") && event["type"] == "result")
                    final = std::move(event);
            }
            if (final.is_object() && final.contains("code") && final["code"] == result.exit_code) {
                reply.code = result.exit_code;
                reply.status = final.value("status", "");
                reply.message = final.value("message", "");
                reply.offline = final.value("offline", false);
                reply.skipped = final.value("skipped", false);
            } else {
                reply.message = result.diagnostic;
            }
        } catch (const std::exception& failure) {
            reply.message = failure.what();
        }
        return reply;
    });
}

std::optional<Installer::Reply> Installer::poll() {
    if (!pending_.valid() || pending_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return std::nullopt;
    return pending_.get();
}

bool Installer::show_window(bool rollback, std::string& error) {
    if (!ready()) return false;
#ifdef _WIN32
    const auto executable = directory_ / "cyinstall-ui.exe";
    const auto arguments = std::wstring(rollback ? L" startup" : L" update ui")
        + L" --wait-pid " + std::to_wstring(GetCurrentProcessId()) + L" --relaunch";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const auto launch = [&](DWORD flags) {
        auto command = L"\"" + executable.wstring() + L"\"" + arguments;
        return CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
                              flags, nullptr, directory_.c_str(), &startup, &process);
    };
    if (!launch(CREATE_NEW_PROCESS_GROUP | CREATE_BREAKAWAY_FROM_JOB) && !launch(CREATE_NEW_PROCESS_GROUP)) {
        error = path_utf8(executable.filename()) + " (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    CloseHandle(process.hThread);
    if (window_process_) CloseHandle(window_process_);
    window_process_ = process.hProcess;
    return true;
#else
    const auto executable = (directory_ / "cyinstall-ui").string();
    const auto parent = std::to_string(::getpid());
    std::vector<std::string> values{executable};
    if (rollback) values.emplace_back("startup");
    else values.insert(values.end(), {"update", "ui"});
    values.insert(values.end(), {"--wait-pid", parent, "--relaunch"});
    std::vector<char*> arguments;
    for (auto& value : values) arguments.push_back(value.data());
    arguments.push_back(nullptr);
    pid_t child = 0;
    const auto status = ::posix_spawn(&child, executable.c_str(), nullptr, nullptr, arguments.data(), environ);
    if (status != 0) { error = "Could not start CyInstaller (" + std::to_string(status) + ")"; return false; }
    window_process_ = child;
    return true;
#endif
}

} // namespace cyimagelab::app
