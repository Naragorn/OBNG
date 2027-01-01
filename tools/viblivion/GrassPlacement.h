#pragma once

// Called only by the shader compiler on the reviewed GRASS2030 bytecode.
// The relative c20 table includes row 22. DXVK on the paired Deck reads
// this row from the application. Keep all direct constants as translated.
namespace grassplacement {
bool enabled();

inline std::uint64_t digest(const std::string& source) {
    std::uint64_t value = 14695981039346656037ull;
    for (unsigned char c : source) value = (value^c)*1099511628211ull;
    return value;
}

inline std::string corrected(const std::string& source) {
    if (source.size()!=8241 || digest(source)!=0x7c3d582f1d7cd4b7ull) return {};
    constexpr char collision[] = "    if (i == 22) return c22_def;\n";
    const auto at = source.find(collision);
    if (at==source.npos || at < source.find("vec4 c_rel(int i) {") ||
        at > source.find("return uint(i) < 256u ? vsc.c[i]")) return {};
    auto result = source;
    result.erase(at,sizeof(collision)-1);
    if (digest(result)!=0x1ccefcad58794ea2ull) return {};
    return result;
}
} // namespace grassplacement
