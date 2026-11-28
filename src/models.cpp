#include <cyimagelab/cyimagelab.hpp>

#include "temp.hpp"

#include <picosha2.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <system_error>
#include <utility>

namespace cyimagelab {
namespace {

bool file_component(std::string_view text) {
    return !text.empty() && text.size() <= 128 && text != "." && text != ".." && text.back() != '.' &&
           std::all_of(text.begin(), text.end(), [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
           });
}

void validate(const ModelArtifact& artifact) {
    const auto url = std::string_view(artifact.url);
    const auto authority = url.starts_with("https://") ? url.substr(8) : std::string_view{};
    const auto host = authority.substr(0, authority.find_first_of("/?#"));
    if (!file_component(artifact.id) || !file_component(artifact.version) ||
        !file_component(artifact.file_name) || artifact.size == 0 ||
        host.empty() || host.find('@') != std::string_view::npos || url.find('\0') != std::string_view::npos ||
        url.find_first_of(" \t\n\r\\") != std::string_view::npos ||
        artifact.sha256.size() != 64 || !std::all_of(artifact.sha256.begin(), artifact.sha256.end(), [](char c) {
            return (c >= 'a' && c <= 'f') || (c >= '0' && c <= '9');
        })) {
        throw Error(ErrorCode::invalid_argument, "Invalid model artifact descriptor.");
    }
}

std::filesystem::path target_path(const std::filesystem::path& directory, const ModelArtifact& artifact) {
    return directory / artifact.id / artifact.version / artifact.sha256 / artifact.file_name;
}

bool matches_file(const std::filesystem::path& path, const ModelArtifact& artifact) {
    std::error_code error;
    if (std::filesystem::file_size(path, error) != artifact.size || error) {
        return false;
    }

    std::ifstream file(path, std::ios::binary);
    picosha2::hash256_one_by_one hash;
    std::array<char, 64 * 1024> buffer{};
    std::uint64_t size = 0;
    while (file) {
        file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const auto length = static_cast<std::uint64_t>(file.gcount());
        if (length > artifact.size - size) return false;
        size += length;
        hash.process(buffer.begin(), buffer.begin() + file.gcount());
    }
    if (!file.eof() || file.bad() || size != artifact.size) return false;
    hash.finish();
    return picosha2::get_hash_hex_string(hash) == artifact.sha256;
}

} // namespace

ModelStore::ModelStore(std::filesystem::path directory) : ModelStore(std::move(directory), {}) {}

ModelStore::ModelStore(std::filesystem::path directory, SharedPaths shared_paths)
    : shared_paths_(std::move(shared_paths)) {
    if (directory.empty()) throw Error(ErrorCode::invalid_argument, "A model store directory is required.");
    directory_ = std::filesystem::absolute(std::move(directory));
}

std::optional<std::filesystem::path> ModelStore::locate(const ModelArtifact& artifact) const {
    validate(artifact);
    if (shared_paths_) {
        auto shared = shared_paths_(artifact);
        if (shared && shared->is_absolute() && matches_file(*shared, artifact)) return shared;
    }
    auto path = target_path(directory_, artifact);
    if (matches_file(path, artifact)) return path;
    return std::nullopt;
}

std::filesystem::path ModelStore::install(const ModelArtifact& artifact, const ModelFetcher& fetch) const {
    validate(artifact);
    const auto target = target_path(directory_, artifact);
    if (matches_file(target, artifact)) return target;
    if (!fetch) throw Error(ErrorCode::unavailable, "No model download transport is configured.");

    std::error_code error;
    std::filesystem::create_directories(target.parent_path(), error);
    if (error) throw Error(ErrorCode::io, "Cannot create the model store directory.");
    detail::TempDirectory staging(target.parent_path());
    const auto part = staging.path("artifact");
    std::ofstream file(part, std::ios::binary);
    if (!file) throw Error(ErrorCode::io, "Cannot open the staged model file.");

    picosha2::hash256_one_by_one hash;
    std::uint64_t size = 0;
    fetch(artifact.url, [&](std::span<const std::uint8_t> bytes) {
        if (bytes.empty()) return;
        if (bytes.size() > artifact.size - size ||
            bytes.size() > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) {
            throw Error(ErrorCode::integrity, "The downloaded model exceeds the expected size.");
        }
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file) throw Error(ErrorCode::io, "Cannot write to the staged model file.");
        hash.process(bytes.begin(), bytes.end());
        size += bytes.size();
    });
    file.close();
    if (!file) throw Error(ErrorCode::io, "Cannot finalize the staged model file.");
    hash.finish();
    if (size != artifact.size || picosha2::get_hash_hex_string(hash) != artifact.sha256) {
        throw Error(ErrorCode::integrity, "The downloaded model does not match its expected size and SHA-256.");
    }
    std::filesystem::rename(part, target, error);
    if (error && !matches_file(target, artifact)) throw Error(ErrorCode::io, "Cannot publish the verified model.");
    return target;
}

} // namespace cyimagelab
