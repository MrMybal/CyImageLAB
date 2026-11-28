#pragma once

#include "installer.hpp"
#include "services.hpp"

#include "platform.hpp"

namespace cyimagelab::app {

class Desktop {
public:
    Desktop(NativeWindow, NativeRenderer*, const AppConfig&, Installer&, std::optional<Installer::Reply>, std::string updated_from);
    ~Desktop();
    void open(const std::filesystem::path&);
    void draw();
    void poll_installer();
    [[nodiscard]] bool prepare_close();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cyimagelab::app
