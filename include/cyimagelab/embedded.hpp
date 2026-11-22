#pragma once

#include <cyimagelab/tools.hpp>

namespace cyimagelab {

enum class EmbeddedKind { thumbnail, preview, auxiliary, secondary };

struct EmbeddedImage {
    std::string id;
    EmbeddedKind kind;
    std::string role; // Metadata tag or auxiliary type.
    std::optional<Image> encoded;
    std::optional<Pixels> pixels;
    std::string diagnostic;
};

struct EmbeddedOptions {
    Limits limits;
    std::size_t max_items = 8;
    std::size_t max_total_bytes = 16 * 1024 * 1024;
};

[[nodiscard]] std::vector<EmbeddedImage> read_embedded_previews(
    const Image&, const std::filesystem::path& exiftool, const ProcessRunner&, EmbeddedOptions = {});

// Includes thumbnails, auxiliary images and additional top-level images.
[[nodiscard]] std::vector<EmbeddedImage> read_heif_images(
    const Image&, const std::filesystem::path& libheif_runtime, EmbeddedOptions = {});

struct PreviewComparison {
    Map difference;
    double mean_difference;
    double aspect_ratio_ratio;
};

// Fits the preview to the image extent after a caller-supplied orientation correction.
[[nodiscard]] PreviewComparison compare_embedded_preview(const Pixels& main, const Pixels& preview);

[[nodiscard]] std::shared_ptr<const Analyzer> make_embedded_previews_analyzer(
    std::filesystem::path exiftool, ProcessRunner, EmbeddedOptions = {});
[[nodiscard]] std::shared_ptr<const Analyzer> make_heif_images_analyzer(
    std::filesystem::path libheif_runtime, EmbeddedOptions = {});

} // namespace cyimagelab
