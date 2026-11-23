#pragma once

#include <cyimagelab/cyimagelab.hpp>
#include <cyui/Filter.h>

#include <array>

namespace cyimagelab::app {

void register_structure_translations();
// Translated text for a FileInspection warning.
[[nodiscard]] std::string structure_warning_text(const std::string&);

class StructureView {
public:
    [[nodiscard]] std::optional<ByteRange> draw(const Image*, const FileInspection*, std::string_view diagnostic,
                                               std::uint64_t revision);

private:
    std::uint64_t revision_ = 0;
    std::size_t selected_ = 0;
    std::size_t cursor_ = 0;
    std::array<char, 32> offset_{};
    bool invalid_offset_ = false;
    bool whole_file_ = false;
    cyui::TextFilter filter_;
};

} // namespace cyimagelab::app
