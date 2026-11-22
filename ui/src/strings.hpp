#pragma once

#include <cyui/Locale.h>

namespace cyimagelab::ui::detail {

inline std::string text(const char* english) {
    return cyui::tr((std::string{"cyimagelab."} + english).c_str(), english);
}

inline std::string label(const char* english) {
    return cyui::trLabel((std::string{"cyimagelab."} + english).c_str(), english);
}

} // namespace cyimagelab::ui::detail
