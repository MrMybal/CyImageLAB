#include "services.hpp"

#include <algorithm>
#include <array>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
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
    const auto config = app::load_config(app::utf8_path(args.value("config", std::string{})));
    cyimagelab::AnalysisOptions options;
    options.reference = reference ? &*reference : nullptr;
    options.decode.frame = args.at("frame").get<std::size_t>();
    for (const auto& name : args.at("tasks")) {
        const auto task = std::ranges::find_if(tasks, [&](const auto& item) { return name == item.first; });
        if (task == tasks.end()) throw std::runtime_error("Unknown forensic analysis task.");
        options.tasks.push_back(task->second);
    }
    const bool needs_models = std::ranges::any_of(options.tasks, [](Task task) {
        return task == Task::vision || task == Task::synthetic || task == Task::manipulation || task == Task::hidden_data;
    });
    const auto selected = config.data.find("model_profiles");
    const bool models_enabled = selected == config.data.end() || !selected->is_array() || !selected->empty();
    const app::WorkspaceEngine workspace(config, needs_models && models_enabled ? app::query_model_hub(config)
                                                                                : app::ModelHubCatalog{});
    if (!workspace.model_hub.error.empty()) std::cerr << workspace.model_hub.error << '\n';
    for (const auto& diagnostic : workspace.diagnostics) std::cerr << diagnostic << '\n';
    options.models = workspace.model_store ? &*workspace.model_store : nullptr;
    return Json::parse(cyimagelab::report_json(workspace.engine.analyze(image, options), false));
}

} // namespace

int worker_main(int argc, const std::vector<std::string>& argv) {
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    try {
        if (argc == 4 && argv[1] == "--download-model") {
            app::install_model(app::load_config(app::utf8_path(argv[3])), argv[2]);
            return 0;
        }
        if (argc != 2) throw std::runtime_error("Expected a CyToolsCore worker operation.");
        const auto request = Json::parse(std::cin);
        if (request.at("protocolVersion") != "1.0") throw std::runtime_error("Unsupported worker protocol.");
        const auto& parameters = request.at("parameters");
        const std::string_view operation = argv[1];
        if (operation == "analyze_image") std::cout << analyze(parameters).dump();
        else throw std::runtime_error("Unknown worker operation.");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> arguments;
    for (int i = 0; i < argc; ++i) arguments.push_back(app::path_utf8(argv[i]));
    return worker_main(argc, arguments);
}
#else
int main(int argc, char** argv) { return worker_main(argc, {argv, argv + argc}); }
#endif
