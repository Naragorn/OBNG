#pragma once
#include <cstdint>
#include <cstring>

// One pinned rel32 operand. Refuse anything that does not match the studied image.
namespace altar::divert
{
struct Site {
    std::uint32_t rva;
    unsigned char opcode[3];
    std::uint8_t length; // Opcode bytes before the four-byte displacement.
    std::uint32_t target;
};

inline bool original(const unsigned char* code, const Site& s)
{
    std::int32_t offset = 0;
    if (!code || !s.length || s.length > sizeof(s.opcode) || std::memcmp(code, s.opcode, s.length))
        return false;
    std::memcpy(&offset, code + s.length, sizeof(offset));
    return std::int64_t { s.rva } + s.length + 4 + offset == s.target;
}

// The replacement's distance from the image base may be negative.
inline bool displacement(const Site& s, std::int64_t replacement, std::int32_t& result)
{
    const std::int64_t offset = replacement - (std::int64_t { s.rva } + s.length + 4);
    if (offset < INT32_MIN || offset > INT32_MAX)
        return false;
    result = static_cast<std::int32_t>(offset);
    return true;
}

// FF 25 00000000, then the absolute address. Preserves every argument register.
constexpr unsigned stubSize = 16;
inline void stub(unsigned char* out, std::uint64_t function)
{
    const unsigned char jump[6] { 0xff, 0x25 };
    std::memcpy(out, jump, sizeof(jump));
    std::memcpy(out + sizeof(jump), &function, sizeof(function));
    out[14] = out[15] = 0xcc;
}
} // namespace altar::divert
