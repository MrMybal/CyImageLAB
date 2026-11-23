#pragma once

#include "services.hpp"

namespace cyimagelab::app {

// filters and shader open the processing lab; run_tool does not run them.
enum class Tool { ela, noise, difference, bit_plane, extract_bits, spectrum, repeated_blocks, jpeg_sweep,
                  gpu_tiles, installed, filters, shader };

struct ToolRequest {
    Tool tool = Tool::ela;
    bool use_gpu = false;
    int quality = 90;
    int channel = 0, bit = 0, byte_limit = 256, offset = 0;
    bool column_major = false, lsb_first = false;
    int fft_side = 512, block_side = 8, match_limit = 30, tile_side = 64;
    std::vector<int> qualities{70, 80, 90, 95};
    std::string analyzer;
};

[[nodiscard]] Report run_tool(const WorkspaceEngine&, const ToolRequest&, const Image&, const Pixels*,
                              const Image* reference, const Pixels* reference_pixels);

} // namespace cyimagelab::app
