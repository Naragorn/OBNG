// Private, pinned melee experiment only. Included in namespace view.
using altar::cue::Partner;
using altar::cue::Listener;
using altar::cue::Stamp;
struct Payload {
    Stamp stamp;
    unsigned char padding[112 - sizeof(Stamp)];
};
struct Vector { double x, y, z; };
struct Geometry {
    Vector point, normal, direction;
    unsigned char rest[40];
};
struct Reaction {
    Vector point, direction;
    const void* attacker;
    std::uint64_t weapon;
    unsigned char flags[8];
};
static_assert(sizeof(Payload) == 0x70 && sizeof(Geometry) == 0x70);
static_assert(sizeof(Reaction) == 0x48 && offsetof(Reaction, attacker) == 0x30);

cue::Ticket queued;
#ifdef ALTAR_OWN
cue::Ticket blows; // The target's, the other one holds the player's.
cue::Ticket parries; // The player's blows on the target's guard.
#endif

Partner partner(const void* ref)
{
    const auto* entry = read<const void*>(ref, 0x48);
    return {ref, entry, read<const void*>(entry, 8), read<const void*>(ref, 0x138)};
}

bool listeners(const void* pawn, Listener (&pair)[2])
{
    if (read<int>(pawn, 0xab0) != 2 || read<int>(pawn, 0xab4) < 2 || read<int>(pawn, 0xabc))
        return false;
    const auto* data = read<const void*>(pawn, 0xaa8);
    for (unsigned i = 0; i < 2; ++i) {
        const auto* d = read<const char*>(data, 16 * i);
        if (!d || read<unsigned>(data, 16 * i + 8) != 3 ||
            read<std::uintptr_t>(d, 0) != exe + 0x0734c0a0 ||
            read<std::uintptr_t>(d, 0x20) != exe + 0x047c6758)
            return false;
        using Resolve = const void* (*)(const void*);
        const auto* anim = reinterpret_cast<Resolve>(exe + 0x01126290)(d + 0x18);
        // The animation owner is reached via its outer mesh (0x142E2C4C0).
        const auto* mesh = read<const void*>(anim, 0x20);
        const auto* ownerPawn = read<const void*>(mesh, 0xa8);
        pair[i] = {d, read<std::uint64_t>(d, 0x10),
            !anim || ownerPawn == pawn, !anim};
    }
    return cue::matches(pair, 2);
}

bool finite(Vector v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Contact point, direction and weapon as the ordinary melee hit derives them. From a to b.
bool describe(const Partner& a, const Partner& b, Geometry& hit, Reaction& event)
{
    const auto* equipment = read<const void*>(a.host, 0x7d8);
    if (!equipment || !read<const void*>(b.host, 0x320))
        return false;
    using Contact = Geometry* (*)(const void*, Geometry*, const void*);
    using Tag = std::uint64_t* (*)(const void*, std::uint64_t*);
    std::uint64_t weapon = 0;
    if (reinterpret_cast<Contact>(exe + 0x048542c0)(b.host, &hit, a.host) != &hit ||
        !finite(hit.point) || !finite(hit.normal) || !finite(hit.direction) ||
        reinterpret_cast<Tag>(exe + 0x048bb6c0)(equipment, &weapon) != &weapon)
        return false;
    event = {hit.point, hit.direction, a.host, weapon, {}};
    return true;
}

void play(const Partner& a, const Partner& b)
{
    Geometry hit {};
    Reaction event {};
    if (!describe(a, b, hit, event))
        return;
    Listener initial[2] {};
    if (!listeners(b.host, initial))
        return;
    // Resolve the weak listener again after the first callback. No retained array.
    using Execute = bool (*)(const void*, const Reaction*);
    for (int i = 1; i >= 0; --i) {
        Listener now[2] {};
        if (initial[i].expired)
            continue;
        if (!listeners(b.host, now) || now[i].expired || initial[i].object != now[i].object ||
            initial[i].handle != now[i].handle ||
            !reinterpret_cast<Execute>(exe + 0x02931ef0)(now[i].object, &event))
            return;
    }
}

bool linked(const void* entry, const Partner& sent)
{
    return entry == sent.entry && read<const void*>(entry, 0) == sent.ref &&
        read<const void*>(entry, 8) == sent.host && read<unsigned char>(entry, 0x10) == 1 &&
        !(read<unsigned>(sent.host, 8) & 0x60000000u);
}

void consume(const void* source, const void* target, const Payload* msg, const void* arrow)
{
    // Do not call TES lookup or read the timer's mutable lifetime state on GameThread.
    if (!msg || arrow || !queued.claim(msg->stamp.swing))
        return;
    const auto& stamp = msg->stamp;
    if (linked(source, stamp.player) && linked(target, stamp.target))
        play(stamp.player, stamp.target);
}

void enqueue(const void* player, const void* target, Local binding, Word swing)
{
    using Sender = void (*)(const void*, const void*, decltype(&consume), const void*, const Payload*,
        const void* const*);
    const Payload data {{partner(player), partner(target), binding, swing}, {}};
    const void* arrow = nullptr;
    const Stamp check {partner(player), partner(target), local(player, target), swing};
    if (!cue::current(data.stamp, check))
        return;
    queued.publish(data.stamp);
    reinterpret_cast<Sender>(exe + 0x0659ade0)(player, reinterpret_cast<const void*>(exe + 0x08618960),
        consume, static_cast<const char*>(target) + 0x48, &data, &arrow);
}

#ifdef ALTAR_OWN
struct Blow {
    Stamp stamp; // Here the target strikes and the player is struck.
    float loss, part;
    unsigned char guarded, recoil, onPlayer;
    unsigned char padding[112 - sizeof(Stamp) - 2 * sizeof(float) - 3];
};
static_assert(sizeof(Blow) == 0x70);

// The record both ends of an ordinary melee hit get, OnCombatHitDeal and OnCombatHitTake.
struct Struck {
    const void *attacker, *target;
    float health, fatigue, blocked;
    unsigned char bow, spell;
    std::uint64_t projectile;
    unsigned char guarded, counter, staggered, down, recoil, alive, sneak;
    float knockback;
};
static_assert(sizeof(Struck) == 0x38 && offsetof(Struck, blocked) == 0x18 && offsetof(Struck, projectile) == 0x20 &&
    offsetof(Struck, guarded) == 0x28 && offsetof(Struck, recoil) == 0x2c && offsetof(Struck, knockback) == 0x30);

// A blow on a guard: sound, sparks, the shaken guard and the attacker thrown back. The game's own two steps.
void parried(const Partner& a, const Partner& b, const Struck& how)
{
    if (!read<const void*>(a.host, 0x7d8) || !read<const void*>(b.host, 0x7d8) || !read<const void*>(b.host, 0xd30))
        return;
    Struck s = how;
    s.attacker = a.host;
    s.target = b.host;
    reinterpret_cast<void (*)(void*, const void*)>(exe + 0x01125c20)(&s.projectile, nullptr);
    using End = void (*)(const void*, const Struck*);
    reinterpret_cast<End>(exe + 0x0485d970)(a.host, &s);
    reinterpret_cast<End>(exe + 0x0485e3c0)(b.host, &s);
}

// The step of an ordinary hit that only shows it: voice, animation listeners and the pawn's own event.
void recoil(const void* source, const void* target, const Blow* msg, const void* arrow)
{
    if (!msg || arrow || !(msg->guarded && !msg->onPlayer ? parries : blows).claim(msg->stamp.swing))
        return;
    const auto &a = msg->stamp.player, &b = msg->stamp.target;
    Geometry hit {};
    Reaction event {};
    if (!linked(source, a) || !linked(target, b))
        return;
    if (msg->guarded) {
        Struck s {};
        s.health = msg->loss;
        s.blocked = msg->part;
        s.guarded = s.alive = 1;
        s.recoil = msg->recoil;
        parried(a, b, s);
        return;
    }
    if (!describe(a, b, hit, event))
        return;
    using Show = void (*)(const void*, float, const Reaction*, const Vector*);
    reinterpret_cast<Show>(exe + 0x04865960)(b.host, msg->loss, &event, &hit.normal);
}

bool post(const void* source, const void* target, const Blow& data, cue::Ticket& ticket)
{
    using Sender = void (*)(const void*, const void*, decltype(&recoil), const void*, const Blow*,
        const void* const*);
    const void* arrow = nullptr;
    if (!cue::current(data.stamp, data.stamp))
        return false;
    ticket.publish(data.stamp);
    reinterpret_cast<Sender>(exe + 0x0659ade0)(source, reinterpret_cast<const void*>(exe + 0x08618960),
        recoil, static_cast<const char*>(target) + 0x48, &data, &arrow);
    return true;
}

bool blow(const void* source, const void* target, Local binding, Word number, float loss)
{
    const Blow data {{partner(source), partner(target), binding, number}, loss, 0, 0, 0, 1, {}};
    return post(source, target, data, blows);
}

// Numbered apart from the plain blows, both kinds on the player share one ticket.
bool parry(const void* source, const void* target, Local binding, const stream::Parry& p, bool onPlayer)
{
    const Blow data {{partner(source), partner(target), binding, p.hits | 0x80000000u}, p.loss, p.part, 1, p.recoil != 0,
        onPlayer, {}};
    return post(source, target, data, onPlayer ? blows : parries);
}
#endif
