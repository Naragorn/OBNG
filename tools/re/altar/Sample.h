#pragma once
#include "Observation.h"
#include <cstring>

namespace altar
{
using Lookup = const void* (*)(std::uint32_t);
template <class T> T read(const void* ptr, unsigned offset)
{
    T result { };
    if (ptr)
        std::memcpy(&result, static_cast<const char*>(ptr) + offset, sizeof(result));
    return result;
}

inline const void* actor(Lookup lookup, std::uint32_t id)
{
    auto* ref = lookup(id);
    return read<unsigned char>(ref, 8) == 0x32 && read<unsigned>(ref, 0x10) == id ? ref : nullptr;
}

inline unsigned cell(const void* ref)
{
    const auto* c = read<const void*>(ref, 0x80);
    return read<unsigned char>(c, 8) == 0x30 ? read<unsigned>(c, 0x10) : 0;
}

inline Reading inspect(const void* npc, const void* player)
{
    const auto* pair = read<const void*>(npc, 0x48);
    const unsigned flags = read<unsigned>(npc, 0xc);
    return { npc ? kNpc : 0, read<unsigned>(read<const void*>(npc, 0x50), 0x10), cell(npc), cell(player),
        read<float>(npc, 0x64), read<float>(npc, 0x68), read<float>(npc, 0x6c),
        pair && read<const void*>(pair, 0) == npc, read<const void*>(pair, 8) != nullptr,
        read<unsigned char>(pair, 0x10) == 1, read<unsigned char>(npc, 0xe0) != 0, (flags & 0x800u) != 0 };
}
} // namespace altar
