#pragma once

#include <cyimagelab/cyimagelab.hpp>
#include <cyui/Filter.h>
#include <cyui/modules/HexView.h>

#include <array>

namespace cyimagelab::app {

void register_structure_translations();
// Translated text for a FileInspection warning.
[[nodiscard]] std::string structure_warning_text(const std::string&);

class StructureHexView {
public:
    struct Ranges {
        ByteRange displayed{};
        std::optional<ByteRange> selection;
    };

    void reset(std::size_t offset = 0);
    [[nodiscard]] bool go_to(std::string_view address, std::size_t file_size);
    [[nodiscard]] Ranges draw(std::span<const std::uint8_t>, std::optional<ByteRange> block, ImVec2 size);

private:
    cyui::HexViewState state_;
};

class StructureView {
public:
    [[nodiscard]] std::optional<ByteRange> draw(const Image*, const FileInspection*, std::string_view diagnostic,
                                               std::uint64_t revision);

private:
    std::uint64_t revision_ = 0;
    std::size_t selected_ = 0;
    StructureHexView hex_;
    std::array<char, 32> offset_{};
    bool invalid_offset_ = false;
    cyui::TextFilter filter_;
};

} // namespace cyimagelab::app
