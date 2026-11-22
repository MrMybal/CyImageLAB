#pragma once

#include <string_view>

namespace cyimagelab::detail {

inline constexpr std::string_view glsl_compute = R"(
#version 450
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
layout(set = 0, binding = 0, std430) readonly buffer FirstInput { float first[]; };
layout(set = 0, binding = 1, std430) readonly buffer SecondInput { float second[]; };
layout(set = 0, binding = 2, std430) writeonly buffer Output { float result[]; };
layout(push_constant) uniform Parameters { uvec4 image; uvec4 tiles; } params;
#define U3 uvec3
#define F4 vec4
#define SHARED shared
#define SYNC() barrier()
)";

inline constexpr std::string_view hlsl_compute = R"(
struct Parameters { uint4 image; uint4 tiles; };
[[vk::push_constant]] ConstantBuffer<Parameters> params;
[[vk::binding(0, 0)]] StructuredBuffer<float> first;
[[vk::binding(1, 0)]] StructuredBuffer<float> second;
[[vk::binding(2, 0)]] RWStructuredBuffer<float> result;
#define U3 uint3
#define F4 float4
#define SHARED groupshared
#define SYNC() GroupMemoryBarrierWithGroupSync()
)";

inline constexpr std::string_view image_compute = R"(
SHARED F4 statistics[64];
SHARED uint sampleCounts[64];

void tileStatistics(U3 group, U3 lane) {
    uint width = params.image.x;
    uint height = params.image.y;
    uint side = params.tiles.x;
    uint x0 = group.x * side;
    uint y0 = group.y * side;
    uint x1 = min(x0 + side, width);
    uint y1 = min(y0 + side, height);
    uint index = lane.y * 8u + lane.x;

    float meanValue = 0.0;
    float secondMoment = 0.0;
    float lowest = 0.0;
    float highest = 0.0;
    uint count = 0u;
    for (uint y = y0 + lane.y; y < y1; y += 8u) {
        for (uint x = x0 + lane.x; x < x1; x += 8u) {
            float value = first[y * width + x];
            if (count == 0u) {
                lowest = value;
                highest = value;
            } else {
                lowest = min(lowest, value);
                highest = max(highest, value);
            }
            ++count;
            float delta = value - meanValue;
            meanValue += delta / float(count);
            secondMoment += delta * (value - meanValue);
        }
    }
    statistics[index] = F4(meanValue, secondMoment, lowest, highest);
    sampleCounts[index] = count;
    SYNC();

    for (uint stride = 32u; stride > 0u; stride >>= 1u) {
        if (index < stride) {
            uint rightCount = sampleCounts[index + stride];
            uint leftCount = sampleCounts[index];
            if (rightCount != 0u) {
                F4 right = statistics[index + stride];
                if (leftCount == 0u) {
                    statistics[index] = right;
                } else {
                    F4 left = statistics[index];
                    float total = float(leftCount + rightCount);
                    float delta = right.x - left.x;
                    float weight = float(rightCount) / total;
                    statistics[index] = F4(left.x + delta * weight,
                        left.y + right.y + delta * delta * float(leftCount) * weight,
                        min(left.z, right.z), max(left.w, right.w));
                }
                sampleCounts[index] = leftCount + rightCount;
            }
        }
        SYNC();
    }
    if (index == 0u) {
        uint offset = 4u * (group.y * params.tiles.y + group.x);
        F4 cell = statistics[0];
        result[offset] = cell.x;
        result[offset + 1u] = max(cell.y, 0.0) / float(sampleCounts[0]);
        result[offset + 2u] = cell.z;
        result[offset + 3u] = cell.w;
    }
}

void analyze(U3 pixel, U3 group, U3 lane) {
    uint operation = params.image.w;
    if (operation == 2u) {
        tileStatistics(group, lane);
        return;
    }
    uint width = params.image.x;
    uint height = params.image.y;
    if (pixel.x >= width || pixel.y >= height) return;
    uint index = pixel.y * width + pixel.x;
    if (operation == 0u) {
        uint above = pixel.y == 0u ? pixel.y : pixel.y - 1u;
        uint below = min(pixel.y + 1u, height - 1u);
        uint left = pixel.x == 0u ? pixel.x : pixel.x - 1u;
        uint right = min(pixel.x + 1u, width - 1u);
        float neighbors = first[above * width + pixel.x] + first[below * width + pixel.x] +
                          first[pixel.y * width + left] + first[pixel.y * width + right];
        result[index] = abs(first[index] - neighbors * 0.25);
    } else {
        uint channels = params.image.z;
        uint offset = index * channels;
        float sum = 0.0;
        for (uint c = 0u; c < channels; ++c) {
            sum += abs(first[offset + c] - second[offset + c]);
        }
        result[index] = sum / float(channels);
    }
}
)";

inline constexpr std::string_view glsl_entry = R"(
void main() { analyze(gl_GlobalInvocationID, gl_WorkGroupID, gl_LocalInvocationID); }
)";

inline constexpr std::string_view hlsl_entry = R"(
[numthreads(8, 8, 1)]
void main(uint3 pixel : SV_DispatchThreadID, uint3 group : SV_GroupID, uint3 lane : SV_GroupThreadID) {
    analyze(pixel, group, lane);
}
)";

} // namespace cyimagelab::detail
