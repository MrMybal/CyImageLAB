#pragma once

#include <cyimagelab/cyimagelab.hpp>

#include <fstream>
#include <limits>
#include <random>

namespace cyimagelab::detail {

class TempDirectory {
public:
    explicit TempDirectory(const std::filesystem::path& parent = std::filesystem::temp_directory_path()) {
        std::random_device random;
        for (auto attempt = 0; attempt < 16; ++attempt) {
            auto candidate = parent / ("cyimagelab-" + std::to_string(random()) + "-" + std::to_string(random()));
            std::error_code error;
            if (std::filesystem::create_directory(candidate, error)) {
                directory_ = std::move(candidate);
                return;
            }
            if (error) break;
        }
        throw Error(ErrorCode::io, "Cannot create a temporary directory.");
    }

    TempDirectory(const TempDirectory&) = delete;
    TempDirectory& operator=(const TempDirectory&) = delete;

    ~TempDirectory() {
        std::error_code ignored;
        // External tools run in this directory and may leave their own files: remove the whole unique tree.
        if (!directory_.empty()) std::filesystem::remove_all(directory_, ignored);
    }

    [[nodiscard]] const std::filesystem::path& directory() const noexcept { return directory_; }

    [[nodiscard]] std::filesystem::path path(std::string_view name) {
        files_.push_back(directory_ / name);
        return files_.back();
    }

private:
    std::filesystem::path directory_;
    std::vector<std::filesystem::path> files_;
};

inline void write_file(const std::filesystem::path& path, std::span<const std::uint8_t> bytes) {
    if (bytes.size() > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max())) {
        throw Error(ErrorCode::limit, "Temporary file exceeds the write limit.");
    }
    std::ofstream file(path, std::ios::binary);
    if (!bytes.empty()) file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();
    if (!file) throw Error(ErrorCode::io, "Cannot prepare a temporary file for an image tool.");
}

} // namespace cyimagelab::detail
