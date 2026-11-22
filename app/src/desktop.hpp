#pragma once

#include "services.hpp"

#include <windows.h>
#include <d3d11.h>

namespace cyimagelab::app {

class Desktop {
public:
    Desktop(HWND, ID3D11Device*, const AppConfig&);
    ~Desktop();
    void open(const std::filesystem::path&);
    void draw();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cyimagelab::app
