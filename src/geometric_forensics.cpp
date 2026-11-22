#include <cyimagelab/forensic.hpp>
#include <cyimagelab/visual_index.hpp>

#include "detail.hpp"

#include <algorithm>
#include <unordered_map>

#ifdef CYIMAGELAB_WITH_OPENCV
#include <opencv2/calib3d.hpp>
#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>

#include <cmath>
#include <limits>

namespace cyimagelab {
namespace {

void validate(const RegistrationOptions& options) {
    if (options.max_feature_side < 64 || options.max_feature_side > 4096 ||
        options.max_features < 32 || options.max_features > 10000 ||
        options.min_inliers < 4 || options.min_inliers > static_cast<std::size_t>(options.max_features) ||
        !std::isfinite(options.reprojection_error) || options.reprojection_error <= 0 ||
        options.reprojection_error > 50) {
        throw Error(ErrorCode::invalid_argument, "Invalid geometric analysis options.");
    }
}

struct Features {
    std::vector<cv::KeyPoint> keypoints;
    cv::Mat descriptors;
};

Features features(const Pixels& pixels, const RegistrationOptions& options) {
    const auto gray = detail::grayscale8(pixels);
    const cv::Mat full(static_cast<int>(pixels.height), static_cast<int>(pixels.width),
                       CV_8UC1, const_cast<std::uint8_t*>(gray.data()));
    auto sample = full;
    const auto extent = std::max(pixels.width, pixels.height);
    if (extent > options.max_feature_side) {
        const auto scale = static_cast<double>(options.max_feature_side) / static_cast<double>(extent);
        const auto width = std::max(1, static_cast<int>(std::lround(static_cast<double>(pixels.width) * scale)));
        const auto height = std::max(1, static_cast<int>(std::lround(static_cast<double>(pixels.height) * scale)));
        cv::resize(full, sample, {width, height}, 0, 0, cv::INTER_AREA);
    }
    Features result;
    cv::SIFT::create(options.max_features)->detectAndCompute(sample, cv::noArray(), result.keypoints, result.descriptors);
    const auto rx = static_cast<double>(full.cols) / sample.cols;
    const auto ry = static_cast<double>(full.rows) / sample.rows;
    for (auto& point : result.keypoints) {
        point.pt.x = static_cast<float>((point.pt.x + 0.5) * rx - 0.5);
        point.pt.y = static_cast<float>((point.pt.y + 0.5) * ry - 0.5);
    }
    return result;
}

struct Correspondences {
    std::vector<cv::Point2f> first;
    std::vector<cv::Point2f> second;
};

Correspondences match(const Features& first, const Features& second, bool same_image) {
    Correspondences matches;
    if (first.descriptors.empty() || second.descriptors.rows < 2) return matches;
    std::vector<std::vector<cv::DMatch>> neighbors;
    cv::BFMatcher(cv::NORM_L2).knnMatch(first.descriptors, second.descriptors, neighbors,
                                        std::min(second.descriptors.rows, same_image ? 8 : 2));
    std::vector<int> chosen(first.keypoints.size(), -1);
    for (const auto& row : neighbors) {
        const cv::DMatch* best = nullptr;
        for (const auto& candidate : row) {
            const auto from = first.keypoints[candidate.queryIdx].pt;
            const auto to = second.keypoints[candidate.trainIdx].pt;
            if (same_image && cv::norm(from - to) < 12.0) continue;
            if (!best) {
                best = &candidate;
            } else {
                if (best->distance < 0.78f * candidate.distance) chosen[best->queryIdx] = best->trainIdx;
                break;
            }
        }
    }
    std::vector<int> owner(second.keypoints.size(), -1);
    for (std::size_t i = 0; i < chosen.size(); ++i) {
        const auto target = chosen[i];
        if (target < 0 || (same_image && (static_cast<std::size_t>(target) <= i || chosen[target] != static_cast<int>(i)))) {
            continue;
        }
        auto a = first.keypoints[i].pt;
        auto b = second.keypoints[target].pt;
        if (owner[target] != -1) continue;
        owner[target] = static_cast<int>(i);
        if (same_image && (a.x > b.x || (a.x == b.x && a.y > b.y))) std::swap(a, b);
        matches.first.push_back(a);
        matches.second.push_back(b);
    }
    return matches;
}

struct Fitted {
    cv::Mat matrix;
    cv::Mat mask;
    Alignment alignment;
};

std::optional<Fitted> fit(const Correspondences& points, const RegistrationOptions& options) {
    if (points.first.size() < options.min_inliers) return std::nullopt;
    cv::Mat mask;
    const auto matrix = options.allow_affine ?
        cv::estimateAffine2D(points.first, points.second, mask, cv::RANSAC, options.reprojection_error) :
        cv::estimateAffinePartial2D(points.first, points.second, mask, cv::RANSAC, options.reprojection_error);
    if (matrix.empty()) return std::nullopt;
    Alignment result{};
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 3; ++x) result.reference_to_image[y * 3 + x] = matrix.at<double>(y, x);
    const auto& m = result.reference_to_image;
    const auto determinant = m[0] * m[4] - m[1] * m[3];
    if (!std::isfinite(determinant) || determinant < 0.01 || determinant > 100.0) return std::nullopt;
    double squared = 0;
    std::vector<cv::Point2f> support_first, support_second;
    for (std::size_t i = 0; i < points.first.size(); ++i) {
        if (!mask.at<std::uint8_t>(static_cast<int>(i))) continue;
        const auto a = points.first[i];
        const auto b = points.second[i];
        const auto dx = (m[0] * a.x + m[1] * a.y + m[2]) - b.x;
        const auto dy = (m[3] * a.x + m[4] * a.y + m[5]) - b.y;
        squared += dx * dx + dy * dy;
        support_first.push_back(a);
        support_second.push_back(b);
    }
    result.inliers = support_first.size();
    if (result.inliers < options.min_inliers) return std::nullopt;
    for (const auto* support : {&support_first, &support_second}) {
        std::vector<cv::Point2f> hull;
        cv::convexHull(*support, hull);
        if (hull.size() < 3 || cv::contourArea(hull) < 64) return std::nullopt;
    }
    result.rms_error = std::sqrt(squared / static_cast<double>(result.inliers));
    return Fitted{matrix, mask, result};
}

Region bounds(const std::vector<cv::Point2f>& points, const Pixels& pixels) {
    const auto raw = cv::boundingRect(points);
    const auto x = std::clamp(raw.x, 0, static_cast<int>(pixels.width - 1));
    const auto y = std::clamp(raw.y, 0, static_cast<int>(pixels.height - 1));
    const auto w = std::clamp(raw.x + raw.width - x, 1, static_cast<int>(pixels.width) - x);
    const auto h = std::clamp(raw.y + raw.height - y, 1, static_cast<int>(pixels.height) - y);
    return {static_cast<std::size_t>(x), static_cast<std::size_t>(y), static_cast<std::size_t>(w),
            static_cast<std::size_t>(h)};
}

class Geometry final : public Analyzer {
public:
    explicit Geometry(RegistrationOptions options) : options_(options) {}
    std::string_view id() const noexcept override { return "geometric-forensic"; }
    Task task() const noexcept override { return Task::manipulation; }
    bool needs_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        AnalysisResult result;
        for (const auto& group : find_transformed_clones(*context.pixels, options_)) {
            const auto id = "clone." + std::to_string(result.findings.size() / 2);
            result.findings.push_back({id + ".first", "First region in a geometrically consistent pair.",
                                       group.first, {}, static_cast<double>(group.first_to_second.inliers)});
            result.findings.push_back({id + ".second", "Second region in a geometrically consistent pair.",
                                       group.second, {}, static_cast<double>(group.first_to_second.inliers)});
        }
        if (context.reference_pixels) {
            try {
                auto comparison = compare_aligned(*context.pixels, *context.reference_pixels, options_);
                result.fields.push_back({"alignment.inliers", std::to_string(comparison.alignment.inliers), {}});
                result.fields.push_back({"alignment.rms_pixels", std::to_string(comparison.alignment.rms_error), {}});
                for (std::size_t i = 0; i < 6; ++i) {
                    result.fields.push_back({"alignment.matrix." + std::to_string(i),
                                             std::to_string(comparison.alignment.reference_to_image[i]), {}});
                }
                result.maps.push_back(std::move(comparison.difference));
                result.maps.push_back(std::move(comparison.overlap));
                result.maps.push_back(std::move(comparison.aligned_reference));
            } catch (const Error& error) {
                result.status = Status::inconclusive;
                result.diagnostic = error.what();
            }
        } else if (context.reference) {
            result.status = Status::inconclusive;
            result.diagnostic = "The reference could not be decoded with the requested options.";
        }
        return result;
    }

private:
    RegistrationOptions options_;
};

} // namespace

AlignedComparison compare_aligned(const Pixels& image, const Pixels& reference, RegistrationOptions options) {
    validate(options);
    const auto a = detail::luminance(image);
    auto b = detail::luminance(reference);
    cv::Mat matrix = (cv::Mat_<double>(2, 3) << 1, 0, 0, 0, 1, 0);
    Alignment alignment{{1, 0, 0, 0, 1, 0}, 0, 0.0};
    if (image.width != reference.width || image.height != reference.height || a != b) {
        const auto fit_result = fit(match(features(reference, options), features(image, options), false), options);
        if (!fit_result) throw Error(ErrorCode::unavailable, "Insufficient spatially coherent matches for image registration.");
        matrix = fit_result->matrix;
        alignment = fit_result->alignment;
    }
    const cv::Size extent(static_cast<int>(image.width), static_cast<int>(image.height));
    const cv::Mat original(static_cast<int>(reference.height), static_cast<int>(reference.width), CV_32FC1, b.data());
    cv::Mat warped, valid;
    cv::warpAffine(original, warped, matrix, extent, cv::INTER_LINEAR);
    cv::warpAffine(cv::Mat(original.size(), CV_32FC1, cv::Scalar(1)), valid, matrix, extent, cv::INTER_LINEAR);
    AlignedComparison result{alignment, {"aligned-luminance-difference", image.width, image.height, std::vector<float>(a.size())},
                             {"aligned-overlap", image.width, image.height, std::vector<float>(a.size())},
                             {"aligned-reference-luminance", image.width, image.height, std::vector<float>(a.size())}};
    for (int y = 0; y < extent.height; ++y) {
        for (int x = 0; x < extent.width; ++x) {
            const auto i = static_cast<std::size_t>(y) * image.width + static_cast<std::size_t>(x);
            if (valid.at<float>(y, x) < 0.999f) continue;
            result.overlap.values[i] = 1.0f;
            result.aligned_reference.values[i] = warped.at<float>(y, x);
            result.difference.values[i] = std::abs(a[i] - result.aligned_reference.values[i]);
        }
    }
    if (image.channels > 1 && image.channels == reference.channels && image.channel_names == reference.channel_names) {
        result.difference.name = "aligned-channel-difference";
        std::ranges::fill(result.difference.values, 0.0f);
        const auto weight = 1.0f / static_cast<float>(image.channels);
        for (std::size_t channel = 0; channel < image.channels; ++channel) {
            const auto left = detail::channel_samples(image, channel);
            auto right = detail::channel_samples(reference, channel);
            const cv::Mat source(original.size(), CV_32FC1, right.data());
            cv::warpAffine(source, warped, matrix, extent, cv::INTER_LINEAR);
            for (int y = 0; y < extent.height; ++y) {
                const auto* row = warped.ptr<float>(y);
                for (int x = 0; x < extent.width; ++x) {
                    const auto i = static_cast<std::size_t>(y) * image.width + static_cast<std::size_t>(x);
                    if (result.overlap.values[i]) result.difference.values[i] += weight * std::abs(left[i] - row[x]);
                }
            }
        }
    }
    return result;
}

std::vector<CloneMatch> find_transformed_clones(const Pixels& pixels, RegistrationOptions options, std::size_t max_groups) {
    validate(options);
    if (max_groups > 16) throw Error(ErrorCode::invalid_argument, "At most sixteen clone groups may be requested.");
    if (!max_groups || pixels.width < 24 || pixels.height < 24) return {};
    const auto local = features(pixels, options);
    auto pairs = match(local, local, true);
    std::vector<CloneMatch> result;
    for (std::size_t group = 0; group < max_groups; ++group) {
        const auto fitted = fit(pairs, options);
        if (!fitted) break;
        Correspondences remaining, selected;
        CloneMatch clone{{}, {}, fitted->alignment, {}};
        for (std::size_t i = 0; i < pairs.first.size(); ++i) {
            const auto a = pairs.first[i];
            const auto b = pairs.second[i];
            auto& destination = fitted->mask.at<std::uint8_t>(static_cast<int>(i)) ? selected : remaining;
            destination.first.push_back(a);
            destination.second.push_back(b);
            if (&destination == &selected) clone.correspondences.push_back({ImagePoint{a.x, a.y}, ImagePoint{b.x, b.y}});
        }
        clone.first = bounds(selected.first, pixels);
        clone.second = bounds(selected.second, pixels);
        result.push_back(std::move(clone));
        pairs = std::move(remaining);
    }
    return result;
}

std::shared_ptr<const Analyzer> make_geometric_forensic_analyzer(RegistrationOptions options) {
    validate(options);
    return std::make_shared<Geometry>(options);
}

} // namespace cyimagelab

#else
namespace cyimagelab {

AlignedComparison compare_aligned(const Pixels&, const Pixels&, RegistrationOptions) {
    throw Error(ErrorCode::unavailable, "Build with CYIMAGELAB_WITH_OPENCV to register images.");
}

std::vector<CloneMatch> find_transformed_clones(const Pixels&, RegistrationOptions, std::size_t) {
    throw Error(ErrorCode::unavailable, "Build with CYIMAGELAB_WITH_OPENCV to search for transformed clones.");
}

std::shared_ptr<const Analyzer> make_geometric_forensic_analyzer(RegistrationOptions) {
    throw Error(ErrorCode::unavailable, "Build with CYIMAGELAB_WITH_OPENCV to use geometric forensics.");
}

} // namespace cyimagelab
#endif

namespace cyimagelab {

struct VisualIndex::Impl {
    struct Entry {
        PerceptualHash hash;
#ifdef CYIMAGELAB_WITH_OPENCV
        Features local;
#endif
    };

    VisualIndexOptions options;
    std::unordered_map<std::string, Entry> entries;
};

VisualIndex::VisualIndex(VisualIndexOptions options) : impl_(std::make_unique<Impl>()) {
    if (options.max_entries == 0 || options.max_entries > 100000 ||
        (options.index_local_features && options.max_entries > 4096)) {
        throw Error(ErrorCode::invalid_argument, "Invalid visual index capacity.");
    }
    if (options.index_local_features) {
#ifdef CYIMAGELAB_WITH_OPENCV
        validate(options.registration);
        if (options.registration.max_features > 1000) {
            throw Error(ErrorCode::invalid_argument, "A visual index supports at most 1000 local features per image.");
        }
#else
        throw Error(ErrorCode::unavailable, "Build with CYIMAGELAB_WITH_OPENCV to index local features.");
#endif
    }
    impl_->options = options;
}

VisualIndex::~VisualIndex() = default;
VisualIndex::VisualIndex(VisualIndex&&) noexcept = default;
VisualIndex& VisualIndex::operator=(VisualIndex&&) noexcept = default;

void VisualIndex::add(std::string id, const Pixels& pixels) {
    if (!impl_ || id.empty()) throw Error(ErrorCode::invalid_argument, "A live index and nonempty identifier are required.");
    if (impl_->entries.contains(id)) throw Error(ErrorCode::invalid_argument, "Image identifier already indexed.");
    if (impl_->entries.size() == impl_->options.max_entries) throw Error(ErrorCode::limit, "Visual index is full.");
    Impl::Entry entry{};
    entry.hash = perceptual_hash(pixels);
#ifdef CYIMAGELAB_WITH_OPENCV
    if (impl_->options.index_local_features) entry.local = features(pixels, impl_->options.registration);
#endif
    impl_->entries.emplace(std::move(id), std::move(entry));
}

std::size_t VisualIndex::size() const noexcept { return impl_ ? impl_->entries.size() : 0; }

std::vector<VisualMatch> VisualIndex::search(const Pixels& pixels, VisualSearchOptions options) const {
    if (!impl_ || options.max_distance > 256 || options.min_quality < 0 || options.min_quality > 100 ||
        !options.max_matches || options.max_matches > 1000) {
        throw Error(ErrorCode::invalid_argument, "Invalid visual search options.");
    }
    const auto query = perceptual_hash(pixels);
#ifdef CYIMAGELAB_WITH_OPENCV
    const auto local = impl_->options.index_local_features ? features(pixels, impl_->options.registration) : Features{};
#endif
    std::vector<VisualMatch> matches;
    for (const auto& [id, entry] : impl_->entries) {
        const auto distance = perceptual_distance(query, entry.hash);
        const auto hash_match = distance <= options.max_distance && std::min(query.quality, entry.hash.quality) >= options.min_quality;
        std::optional<Alignment> alignment;
#ifdef CYIMAGELAB_WITH_OPENCV
        if (!local.keypoints.empty()) {
            if (const auto candidate = fit(match(entry.local, local, false), impl_->options.registration)) {
                alignment = candidate->alignment;
            }
        }
#endif
        if (hash_match || alignment) matches.push_back({id, distance, alignment});
    }
    std::ranges::sort(matches, [](const VisualMatch& a, const VisualMatch& b) {
        if (a.alignment.has_value() != b.alignment.has_value()) return a.alignment.has_value();
        if (a.alignment && a.alignment->inliers != b.alignment->inliers) return a.alignment->inliers > b.alignment->inliers;
        return a.distance != b.distance ? a.distance < b.distance : a.id < b.id;
    });
    if (matches.size() > options.max_matches) matches.resize(options.max_matches);
    return matches;
}

} // namespace cyimagelab
