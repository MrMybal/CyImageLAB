#include "detail.hpp"

#include <json.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace cyimagelab {
namespace {

using Json = nlohmann::json;

std::string_view status_name(Status status) {
    switch (status) {
    case Status::completed: return "completed";
    case Status::unavailable: return "unavailable";
    case Status::unsupported: return "unsupported";
    case Status::inconclusive: return "inconclusive";
    case Status::failed: return "failed";
    }
    return "unknown";
}

Json range_json(ByteRange range) {
    return {{"offset", range.offset}, {"length", range.length}};
}

Json region_json(const Region& box) {
    return {{"x", box.x}, {"y", box.y}, {"width", box.width}, {"height", box.height}};
}

Json point_json(const ImagePoint& point) {
    return {{"x", point.x}, {"y", point.y}};
}

Json vision_json(const ImageDescription& description, bool include_maps) {
    Json result{{"width", description.width}, {"height", description.height}, {"frame", description.frame},
                {"caption", description.caption}, {"annotations", Json::array()}};
    for (const auto& annotation : description.annotations) {
        Json item{{"label", annotation.label}};
        if (annotation.region) item["region"] = region_json(*annotation.region);
        if (annotation.point) item["point"] = point_json(*annotation.point);
        if (annotation.score) item["score"] = *annotation.score;
        if (!annotation.polygons.empty()) {
            auto& polygons = item["polygons"] = Json::array();
            for (const auto& polygon : annotation.polygons) {
                auto vertices = Json::array();
                for (const auto& point : polygon) vertices.push_back(point_json(point));
                polygons.push_back(std::move(vertices));
            }
        }
        if (annotation.mask) {
            const auto& mask = *annotation.mask;
            item["mask"] = {{"width", mask.width}, {"height", mask.height}, {"encoding", "rle-row-major-background-first"}};
            if (include_maps) item["mask"]["runs"] = mask.runs;
        }
        result["annotations"].push_back(std::move(item));
    }
    return result;
}

} // namespace

OriginSummary summarize_origin(const Report& report) {
    OriginSummary summary;
    bool generated = false, edited = false, high = false, low = false;
    for (const auto& result : report.results) {
        if (result.task == Task::provenance && result.analyzer == "c2patool") {
            const auto field = [&](std::string_view name) -> std::string_view {
                const auto found = std::ranges::find(result.fields, name, &Field::name);
                return found == result.fields.end() ? std::string_view{} : std::string_view(found->value);
            };
            const auto state = field("validation_state");
            if (field("manifest.presence") == "absent") summary.credential = CredentialStatus::absent;
            else if (state == "Invalid" || state == "invalid") summary.credential = CredentialStatus::invalid;
            else if (result.status == Status::completed && (state == "Trusted" || state == "trusted"))
                summary.credential = CredentialStatus::trusted;
            else if (result.status == Status::completed && (state == "Valid" || state == "valid"))
                summary.credential = CredentialStatus::valid;
            else if (!field("active_manifest").empty()) summary.credential = CredentialStatus::unverified;
            summary.issuer = field("manifest.issuer");
            constexpr std::string_view http = "http://cv.iptc.org/newscodes/digitalsourcetype/";
            constexpr std::string_view https = "https://cv.iptc.org/newscodes/digitalsourcetype/";
            for (const auto& value : result.fields) {
                auto source = std::string_view(value.value);
                if (source.starts_with(http)) source.remove_prefix(http.size());
                else if (source.starts_with(https)) source.remove_prefix(https.size());
                else continue;
                const bool trained = source == "trainedAlgorithmicMedia";
                const bool composite = source == "compositeWithTrainedAlgorithmicMedia"
                    || source == "compositedWithTrainedAlgorithmicMedia";
                if (value.name == "manifest.source.c2pa.created") {
                    generated |= trained;
                    edited |= composite;
                } else if (value.name == "manifest.source.c2pa.edited" || value.name == "manifest.source.c2pa.placed") {
                    edited |= trained || composite;
                }
            }
        } else if (result.task == Task::synthetic && result.status == Status::completed) {
            for (const auto& finding : result.findings) {
                if (finding.id != "synthetic-model-score" || !finding.score || !std::isfinite(*finding.score)
                    || *finding.score < 0 || *finding.score > 1) continue;
                summary.classifier_scores.emplace_back(result.analyzer, *finding.score);
                high |= *finding.score >= 0.7;
                low |= *finding.score <= 0.3;
                break;
            }
        }
    }
    if (summary.credential == CredentialStatus::valid || summary.credential == CredentialStatus::trusted) {
        if (generated) summary.verdict = OriginVerdict::declared_generation;
        else if (edited) summary.verdict = OriginVerdict::declared_ai_edit;
    }
    if (summary.verdict == OriginVerdict::insufficient && high)
        summary.verdict = low ? OriginVerdict::mixed_indicators : OriginVerdict::synthetic_indicators;
    return summary;
}

std::string report_json(const Report& report, bool include_maps) {
    auto results = Json::array();
    for (const auto& result : report.results) {
        Json node{{"analyzer", result.analyzer}, {"task", detail::task_name(result.task)},
                  {"status", status_name(result.status)}, {"diagnostic", result.diagnostic}};
        auto& fields = node["fields"] = Json::array();
        for (const auto& field : result.fields) {
            Json value{{"name", field.name}, {"value", field.value}};
            if (field.bytes) value["bytes"] = range_json(*field.bytes);
            fields.push_back(std::move(value));
        }
        auto& findings = node["findings"] = Json::array();
        for (const auto& finding : result.findings) {
            Json value{{"id", finding.id}, {"description", finding.description}};
            if (finding.bytes) value["bytes"] = range_json(*finding.bytes);
            if (finding.region) value["region"] = region_json(*finding.region);
            if (finding.score) value["score"] = *finding.score;
            findings.push_back(std::move(value));
        }
        auto& maps = node["maps"] = Json::array();
        for (const auto& map : result.maps) {
            Json value{{"name", map.name}, {"width", map.width}, {"height", map.height}};
            if (include_maps) value["values"] = map.values;
            maps.push_back(std::move(value));
        }
        if (result.vision) node["vision"] = vision_json(*result.vision, include_maps);
        results.push_back(std::move(node));
    }
    const auto origin = summarize_origin(report);
    constexpr std::array verdicts{"insufficient", "declared-generation", "declared-ai-edit", "synthetic-indicators", "mixed-indicators"};
    constexpr std::array credentials{"unchecked", "absent", "unverified", "invalid", "valid", "trusted"};
    auto scores = Json::array();
    for (const auto& [analyzer, signal] : origin.classifier_scores)
        scores.push_back({{"analyzer", analyzer}, {"score", signal}});
    const Json data{{"schema_version", 1}, {"name", report.name}, {"sha256", report.sha256},
                    {"format", format_name(report.format)}, {"byte_size", report.byte_size},
                    {"results", std::move(results)}, {"origin", {
                        {"verdict", verdicts[static_cast<std::size_t>(origin.verdict)]},
                        {"credential", credentials[static_cast<std::size_t>(origin.credential)]},
                        {"issuer", origin.issuer}, {"classifier_scores", std::move(scores)}}}};
    return data.dump(-1, ' ', false, Json::error_handler_t::replace);
}

} // namespace cyimagelab
