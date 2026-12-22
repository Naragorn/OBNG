#include "Body.h"
#include "Divert.h"
#include <cassert>
#include <limits>
#include <map>

using namespace altar;
using body::Body;

namespace {
struct Memory {
    std::map<std::uintptr_t, unsigned char> bytes;
    template <class T> void put(std::uintptr_t at, T value)
    {
        unsigned char raw[sizeof(T)];
        std::memcpy(raw, &value, sizeof(T));
        for (unsigned i = 0; i < sizeof(T); ++i)
            bytes[at + i] = raw[i];
    }
    bool operator()(std::uintptr_t at, void* out, std::size_t n) const
    {
        for (std::size_t i = 0; i < n; ++i) {
            const auto found = bytes.find(at + i);
            if (found == bytes.end())
                return false;
            static_cast<unsigned char*>(out)[i] = found->second;
        }
        return true;
    }
};
constexpr std::uintptr_t ref = 0x1000, entry = 0x2000, cell = 0x3000, pawn = 0x4000, move = 0x6000, root = 0x8000,
                         ground = 0x9000;

// Valen at the measured place of trial 6.
Memory standing()
{
    Memory m;
    m.put(ref + 0x48, entry);
    m.put(ref + 0x64, 351.f);
    m.put(ref + 0x68, 512.f);
    m.put(ref + 0x6c, -147.832f);
    m.put(ref + 0x80, cell);
    m.put(ref + 0xe0, std::uint8_t { 0 });
    m.put(cell + 8, std::uint8_t { 0x30 });
    m.put(cell + 0x10, std::uint32_t { 0x260df });
    m.put(entry, ref);
    m.put(entry + 8, pawn);
    m.put(entry + 0x10, std::uint8_t { 1 });
    m.put(pawn + 0x770, move);
    m.put(pawn + 0x340, ground);
    m.put(pawn + 0x1a0, root);
    m.put(move + 0x180, pawn);
    m.put(move + 0x221, std::uint8_t { 1 });
    m.put(move + 0x428, std::uint8_t { 3 });
    m.put(move + 0x42c, 2.f);
    m.put(move + 0x11a4, 0.f);
    m.put(move + 0xe0, 0.0);
    m.put(root + 0x280, 501.491);
    m.put(root + 0x288, -731.520);
    m.put(root + 0x290, -123.215);
    return m;
}

void reads()
{
    auto m = standing();
    const auto b = body::observe(ref, m);
    assert(b.active && b.cell == 0x260df && b.pawn == pawn && b.movement == move && b.base == ground);
    assert(body::supported(b) && body::agrees(b));
    // Each missing range must fail closed.
    for (const auto at : { ref + 0x48, entry, entry + 8, entry + 0x10, pawn + 0x770, pawn + 0x340, pawn + 0x1a0,
             move + 0x180, move + 0x221, move + 0x428, move + 0x11a4, move + 0xe0, root + 0x290 }) {
        auto hole = standing();
        hole.bytes.erase(at);
        assert(!body::supported(body::observe(ref, hole)));
    }
    assert(!body::observe(0, m).ref);
    m.put(entry, ref + 8);
    assert(!body::supported(body::observe(ref, m)));
    m = standing();
    m.put(move + 0x180, pawn + 8);
    assert(!body::supported(body::observe(ref, m)));
    m = standing();
    m.put(ref + 0xe0, std::uint8_t { 1 });
    assert(!body::supported(body::observe(ref, m)));
}

template <class Change> void refuses(Change change)
{
    auto b = body::observe(ref, standing());
    change(b);
    assert(!body::supported(b));
}

void floors()
{
    refuses([](Body& b) { b.mode = body::falling; });
    refuses([](Body& b) { b.mode = body::none; });
    refuses([](Body& b) { b.floor = 1; });
    refuses([](Body& b) { b.floor = 2; });
    refuses([](Body& b) { b.base = 0; });
    refuses([](Body& b) { b.timer = 0.1f; });
    refuses([](Body& b) { b.distance = 30; });
    refuses([](Body& b) { b.distance = -13; });
    refuses([](Body& b) { b.distance = std::numeric_limits<float>::quiet_NaN(); });
    refuses([](Body& b) { b.speed = -400; });
    refuses([](Body& b) { b.speed = std::numeric_limits<double>::quiet_NaN(); });
    auto b = body::observe(ref, standing());
    b.root[2] = -2703;
    assert(!body::agrees(b));
    b = body::observe(ref, standing());
    b.root[0] = std::numeric_limits<double>::quiet_NaN();
    assert(!body::agrees(b));
}

void operands()
{
    // The bytes at 0x14486972C in the pinned image.
    unsigned char code[] { 0x48, 0x8d, 0x0d, 0x5d, 0xc9, 0xce, 0x01 };
    const divert::Site site { 0x0486972c, { 0x48, 0x8d, 0x0d }, 3, 0x06556090 };
    assert(divert::original(code, site));
    ++code[6];
    assert(!divert::original(code, site));
    --code[6];
    code[2] = 0x05;
    assert(!divert::original(code, site) && !divert::original(nullptr, site));
    std::int32_t offset = 0;
    assert(divert::displacement(site, site.target, offset) && offset == 0x01cec95d);
    assert(divert::displacement(site, -0x100000, offset) && offset == -0x100000 - 0x04869733);
    assert(!divert::displacement(site, std::int64_t { 1 } << 32, offset));
    assert(!divert::displacement(site, -(std::int64_t { 1 } << 31), offset));
    unsigned char out[divert::stubSize];
    divert::stub(out, 0x1122334455667788);
    const unsigned char expected[] { 0xff, 0x25, 0, 0, 0, 0, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0xcc,
        0xcc };
    assert(!std::memcmp(out, expected, sizeof(out)));
}
} // namespace

int main()
{
    reads();
    floors();
    operands();
}
