#include "services.hpp"

#include <algorithm>
#include <array>
#include <fcntl.h>
#include <io.h>
#include <iostream>

namespace {
namespace app = cyimagelab::app;
using cyimagelab::Task;
using app::Json;

constexpr std::array tasks{
    std::pair{"metadata", Task::metadata}, std::pair{"provenance", Task::provenance},
    std::pair{"manipulation", Task::manipulation}, std::pair{"camera", Task::camera},
    std::pair{"synthetic", Task::synthetic}, std::pair{"hidden-data", Task::hidden_data},
    std::pair{"barcode", Task::barcode}, std::pair{"ocr", Task::ocr},
    std::pair{"vision", Task::vision}, std::pair{"forensic", Task::forensic}
};

Json analyze(const Json& args) {
    const auto image = cyimagelab::Image::open(app::utf8_path(args.at("image").get<std::string>()));
    std::optional<cyimagelab::Image> reference;
    if (args.contains("reference"))
        reference = cyimagelab::Image::open(app::utf8_path(args.at("reference").get<std::string>()));
    const app::WorkspaceEngine workspace(app::load_config(app::utf8_path(args.value("config", std::string{}))));
    for (const auto& diagnostic : workspace.diagnostics) std::cerr << diagnostic << '\n';
    cyimagelab::AnalysisOptions options;
    options.reference = reference ? &*reference : nullptr;
    options.models = workspace.model_store ? &*workspace.model_store : nullptr;
    options.decode.frame = args.at("frame").get<std::size_t>();
    for (const auto& name : args.at("tasks")) {
        const auto task = std::ranges::find_if(tasks, [&](const auto& item) { return name == item.first; });
        if (task == tasks.end()) throw std::runtime_error("Unknown forensic analysis task.");
        options.tasks.push_back(task->second);
    }
    return Json::parse(cyimagelab::report_json(workspace.engine.analyze(image, options), false));
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    try {
        if (argc == 4 && std::wstring_view(argv[1]) == L"--download-model") {
            app::install_model(app::load_config(argv[3]), app::path_utf8(argv[2]));
            return 0;
        }
        if (argc != 2) throw std::runtime_error("Expected a CyToolsCore worker operation.");
        const auto request = Json::parse(std::cin);
        if (request.at("protocolVersion") != "1.0") throw std::runtime_error("Unsupported worker protocol.");
        const auto& parameters = request.at("parameters");
        const std::wstring_view operation = argv[1];
        if (operation == L"analyze_image") std::cout << analyze(parameters).dump();
        else throw std::runtime_error("Unknown worker operation.");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
