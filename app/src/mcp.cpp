#include "services.hpp"

#include <iostream>
#include <process.h>

int wmain(int argc, wchar_t** argv) {
    try {
        const auto tool = cyimagelab::app::executable_directory() / "CyImageLab-data/cytools";
        const auto python = tool / "runtime/python.exe";
        if (!std::filesystem::is_regular_file(python)) throw std::runtime_error("CyToolsCore runtime is missing.");
        const std::vector<std::wstring> prefix{L"python.exe", L"-I", L"-B", (tool / "tool.py").wstring()};
        std::vector<const wchar_t*> arguments;
        // The CRT spawn APIs join argv without quoting individual values on Windows.
        const auto quote = [](std::wstring_view value) {
            std::wstring quoted = L"\"";
            std::size_t slashes = 0;
            for (const auto character : value) {
                if (character == L'\\') { ++slashes; continue; }
                quoted.append(character == L'\"' ? slashes * 2 + 1 : slashes, L'\\');
                quoted += character;
                slashes = 0;
            }
            quoted.append(slashes * 2, L'\\');
            quoted += L'\"';
            return quoted;
        };
        std::vector<std::wstring> quoted;
        for (const auto& value : prefix) quoted.push_back(quote(value));
        for (int i = 1; i < argc; ++i) quoted.push_back(quote(argv[i]));
        for (const auto& value : quoted) arguments.push_back(value.c_str());
        arguments.push_back(nullptr);
        const auto status = _wspawnv(_P_WAIT, python.c_str(), arguments.data());
        if (status == -1) throw std::runtime_error("Could not start CyToolsCore.");
        return static_cast<int>(status);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
