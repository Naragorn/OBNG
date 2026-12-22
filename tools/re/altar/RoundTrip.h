#pragma once
#include <cstdint>

namespace altar { namespace loop {
using Word = std::uint32_t;
constexpr Word roomId = 0x260df, playerId = 0x14, npcId = 0x1fc43;
constexpr Word maxAge = 135; // Simulation updates, not wall time.
struct World {
    Word session, cell, epoch, source, sourceLife, target, targetLife;
    bool valid() const {
        return session && cell == roomId && epoch && source == playerId && sourceLife &&
               target == npcId && targetLife;
    }
    bool operator==(const World& b) const {
        return session == b.session && cell == b.cell && epoch == b.epoch &&
            source == b.source && sourceLife == b.sourceLife && target == b.target && targetLife == b.targetLife;
    }
};

struct Key {
    World world;
    Word tick, swing;
    bool operator==(const Key& b) const {
        return world == b.world && tick == b.tick && swing == b.swing;
    }
};
struct Pose { float hp, x, y, z; };
enum class Status : Word { invalid, armed, apply, pending, accepted, rejected, unsettled };
struct Reply { Key key; Status status; Pose pose; float loss; };
static_assert(sizeof(Key) == 36 && sizeof(Reply) == 60, "Private wire layout");

inline bool live(Pose p) { return p.hp > 0 && p.hp <= 10000; }
inline bool closeTo(Pose a, Pose b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    // The two builds return different ground heights in this room.
    return live(a) && live(b) && x*x + y*y <= 16 && z*z <= 144;
}

inline bool matches(Pose player, Pose npc, Pose from, Pose to)
{
    return closeTo(player, from) && closeTo(npc, to);
}

inline bool credible(Pose p, float loss)
{
    // Subtraction turns an infinite or missing number into one that is not equal to zero.
    return live(p) && p.x - p.x == 0 && p.y - p.y == 0 && p.z - p.z == 0 && loss > 0 && loss <= 100;
}

// The box a single placement was checked for. A streamed pair does not use the reply as a place.
inline bool safe(Pose p, float loss)
{
    return live(p) && p.x >= 170 && p.x <= 510 && p.y >= 340 && p.y <= 560 &&
        p.z >= -210 && p.z <= -100 && loss > 0 && loss <= 100;
}

// One final pose for a restrained target. Do not send an in-flight sample as settled.
class Settle {
    Pose previous {};
    Word started = 0, quiet = 0;
public:
    void start(Word now, Pose initial) {
        started = now;
        previous = initial;
        quiet = 0;
    }
    bool stable() const { return quiet >= 4; }
    bool ready(Word now, Pose current) {
        const bool same = current.hp == previous.hp && current.x == previous.x &&
            current.y == previous.y && current.z == previous.z;
        quiet = same ? quiet + 1 : 0;
        previous = current;
        const Word age = now - started;
        return age >= maxAge || (age >= 18 && stable());
    }
};

// Single owner. Retain all eight decisions for this short session. Never recycle an ID.
class Authority {
    Reply slots[8] {};
    Word count = 0, retired = 0;

    Reply* find(Key k) {
        if (k.swing <= retired || k.swing > count) return nullptr;
        auto& entry = slots[k.swing - 1];
        return entry.key == k ? &entry : nullptr;
    }
public:
    void retire() { retired = count; }
    const Reply* saved(Key k) { return find(k); }
    Key begin(World world, Word now) {
        if (!world.valid() || count == 8 || !now) return {};
        if (count > retired) {
            const auto& last = slots[count - 1];
            if (!(last.key.world == world)) retire();
            else if (last.status == Status::pending || last.status == Status::armed) return {};
        }
        Key k {world, now, count + 1};
        slots[count++] = {k, Status::armed, {}, 0};
        return k;
    }
    Status report(Key k, World world, Word now, bool confirmed) {
        auto* entry = find(k);
        if (!entry) return Status::invalid;
        if (!(k.world == world)) {
            retire();
            return Status::invalid;
        }
        if (entry->status != Status::armed) return entry->status;
        if (!confirmed || now < k.tick || now - k.tick > maxAge)
            return entry->status = Status::rejected;
        // Reserve before entering any engine code that could reenter the observer.
        entry->status = Status::pending;
        return Status::apply;
    }
    bool finish(Key k, World world, Pose pose, float loss, bool stable = true) {
        auto* entry = find(k);
        if (!entry || entry->status != Status::pending) return false;
        if (!(k.world == world)) {
            retire();
            return false;
        }
        *entry = {k, stable ? Status::accepted : Status::unsettled, pose, loss};
        return true;
    }
};

struct Local {
    Word session, epoch, source, target;
    bool operator==(const Local& b) const {
        return session == b.session && epoch == b.epoch && source == b.source && target == b.target;
    }
};

// A separate presentation-side binding. Remote and local serials need not agree.
class Display {
    Key armed {};
    Local binding {};
    Word newest = 0;
public:
    void observe(Local current) {
        if (!(binding == current)) armed = {};
    }
    // The swing that may still take a contact, read after observe().
    const Key* open() const { return armed.swing ? &armed : nullptr; }
    bool arm(Key k, Local current) {
        observe(current);
        if (armed.swing || !k.world.valid() || !k.tick || k.swing <= newest ||
            current.session != k.world.session || !current.epoch || !current.source || !current.target)
            return false;
        armed = k;
        newest = k.swing;
        binding = current;
        return true;
    }
    bool take(const Reply& result, Local current) {
        observe(current);
        if (!armed.swing || !(armed == result.key)) return false;
        if (result.status == Status::rejected || result.status == Status::unsettled) armed = {};
        if (result.status != Status::accepted || !credible(result.pose, result.loss)) return false;
        armed = {};
        return true;
    }
};
} }
