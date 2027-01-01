#pragma once
#include "VegetationLogic.h"

// The private renderer already keys the fragment library and graphics
// pipeline by specialization ID 0. Keep all existing alpha keys in bits 0..3.
// Only tagged programs understand the extra bits. Other keys stay dynamic.
namespace benchfog {
constexpr std::uint8_t Disabled = 16;
constexpr std::uint8_t Vertex = 32;

constexpr std::uint8_t key(std::uint8_t alpha, bool tagged, bool reference,
                           bool enabled, std::uint32_t table) {
    if (!tagged || reference || alpha >= 16) return alpha;
    if (!enabled) return alpha | Disabled;
    return table == 0 ? alpha | Vertex : alpha;
}

inline bool substitute(std::string& code, std::string_view from, std::string_view to) {
    const auto at = code.find(from);
    if (at == code.npos || code.find(from, at+from.size()) != code.npos) return false;
    code.replace(at, from.size(), to);
    return true;
}

inline std::string specialize(const std::string& source) {
    if (vegetation::identify(source) == vegetation::Kind::Other) return {};
    std::string code = source;
    if (!substitute(code, "const int d3d_alpha_on = 1;",
                    "const int benchKey = 1;\nconst int d3d_alpha_on = benchKey & 15;") ||
        !substitute(code, "if (rs.fogModes.x == 0)",
                    "if ((benchKey & 16) != 0 || ((benchKey & 32) == 0 && rs.fogModes.x == 0))") ||
        !substitute(code, "int mode = rs.fogModes.y;",
                    "int mode = (benchKey & 32) != 0 ? 0 : rs.fogModes.y;")) return {};
    return code;
}
} // namespace benchfog
