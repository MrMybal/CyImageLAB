#pragma once

#include <cyimagelab/forensic.hpp>

namespace cyimagelab {

struct PerceptualHash {
    std::array<std::uint8_t, 32> bytes;
    int quality; // PDQ quality, 0 through 100.
};

[[nodiscard]] PerceptualHash perceptual_hash(const Pixels&);
[[nodiscard]] unsigned perceptual_distance(const PerceptualHash&, const PerceptualHash&) noexcept;

struct VisualIndexOptions {
    std::size_t max_entries = 4096;
    bool index_local_features = false;
    RegistrationOptions registration{1024, 400, 12, 3.0, false};
};

struct VisualSearchOptions {
    unsigned max_distance = 31;
    int min_quality = 20;
    std::size_t max_matches = 20;
};

struct VisualMatch {
    std::string id;
    unsigned distance;
    std::optional<Alignment> alignment; // Indexed image to query.
};

class VisualIndex {
public:
    explicit VisualIndex(VisualIndexOptions = {});
    ~VisualIndex();
    VisualIndex(VisualIndex&&) noexcept;
    VisualIndex& operator=(VisualIndex&&) noexcept;
    VisualIndex(const VisualIndex&) = delete;
    VisualIndex& operator=(const VisualIndex&) = delete;

    void add(std::string id, const Pixels&);
    [[nodiscard]] std::size_t size() const noexcept;
    [[nodiscard]] std::vector<VisualMatch> search(const Pixels&, VisualSearchOptions = {}) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cyimagelab
