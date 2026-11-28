#include <cyimagelab/tools.hpp>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include "temp.hpp"

#include <algorithm>
#include <array>
#include <cwctype>
#include <limits>
#include <utility>

namespace cyimagelab {
namespace {

class Handle {
public:
    explicit Handle(HANDLE value = nullptr) : value_(value) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { if (*this) CloseHandle(value_); }
    explicit operator bool() const noexcept { return value_ && value_ != INVALID_HANDLE_VALUE; }
    HANDLE get() const noexcept { return value_; }

private:
    HANDLE value_;
};

class HttpHandle {
public:
    explicit HttpHandle(HINTERNET value) : value_(value) {}
    HttpHandle(const HttpHandle&) = delete;
    HttpHandle& operator=(const HttpHandle&) = delete;
    ~HttpHandle() { if (value_) WinHttpCloseHandle(value_); }
    explicit operator bool() const noexcept { return value_ != nullptr; }
    HINTERNET get() const noexcept { return value_; }

private:
    HINTERNET value_;
};

class HandleList {
public:
    explicit HandleList(std::array<HANDLE, 3> handles) : handles_(handles) {
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        if (size == 0) throw Error(ErrorCode::io, "Cannot determine the process attribute list size.");
        buffer_.resize(size);
        list_ = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer_.data());
        if (!InitializeProcThreadAttributeList(list_, 1, 0, &size)) {
            throw Error(ErrorCode::io, "Cannot allocate a process attribute list.");
        }
        if (!UpdateProcThreadAttribute(list_, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles_.data(),
                                       sizeof(handles_), nullptr, nullptr)) {
            DeleteProcThreadAttributeList(list_);
            throw Error(ErrorCode::io, "Cannot configure the process file handles.");
        }
    }
    HandleList(const HandleList&) = delete;
    HandleList& operator=(const HandleList&) = delete;
    ~HandleList() { DeleteProcThreadAttributeList(list_); }
    LPPROC_THREAD_ATTRIBUTE_LIST get() const noexcept { return list_; }

private:
    std::array<HANDLE, 3> handles_;
    std::vector<std::byte> buffer_;
    LPPROC_THREAD_ATTRIBUTE_LIST list_ = nullptr;
};

std::wstring quote(std::wstring_view arg) {
    if (arg.find(L'\0') != std::wstring_view::npos) {
        throw Error(ErrorCode::invalid_argument, "A process argument contains a NUL character.");
    }
    std::wstring result(1, L'"');
    std::size_t slashes = 0;
    for (const auto c : arg) {
        if (c == L'\\') {
            ++slashes;
        } else {
            result.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
            result.push_back(c);
            slashes = 0;
        }
    }
    result.append(slashes * 2, L'\\');
    result.push_back(L'"');
    return result;
}

std::uintmax_t file_length(HANDLE handle) {
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size)) throw Error(ErrorCode::io, "Cannot determine image tool output size.");
    return static_cast<std::uintmax_t>(size.QuadPart);
}

std::vector<std::uint8_t> read_output(HANDLE handle, std::size_t limit) {
    const auto size = file_length(handle);
    if (size > limit) throw Error(ErrorCode::limit, "Image tool output exceeds its byte limit.");
    LARGE_INTEGER beginning{};
    if (!SetFilePointerEx(handle, beginning, nullptr, FILE_BEGIN)) {
        throw Error(ErrorCode::io, "Cannot seek in image tool output.");
    }
    std::vector<std::uint8_t> output(static_cast<std::size_t>(size));
    std::size_t offset = 0;
    while (offset < output.size()) {
        const auto length = static_cast<DWORD>(std::min(output.size() - offset, std::size_t{64 * 1024}));
        DWORD count = 0;
        if (!ReadFile(handle, output.data() + offset, length, &count, nullptr) || count == 0) {
            throw Error(ErrorCode::io, "Cannot read image tool output.");
        }
        offset += count;
    }
    return output;
}

ProcessResult run_process(const ProcessRequest& request, const std::function<bool()>& cancelled) {
    if (request.executable.empty() || !request.executable.is_absolute() ||
        request.timeout <= std::chrono::milliseconds::zero() ||
        request.timeout > std::chrono::hours(24)) {
        throw Error(ErrorCode::invalid_argument, "An absolute executable path and a valid process timeout are required.");
    }
    {
        // Batch files run through cmd.exe, whose parsing the argument quoting below does not cover.
        auto extension = request.executable.extension().wstring();
        for (auto& c : extension) c = static_cast<wchar_t>(std::towlower(c));
        if (extension == L".bat" || extension == L".cmd") {
            throw Error(ErrorCode::invalid_argument, "Configure the tool's executable, not a batch script.");
        }
    }

    detail::TempDirectory scratch;
    const auto input = scratch.path("stdin");
    const auto output = scratch.path("stdout");
    const auto diagnostics = scratch.path("stderr");
    detail::write_file(input, request.input);
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    const Handle in(CreateFileW(input.c_str(), GENERIC_READ, FILE_SHARE_READ, &inherit, OPEN_EXISTING, 0, nullptr));
    const Handle out(CreateFileW(output.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, &inherit,
                                 CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr));
    const Handle err(CreateFileW(diagnostics.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, &inherit,
                                 CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr));
    if (!in || !out || !err) throw Error(ErrorCode::io, "Cannot open the image tool streams.");

    HandleList attributes({in.get(), out.get(), err.get()});
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = in.get();
    startup.StartupInfo.hStdOutput = out.get();
    startup.StartupInfo.hStdError = err.get();
    startup.lpAttributeList = attributes.get();
    auto command = quote(request.executable.native());
    for (const auto& argument : request.arguments) command += L" " + quote(argument.native());
    if (command.size() >= 32767) throw Error(ErrorCode::limit, "Image tool command line exceeds the Windows limit.");

    const Handle job(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits))) {
        throw Error(ErrorCode::io, "Cannot configure the image tool process job.");
    }
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(request.executable.c_str(), command.data(), nullptr, nullptr, TRUE,
                        EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                        scratch.directory().c_str(), &startup.StartupInfo, &process)) {
        const auto error = GetLastError();
        const auto code = (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) ?
                          ErrorCode::unavailable : ErrorCode::io;
        throw Error(code, "Cannot start the image tool. Windows error " + std::to_string(error) + ".");
    }
    const Handle child(process.hProcess);
    const Handle thread(process.hThread);
    if (!AssignProcessToJobObject(job.get(), child.get()) || ResumeThread(thread.get()) == DWORD(-1)) {
        TerminateProcess(child.get(), 1);
        WaitForSingleObject(child.get(), 1000);
        throw Error(ErrorCode::io, "Cannot run the image tool in its process job.");
    }

    constexpr std::size_t max_diagnostic_bytes = 256 * 1024;
    const auto deadline = std::chrono::steady_clock::now() + request.timeout;
    while (true) {
        const auto status = WaitForSingleObject(child.get(), 25);
        if (status == WAIT_OBJECT_0) break;
        if (cancelled && cancelled()) {
            TerminateJobObject(job.get(), 1);
            WaitForSingleObject(child.get(), 1000);
            throw Error(ErrorCode::unavailable, "The image tool was cancelled.");
        }
        if (status != WAIT_TIMEOUT || std::chrono::steady_clock::now() >= deadline ||
            file_length(out.get()) > request.max_output_bytes || file_length(err.get()) > max_diagnostic_bytes) {
            TerminateJobObject(job.get(), 1);
            WaitForSingleObject(child.get(), 1000);
            throw Error(ErrorCode::limit, "Image tool exceeded its time or output limit.");
        }
    }
    TerminateJobObject(job.get(), 1);
    DWORD code = 0;
    if (!GetExitCodeProcess(child.get(), &code)) throw Error(ErrorCode::io, "Cannot read image tool exit status.");
    auto bytes = read_output(out.get(), request.max_output_bytes);
    const auto stderr_bytes = read_output(err.get(), max_diagnostic_bytes);
    return {static_cast<int>(code), std::move(bytes), {stderr_bytes.begin(), stderr_bytes.end()}};
}

void require_http(bool ok, std::string_view operation) {
    if (!ok) throw Error(ErrorCode::io, std::string(operation) + " failed with Windows error " +
                         std::to_string(GetLastError()) + ".");
}

void fetch_https(std::string_view url, const DownloadSink& sink) {
    if (!url.starts_with("https://") || url.size() > 8192 || url.find('\0') != std::string_view::npos) {
        throw Error(ErrorCode::invalid_argument, "A valid HTTPS URL is required.");
    }
    const auto size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url.data(), static_cast<int>(url.size()),
                                          nullptr, 0);
    if (size <= 0) throw Error(ErrorCode::invalid_argument, "The HTTPS URL is not valid UTF-8.");
    std::wstring wide_url(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url.data(), static_cast<int>(url.size()), wide_url.data(), size);
    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.dwHostNameLength = components.dwUrlPathLength = components.dwExtraInfoLength = DWORD(-1);
    components.dwUserNameLength = components.dwPasswordLength = DWORD(-1);
    if (!WinHttpCrackUrl(wide_url.c_str(), static_cast<DWORD>(wide_url.size()), 0, &components) ||
        components.nScheme != INTERNET_SCHEME_HTTPS || components.dwHostNameLength == 0 ||
        components.dwUserNameLength != 0 || components.dwPasswordLength != 0) {
        throw Error(ErrorCode::invalid_argument, "The HTTPS URL has an invalid host or credentials.");
    }
    const std::wstring host(components.lpszHostName, components.dwHostNameLength);
    std::wstring path = components.dwUrlPathLength ?
        std::wstring(components.lpszUrlPath, components.dwUrlPathLength) : L"/";
    if (components.dwExtraInfoLength) path.append(components.lpszExtraInfo, components.dwExtraInfoLength);
    const HttpHandle session(WinHttpOpen(L"CyImageLab/0.2.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                         WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    require_http(static_cast<bool>(session), "Creating an HTTPS session");
    require_http(WinHttpSetTimeouts(session.get(), 10000, 15000, 30000, 30000), "Configuring HTTPS timeouts");
    const HttpHandle connection(WinHttpConnect(session.get(), host.c_str(), components.nPort, 0));
    require_http(static_cast<bool>(connection), "Connecting to the HTTPS host");
    const HttpHandle request(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr,
                                                WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    require_http(static_cast<bool>(request), "Creating the HTTPS request");
    DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    require_http(WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)),
                 "Configuring HTTPS redirects");
    require_http(WinHttpSetOption(request.get(), WINHTTP_OPTION_CLIENT_CERT_CONTEXT, WINHTTP_NO_CLIENT_CERT_CONTEXT, 0),
                 "Disabling the use of a client certificate");
    require_http(WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0),
                 "Sending the HTTPS request");
    require_http(WinHttpReceiveResponse(request.get(), nullptr), "Receiving the HTTPS response");
    DWORD status = 0, length = sizeof(status);
    require_http(WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                     WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX),
                 "Reading the HTTPS status");
    if (status != 200) throw Error(ErrorCode::io, "Model server returned HTTP " + std::to_string(status) + ".");
    std::array<std::uint8_t, 64 * 1024> bytes{};
    DWORD received = 0;
    do {
        require_http(WinHttpReadData(request.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &received),
                     "Reading the HTTPS response");
        if (received) sink(std::span(bytes).first(received));
    } while (received);
}

} // namespace

ProcessRunner native_process_runner() { return native_process_runner({}); }
ProcessRunner native_process_runner(std::function<bool()> cancelled) {
    return [cancelled = std::move(cancelled)](const ProcessRequest& request) {
        return run_process(request, cancelled);
    };
}
ModelFetcher native_https_fetcher() { return fetch_https; }

} // namespace cyimagelab
#elif defined(__linux__)
#include <array>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;

namespace cyimagelab {
namespace {
struct ProcessFd {
    int value = -1;
    ~ProcessFd() { reset(); }
    void reset() { if (value >= 0) { ::close(value); value = -1; } }
};
ProcessResult run_posix_process(const ProcessRequest& request, const std::function<bool()>& cancelled) {
    if (request.executable.empty() || request.timeout.count() <= 0 || !request.max_output_bytes)
        throw Error(ErrorCode::invalid_argument, "Expected an executable, positive timeout and output limit.");
    std::vector<std::string> values{request.executable.string()};
    for (const auto& argument : request.arguments) values.push_back(argument.string());
    std::vector<char*> arguments;
    for (auto& value : values) {
        if (value.find('\0') != std::string::npos) throw Error(ErrorCode::invalid_argument, "A process argument contains a NUL byte.");
        arguments.push_back(value.data());
    }
    arguments.push_back(nullptr);
    ProcessFd input, input_child, output, output_child, diagnostic, diagnostic_child;
    int pair[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) != 0) throw Error(ErrorCode::io, "Could not create process input.");
    input.value = pair[0]; input_child.value = pair[1];
    if (::pipe2(pair, O_CLOEXEC) != 0) throw Error(ErrorCode::io, "Could not create process output.");
    output.value = pair[0]; output_child.value = pair[1];
    if (::pipe2(pair, O_CLOEXEC) != 0) throw Error(ErrorCode::io, "Could not create process diagnostics.");
    diagnostic.value = pair[0]; diagnostic_child.value = pair[1];
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    if (posix_spawn_file_actions_init(&actions) != 0) throw Error(ErrorCode::io, "Could not initialize process actions.");
    if (posix_spawnattr_init(&attributes) != 0) { posix_spawn_file_actions_destroy(&actions); throw Error(ErrorCode::io, "Could not initialize process attributes."); }
    int preparation = 0;
    preparation |= posix_spawn_file_actions_adddup2(&actions, input_child.value, STDIN_FILENO);
    preparation |= posix_spawn_file_actions_adddup2(&actions, output_child.value, STDOUT_FILENO);
    preparation |= posix_spawn_file_actions_adddup2(&actions, diagnostic_child.value, STDERR_FILENO);
    for (const auto fd : {input.value, input_child.value, output.value, output_child.value, diagnostic.value, diagnostic_child.value})
        if (fd > STDERR_FILENO) preparation |= posix_spawn_file_actions_addclose(&actions, fd);
    preparation |= posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP);
    preparation |= posix_spawnattr_setpgroup(&attributes, 0);
    pid_t child = -1;
    const int status = preparation ? preparation : posix_spawn(&child, values.front().c_str(), &actions, &attributes, arguments.data(), environ);
    posix_spawn_file_actions_destroy(&actions); posix_spawnattr_destroy(&attributes);
    if (status != 0) throw Error(ErrorCode::io, "Could not start the image tool (" + std::to_string(status) + ").");
    struct Child {
        pid_t pid;
        bool waited = false;
        ~Child() { ::kill(-pid, SIGKILL); if (!waited) while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {} }
    } process{child};
    input_child.reset(); output_child.reset(); diagnostic_child.reset();
    for (const auto fd : {input.value, output.value, diagnostic.value}) {
        const auto flags = ::fcntl(fd, F_GETFL);
        if (flags < 0 || ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) throw Error(ErrorCode::io, "Could not configure process pipes.");
    }
    ProcessResult result;
    std::size_t written = 0;
    const auto deadline = std::chrono::steady_clock::now() + request.timeout;
    int exit_status = 0;
    const auto read_output = [&](ProcessFd& source, bool error_stream) {
        std::array<char, 16384> bytes;
        for (;;) {
            const auto count = ::read(source.value, bytes.data(), bytes.size());
            if (count == 0) { source.reset(); return; }
            if (count < 0) {
                if (errno == EINTR) continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK) return;
                throw Error(ErrorCode::io, "Could not read the image tool output.");
            }
            const auto length = static_cast<std::size_t>(count);
            if (result.output.size() + result.diagnostic.size() > request.max_output_bytes - std::min(length, request.max_output_bytes)
                || length > request.max_output_bytes)
                throw Error(ErrorCode::limit, "The image tool exceeded the output limit.");
            if (error_stream) result.diagnostic.append(bytes.data(), length);
            else result.output.insert(result.output.end(), bytes.begin(), bytes.begin() + count);
        }
    };
    while (!process.waited || output.value >= 0 || diagnostic.value >= 0) {
        if (cancelled && cancelled()) throw Error(ErrorCode::unavailable, "The image tool was cancelled.");
        if (std::chrono::steady_clock::now() >= deadline) throw Error(ErrorCode::limit, "The image tool timed out.");
        if (input.value >= 0 && written == request.input.size()) input.reset();
        pollfd streams[]{{output.value, POLLIN, 0}, {diagnostic.value, POLLIN, 0}, {input.value, POLLOUT, 0}};
        const auto ready = ::poll(streams, 3, 20);
        if (ready < 0 && errno != EINTR) throw Error(ErrorCode::io, "Could not poll the image tool.");
        if (streams[0].revents & (POLLIN | POLLHUP | POLLERR)) read_output(output, false);
        if (streams[1].revents & (POLLIN | POLLHUP | POLLERR)) read_output(diagnostic, true);
        if (input.value >= 0 && (streams[2].revents & (POLLOUT | POLLHUP | POLLERR))) {
            const auto sent = ::send(input.value, request.input.data() + written, request.input.size() - written, MSG_NOSIGNAL);
            if (sent > 0) written += static_cast<std::size_t>(sent);
            else if (sent < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) input.reset();
        }
        if (!process.waited) {
            const auto state = ::waitpid(child, &exit_status, WNOHANG);
            if (state == child) { process.waited = true; input.reset(); }
            else if (state < 0 && errno != EINTR) throw Error(ErrorCode::io, "Could not wait for the image tool.");
        }
    }
    result.exit_code = WIFEXITED(exit_status) ? WEXITSTATUS(exit_status) : 128 + WTERMSIG(exit_status);
    return result;
}
}
ProcessRunner native_process_runner() { return native_process_runner({}); }
ProcessRunner native_process_runner(std::function<bool()> cancelled) {
    return [cancelled = std::move(cancelled)](const ProcessRequest& request) { return run_posix_process(request, cancelled); };
}
ModelFetcher native_https_fetcher() {
#ifdef CYIMAGELAB_WITH_CURL
    return make_curl_fetcher("libcurl.so.4");
#else
    throw Error(ErrorCode::unavailable, "Enable CYIMAGELAB_WITH_CURL for the Linux HTTPS downloader.");
#endif
}
} // namespace cyimagelab
#else
namespace cyimagelab {

ProcessRunner native_process_runner() {
    throw Error(ErrorCode::unavailable, "Supply a ProcessRunner on this platform.");
}

ProcessRunner native_process_runner(std::function<bool()>) { return native_process_runner(); }

ModelFetcher native_https_fetcher() {
    throw Error(ErrorCode::unavailable, "Supply a ModelFetcher on this platform.");
}

} // namespace cyimagelab
#endif
