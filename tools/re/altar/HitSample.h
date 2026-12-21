#pragma once
#include "Sample.h"

namespace altar
{
// Counts observed link changes only. A complete unload between samples can be missed.
struct Lifetime {
    const void *ref = nullptr, *entry = nullptr, *host = nullptr, *process = nullptr;
    unsigned count = 0;
};

struct HitSample {
    unsigned generation = 0;
    float modifier = 0;
};

inline HitSample observeHit(const void* ref, unsigned base, Lifetime& life)
{
    const auto* entry = read<const void*>(ref, 0x48);
    const auto* host = read<const void*>(entry, 8);
    const auto* process = read<const void*>(ref, 0x138);
    const bool valid = cell(ref) == 0x260df && read<unsigned>(read<const void*>(ref, 0x50), 0x10) == base
        && entry && host && process && read<const void*>(entry, 0) == ref
        && read<unsigned char>(entry, 0x10) == 1 && !read<unsigned char>(ref, 0xe0)
        && !(read<unsigned>(ref, 0xc) & 0x800u);
    // Process+0xd0, table +0x20, AV 8 slot zero. See knowledge/altar-hit.md.
    const auto* node = valid ? read<const void*>(read<const void*>(process, 0xf0), 0) : nullptr;
    const auto value = read<float>(node, 4);
    if (!valid || (node && read<unsigned char>(node, 0) != 8) || !std::isfinite(value)) {
        life.ref = nullptr;
        return { };
    }
    if (life.ref != ref || life.entry != entry || life.host != host || life.process != process)
        life = { ref, entry, host, process, life.count + 1 };
    return { life.count, value };
}
} // namespace altar
