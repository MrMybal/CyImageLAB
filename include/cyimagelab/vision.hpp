#pragma once

#include <cyimagelab/tools.hpp>

namespace cyimagelab {

enum class LocalModelBackend { florence2, qwen25vl, sam2, dda, univfd, catnet2, wam, safire };

struct LocalModelProfile {
    std::string id;
    std::string revision;
    LocalModelBackend backend;
    std::vector<ModelArtifact> artifacts;
};

[[nodiscard]] std::vector<LocalModelProfile> load_model_catalog(const std::filesystem::path&);

struct LocalModelRuntime {
    std::filesystem::path python;
    std::filesystem::path worker;
    ProcessRunner runner;
    std::string device = "cpu"; // cpu, cuda or cuda:N
    std::chrono::milliseconds timeout = std::chrono::minutes(10);
};

struct BoxPrompt {
    Region region;
    std::string label;
};

struct VisionRequest {
    bool describe = true;
    bool detect_objects = true;
    bool read_text = false;
    bool segment_phrase = false; // Florence-2 phrase segmentation.
    std::string query; // Optional grounding or segmentation phrase.
    std::vector<BoxPrompt> boxes; // SAM 2 input in the decoded image's pixel coordinates.
};

[[nodiscard]] ImageDescription run_vision(const Pixels&, const ModelStore&, const LocalModelProfile&,
                                          const LocalModelRuntime&, const VisionRequest& = {});

[[nodiscard]] std::shared_ptr<const Analyzer> make_vision_analyzer(
    LocalModelProfile, LocalModelRuntime, VisionRequest = {}, std::optional<LocalModelProfile> sam_refiner = {});

[[nodiscard]] std::shared_ptr<const Analyzer> make_synthetic_detector(LocalModelProfile, LocalModelRuntime);

struct CatNetOptions {
    std::size_t tile_side = 512;
    std::size_t overlap = 64;
};

[[nodiscard]] std::shared_ptr<const Analyzer> make_catnet_analyzer(
    LocalModelProfile, LocalModelRuntime, CatNetOptions = {});

struct WamOptions {
    double detection_threshold = 0.65;
    std::size_t min_detection_pixels = 64; // On the WAM model's 256 by 256 grid.
    unsigned hamming_tolerance = 3;
    std::size_t max_messages = 8;
};

struct WatermarkMessage {
    std::size_t label;
    std::string bits;
    Region region;
    std::size_t area; // Labelled pixels in the decoded image.
    double mean_detection_score;
};

struct WamResult {
    Map detection;
    Map labels; // Zero is unassigned. Positive labels identify messages.
    std::vector<WatermarkMessage> messages;
};

[[nodiscard]] WamResult run_wam(const Pixels&, const ModelStore&, const LocalModelProfile&,
                                 const LocalModelRuntime&, WamOptions = {});
[[nodiscard]] std::shared_ptr<const Analyzer> make_wam_analyzer(
    LocalModelProfile, LocalModelRuntime, WamOptions = {});

struct SafireOptions {
    std::size_t max_sources = 3;
    std::size_t points_per_side = 8;
    std::size_t points_per_batch = 8;
};

struct SafireResult {
    Map partition; // Zero is unassigned. Positive labels are candidate source groups.
    Map confidence; // Relative score of the selected group.
    std::size_t sources;
};

[[nodiscard]] SafireResult run_safire(const Pixels&, const ModelStore&, const LocalModelProfile&,
                                       const LocalModelRuntime&, SafireOptions = {});
[[nodiscard]] std::shared_ptr<const Analyzer> make_safire_analyzer(
    LocalModelProfile, LocalModelRuntime, SafireOptions = {});

} // namespace cyimagelab
