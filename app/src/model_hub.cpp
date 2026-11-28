#include "model_hub.hpp"
#include "services.hpp"

#include <cymodelhub/client.hpp>

#include <algorithm>
#include <ranges>

namespace cyimagelab::app {
namespace {
namespace fs = std::filesystem;
using cymodelhub::Availability;

cymodelhub::Client client(const AppConfig& config) {
    cymodelhub::Options options;
    options.service_executable = config.path("cymodelhub_service");
    return cymodelhub::Client(std::move(options));
}

std::string diagnostic(const cymodelhub::Error& error) {
    if (error.code == "ServiceUnavailable")
        return std::string("CyModelHub is unavailable. Install it or set the service path. ") + model_hub_setup_url;
    return "CyModelHub (" + error.code + "): " + error.what();
}

struct Group {
    cymodelhub::Package package;
    std::string url; // Single file supplied by an explicit URL instead of a Hugging Face snapshot.
    std::vector<std::size_t> artifact_indices;
};

std::vector<Group> groups(const LocalModelProfile& profile) {
    constexpr std::string_view hf = "https://huggingface.co/";
    std::vector<Group> result;
    for (std::size_t i = 0; i < profile.artifacts.size(); ++i) {
        const auto& artifact = profile.artifacts[i];
        const auto url = std::string_view(artifact.url);
        std::string repository, revision;
        const auto marker = url.find("/resolve/", hf.size());
        if (url.starts_with(hf) && marker != std::string_view::npos) {
            const auto path = url.substr(marker + std::string_view("/resolve/").size());
            const auto slash = path.find('/');
            if (slash != std::string_view::npos && path.substr(slash + 1) == artifact.file_name) {
                repository = url.substr(hf.size(), marker - hf.size());
                revision = path.substr(0, slash);
            }
        }
        auto group = std::ranges::find_if(result, [&](const Group& current) {
            return !repository.empty() && current.package.repository == repository &&
                   current.package.revision == revision;
        });
        if (group == result.end()) {
            Group next;
            next.package.name = profile.id;
            next.package.application = "CyImageLab";
            next.package.repository = std::move(repository);
            next.package.revision = std::move(revision);
            if (next.package.repository.empty()) next.url = artifact.url;
            result.push_back(std::move(next));
            group = std::prev(result.end());
        }
        group->artifact_indices.push_back(i);
        group->package.files.push_back({artifact.file_name, artifact.size, artifact.sha256, {}});
    }
    // A single-file package names its actual entry. Multi-file engines open the snapshot folder.
    for (auto& group : result) {
        if (group.package.files.size() == 1) group.package.entry = group.package.files.front().path;
    }
    return result;
}

SharedModel resolve_profile(cymodelhub::Client& hub, const LocalModelProfile& profile, bool install) {
    SharedModel result{"ready", std::vector<fs::path>(profile.artifacts.size())};
    for (const auto& group : groups(profile)) {
        cymodelhub::Requirement need;
        need.repository = group.package.repository;
        need.revision = group.package.revision;
        need.files = group.package.files;
        need.integrity = "hashes";
        if (!group.url.empty()) need.file = need.files.front().path;
        auto found = hub.check(need);
        if (install && found.status == Availability::unverified && found.model) {
            if (found.model->folder && !found.model->complete) {
                (void)hub.wait(hub.register_model(found.path, group.package));
            } else {
                (void)hub.wait(hub.verify(found.model->id));
            }
            found = hub.check(need);
        }
        if (install && (found.status == Availability::absent || found.status == Availability::incomplete ||
                        found.status == Availability::installing)) {
            cymodelhub::InstallRequest request;
            if (group.url.empty()) {
                request.package = group.package;
                request.filename = group.package.name + "-" + group.package.revision;
            } else {
                request.url = group.url;
                request.filename = need.files.front().path;
                request.sha256 = need.files.front().sha256;
            }
            (void)hub.wait(hub.install(std::move(request)));
            found = hub.check(need);
        }
        if (!found.ready()) {
            if (install) {
                auto message = profile.id + " — CyModelHub: " + found.status_name;
                for (const auto& reason : found.reasons) message += " · " + reason;
                throw std::runtime_error(message);
            }
            return {found.status_name, {}};
        }

        const auto entry = found.entry.empty() ? found.path : found.entry;
        for (std::size_t i = 0; i < need.files.size(); ++i) {
            const auto file = utf8_path(need.files[i].path);
            std::error_code error;
            const auto path = need.files.size() == 1 && entry.filename() == file && fs::is_regular_file(entry, error)
                ? entry : found.root / file;
            if (!path.is_absolute() || !fs::is_regular_file(path, error))
                throw std::runtime_error("Missing shared model file: " + need.files[i].path);
            result.files[group.artifact_indices[i]] = path;
        }
    }
    return result;
}
} // namespace

bool ModelHubCatalog::ready(std::string_view id) const {
    const auto found = profiles.find(id);
    return found != profiles.end() && found->second.status == "ready" && !found->second.files.empty();
}

ModelHubCatalog query_model_hub(const AppConfig& config) {
    ModelHubCatalog result;
    try {
        auto hub = client(config);
        std::size_t total = 0;
        for (auto& installed : hub.list({.limit = 50}, &total)) {
            if (!installed.missing) result.names.push_back(std::move(installed.name));
        }
        result.total = total;
        for (const auto& profile : model_profiles(config)) {
            result.profiles.emplace(profile.id, resolve_profile(hub, profile, false));
        }
    } catch (const cymodelhub::Error& error) {
        result.error = diagnostic(error);
        if (error.code == "ServiceUnavailable") result.total.reset();
    } catch (const std::exception& error) {
        result.error = error.what();
    }
    return result;
}

void install_model(const AppConfig& config, std::string_view id) {
    const auto catalog = model_profiles(config);
    const auto profile = std::ranges::find(catalog, id, &LocalModelProfile::id);
    if (profile == catalog.end()) throw std::runtime_error("Unknown model profile: " + std::string(id));
    try {
        auto hub = client(config);
        (void)resolve_profile(hub, *profile, true);
    } catch (const cymodelhub::Error& error) {
        throw std::runtime_error(diagnostic(error));
    }
}

} // namespace cyimagelab::app
