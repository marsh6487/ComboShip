#pragma once

#include <string_view>

namespace Fast {
inline bool IsPlayerEyeTexture(std::string_view path) {
    // Models that bind player eye segment 8 bypass the filename test. A model
    // with its own eye material can also identify it by its texture basename.
    const auto separator = path.find_last_of("/\\");
    const auto name = path.substr(separator == std::string_view::npos ? 0 : separator + 1);
    return name.find("Eyes") != std::string_view::npos || name.find("eyes") != std::string_view::npos ||
           name.find("Iris") != std::string_view::npos || name.find("iris") != std::string_view::npos ||
           name.starts_with("Eye") || name.starts_with("eye");
}
} // namespace Fast
