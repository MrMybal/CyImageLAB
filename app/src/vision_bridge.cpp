#include "ai.hpp"

#include <cyimagelab/tools.hpp>
#include <cyimagelab/ui/workspace.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace cyimagelab::app {
namespace {

Json run(const ProcessRequest& request, std::function<bool()> cancelled = {}) {
    const auto reply = native_process_runner(std::move(cancelled))(request);
    if (reply.exit_code != 0) {
        throw std::runtime_error(reply.diagnostic.empty() ? "CyToolsCore could not run the vision operation."
                                                         : reply.diagnostic);
    }
    return Json::parse(reply.output);
}

ProcessRequest vision_host(const std::filesystem::path& tool, std::string_view command) {
#ifdef _WIN32
    return {tool / "runtime/python.exe", {"-I", "-B", tool / "tool.py", command}, {}};
#else
    return {tool / "runtime/bin/python3", {"-I", "-B", tool / "tool.py", command}, {}};
#endif
}

} // namespace

std::vector<VisionProvider> vision_providers() {
    auto request = vision_host(executable_directory() / "CyImageLab-data/cytools", "--vision-providers");
    request.timeout = std::chrono::seconds(8);
    request.max_output_bytes = 64 * 1024;
    const auto catalog = run(request);
    std::vector<VisionProvider> providers;
    for (const auto& row : catalog) {
        providers.push_back({row.at("id"), row.at("label"), row.at("endpoint"), row.at("credential_env"),
                             row.at("credential_required")});
    }
    return providers;
}

AnalysisResult describe_image(const AppConfig& config, const Pixels& pixels, const VisionSettings& settings,
                              const VisionCancellation& cancel) {
    const auto tool = config.data_directory / "cytools";
    const auto preview = ui::make_image_preview(pixels, 1536);
    const auto input = Json{{"png", encode_png_base64(preview.width, preview.height, preview.rgba)},
        {"width", pixels.width}, {"height", pixels.height}, {"frame", pixels.frame},
        {"provider", settings.provider.id}, {"model", settings.model}, {"endpoint", settings.endpoint},
        {"prompt", settings.prompt}, {"credential_env", settings.credential_env}, {"french", settings.french}}.dump();
    auto request = vision_host(tool, "--desktop-vision");
    request.input = {reinterpret_cast<const std::uint8_t*>(input.data()), input.size()};
    request.timeout = std::chrono::minutes(4);
    request.max_output_bytes = 1024 * 1024;
    const auto reply = run(request, [&cancel] { return cancel.cancelled(); });
    AnalysisResult result;
    result.analyzer = "cymcp-vision";
    result.task = Task::vision;
    result.status = reply.at("status") == "completed" ? Status::completed : Status::inconclusive;
    result.diagnostic = reply.value("diagnostic", std::string{});
    result.fields = {{"provider", settings.provider.id, {}}, {"model", settings.model, {}}};
    const auto& vision = reply.at("vision");
    result.vision = ImageDescription{pixels.width, pixels.height, pixels.frame, vision.at("caption"), {}};
    for (const auto& item : vision.at("annotations")) {
        // Boxes come from a remote model: keep only finite boxes and clip them to the frame.
        const auto& bounds = item.at("region");
        const auto number = [&](const char* key) {
            const auto& value = bounds.at(key);
            return value.is_number() ? value.get<double>() : std::numeric_limits<double>::quiet_NaN();
        };
        const auto x0 = std::clamp(number("x"), 0.0, static_cast<double>(pixels.width));
        const auto y0 = std::clamp(number("y"), 0.0, static_cast<double>(pixels.height));
        const auto x1 = std::clamp(number("x") + number("width"), 0.0, static_cast<double>(pixels.width));
        const auto y1 = std::clamp(number("y") + number("height"), 0.0, static_cast<double>(pixels.height));
        if (!std::isfinite(x0) || !std::isfinite(y0) || !std::isfinite(x1) || !std::isfinite(y1) || x1 - x0 < 1 || y1 - y0 < 1)
            continue;
        const auto x = static_cast<std::size_t>(x0), y = static_cast<std::size_t>(y0);
        const auto label = item.at("label").is_string() ? item.at("label").get<std::string>() : std::string{};
        result.vision->annotations.push_back({label,
            Region{x, y, static_cast<std::size_t>(x1) - x, static_cast<std::size_t>(y1) - y}, {}, {}, {}, {}});
    }
    return result;
}

} // namespace cyimagelab::app
