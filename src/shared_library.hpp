#pragma once

#include <cyimagelab/cyimagelab.hpp>

#include <bit>

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace cyimagelab::detail {

class SharedLibrary {
public:
    explicit SharedLibrary(const std::filesystem::path& path) {
        if (path.empty()) throw Error(ErrorCode::invalid_argument, "A shared library path is required.");
#ifdef _WIN32
        const auto absolute = std::filesystem::absolute(path);
        handle_ = LoadLibraryExW(absolute.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
#else
        const auto library = path.has_parent_path() ? std::filesystem::absolute(path) : path;
        handle_ = dlopen(library.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
        if (!handle_) throw Error(ErrorCode::unavailable, "Cannot load the configured shared library.");
    }
    SharedLibrary(const SharedLibrary&) = delete;
    SharedLibrary& operator=(const SharedLibrary&) = delete;
    ~SharedLibrary() {
#ifdef _WIN32
        FreeLibrary(handle_);
#else
        dlclose(handle_);
#endif
    }

    template<class Function>
    Function symbol(const char* name) const {
#ifdef _WIN32
        const auto address = GetProcAddress(handle_, name);
#else
        const auto address = dlsym(handle_, name);
#endif
        if (!address) throw Error(ErrorCode::unavailable, "Missing shared library symbol: " + std::string(name));
        return std::bit_cast<Function>(address);
    }

private:
#ifdef _WIN32
    HMODULE handle_ = nullptr;
#else
    void* handle_ = nullptr;
#endif
};

} // namespace cyimagelab::detail
