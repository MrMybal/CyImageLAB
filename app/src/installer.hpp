#pragma once

#include <atomic>
#include <filesystem>
#include <future>
#include <optional>
#include <string>

#ifdef _WIN32
#include <windows.h>
#endif

namespace cyimagelab::app {

class Installer {
public:
    enum class Operation { startup, confirm, automatic_check, manual_check };
    struct Reply {
        Operation operation;
        int code;
        std::string status, message;
        bool offline = false;
        bool skipped = false;
    };

    Installer();
    ~Installer();
    [[nodiscard]] bool managed() const { return !directory_.empty(); }
    [[nodiscard]] bool ready() const;
    [[nodiscard]] std::optional<Reply> startup();
    void start(Operation);
    [[nodiscard]] std::optional<Reply> poll();
    [[nodiscard]] bool show_window(bool rollback, std::string& error);

private:
    std::filesystem::path directory_;
    bool automatic_checks_ = false;
    std::atomic_bool cancelled_ = false;
    std::future<Reply> pending_;
#ifdef _WIN32
    HANDLE window_process_ = nullptr;
#else
    int window_process_ = 0;
#endif
};

} // namespace cyimagelab::app
