#include "HitSample.h"
#include <cassert>

namespace
{
struct Fake {
    char bytes[512] { };
    template <class T> void set(unsigned offset, T value)
    {
        assert(offset + sizeof(value) <= sizeof(bytes));
        std::memcpy(bytes + offset, static_cast<const void*>(&value), sizeof(value));
    }
};
}

int main()
{
    using namespace altar;
    Fake ref, base, room, entry, host, process, slots, node;
    Lifetime lifetime;
    assert(!observeHit(nullptr, kBase, lifetime).generation);
    base.set(0x10, kBase);
    room.set<unsigned char>(8, 0x30);
    room.set(0x10, 0x260dfu);
    ref.set(0x50, base.bytes);
    ref.set(0x80, room.bytes);
    ref.set(0x48, entry.bytes);
    entry.set(0, ref.bytes);
    entry.set(8, host.bytes);
    entry.set<unsigned char>(0x10, 1);
    assert(!observeHit(ref.bytes, kBase + 1, lifetime).generation);
    assert(!observeHit(ref.bytes, kBase, lifetime).generation);
    ref.set(0x138, process.bytes);
    auto sample = [&] { return observeHit(ref.bytes, kBase, lifetime); };
    assert(sample().generation == 1 && sample().modifier == 0);
    process.set(0xf0, slots.bytes);
    slots.set(0, node.bytes);
    node.set<unsigned char>(0, 8);
    node.set(4, -1.25f);
    assert(sample().generation == 1 && sample().modifier == -1.25f);
    node.set<unsigned char>(0, 9);
    assert(!sample().generation);
    node.set<unsigned char>(0, 8);
    assert(sample().generation == 2);
    entry.set(8, room.bytes);
    assert(sample().generation == 3);
    ref.set<unsigned char>(0xe0, 1);
    assert(!sample().generation);
    ref.set<unsigned char>(0xe0, 0);
    assert(sample().generation == 4);
    entry.set<unsigned char>(0x10, 0);
    assert(!sample().generation);
    entry.set<unsigned char>(0x10, 1);
    room.set(0x10, 0x1234u);
    assert(!sample().generation);
    room.set(0x10, 0x260dfu);
    assert(sample().generation == 5);
    entry.set(0, room.bytes);
    assert(!sample().generation);
}
