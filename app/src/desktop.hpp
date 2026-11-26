#pragma once

#include "installer.hpp"
#include "services.hpp"

#include <windows.h>
#include <d3d11.h>

namespace cyimagelab::app {

class Desktop {
public:
    Desktop(HWND, ID3D11Device*, const AppConfig&, Installer&, std::optional<Installer::Reply>, std::string updated_from);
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
