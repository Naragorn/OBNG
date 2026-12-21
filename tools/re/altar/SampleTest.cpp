#include "Sample.h"
#include <cassert>

using namespace altar;

namespace
{
struct Fake {
    char bytes[256] { };

    template <class T> void set(unsigned offset, T value)
    {
        assert(offset + sizeof(value) <= sizeof(bytes));
        std::memcpy(bytes + offset, &value, sizeof(value));
    }
};

Fake npc;
const void* lookupNpc(std::uint32_t)
{
    return npc.bytes;
}
}

int main()
{
    Fake base, player, entry, room;
    assert(!actor(lookupNpc, kNpc));
    npc.set<unsigned char>(8, 0x32);
    npc.set(0x10, kNpc);
    assert(!actor(lookupNpc, 0x14));
    const auto* ref = actor(lookupNpc, kNpc);
    assert(ref);
    base.set(0x10, kBase);
    room.set<unsigned char>(8, 0x30);
    room.set(0x10, 0x260dfu);
    npc.set(0x50, base.bytes);
    npc.set(0x80, room.bytes);
    npc.set(0x64, 275.f);
    npc.set(0x68, 435.f);
    npc.set(0x6c, -153.f);
    assert(classify(inspect(ref, nullptr)) == State::outside);
    player.set(0x80, room.bytes);
    assert(classify(inspect(ref, player.bytes)) == State::unpaired);
    entry.set(0, ref);
    entry.set(8, player.bytes);
    entry.set<unsigned char>(0x10, 1);
    npc.set(0x48, entry.bytes);
    const auto r = inspect(ref, player.bytes);
    assert(classify(r) == State::linked);
    assert(r.actorCell == 0x260df && r.x == 275 && r.y == 435 && r.z == -153);
    npc.set<unsigned char>(0xe0, 1);
    assert(classify(inspect(ref, player.bytes)) == State::pending);
    npc.set(0xc, 0x800u);
    assert(classify(inspect(ref, player.bytes)) == State::disabled);
    assert(classify(inspect(nullptr, player.bytes)) == State::wrongActor);
}
