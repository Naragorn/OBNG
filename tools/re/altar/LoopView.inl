// Included only by the private ALTAR_LOOP sampler inside Live.cpp.
namespace view {
using namespace altar::loop;
struct Packet { Local binding; Reply result; };
static_assert(sizeof(Packet) == 76, "Local binding plus reply");

#ifndef ALTAR_CUE
// CombatEvent_Hit copies seven 16-byte chunks. No projectile or push flag.
// This diagnostic never runs the retail reverse hit or writes retail HP.
void reaction(const void* player, const void* target, float loss)
{
    using Sender = void (*)(const void*, const void*, const void*, const void*, const void*, const void*);
    struct Event {
        float magnitude;
        unsigned char rest[108];
    } event {loss, {}};
    static_assert(sizeof(Event) == 0x70 && offsetof(Event, rest) == 4);
    const void* arrow = nullptr;
    reinterpret_cast<Sender>(exe + 0x0659ade0)(player, reinterpret_cast<const void*>(exe + 0x08618960),
        reinterpret_cast<const void*>(exe + 0x0472d390), static_cast<const char*>(target) + 0x48,
        &event, &arrow);
}

#endif

Local local(const void* player, const void* npc)
{
    static Lifetime source, target;
    static const void* room = nullptr;
    static Word generation = 0;
    const auto* current = cell(player) == roomId ? read<const void*>(player, 0x80) : nullptr;
    if (current && current != room) ++generation;
    room = current;
    const auto a = observeHit(player, 7, source);
    const auto b = observeHit(npc, kBase, target);
    return { run, current ? generation : 0, a.generation, b.generation };
}

#ifdef ALTAR_CUE
#include "PlayCue.inl"
#endif

// Blows that ended on the target's guard so far.
Word stopped()
{
#ifdef ALTAR_OWN
    const auto f = trace::latest();
    return (stream::whole(f) ? f : track.wanted()).guard.target.hits;
#else
    return 0;
#endif
}

Display display;
Local bound; // The binding of the last sample, empty while anything about it was in doubt.

float playerHealth(const void* player, Word life)
{
    using Getter = float (*)(const void*, unsigned);
    auto getter = read<std::uintptr_t>(read<const void*>(player, 0), 0x580);
    return life && getter == exe + 0x065f7cf0 ? reinterpret_cast<Getter>(getter)(player, 8) : -1;
}

void sampleLoop(ULONGLONG tick, const Gate& g, const void* player, const void* npc)
{
    static Word sequenceNo = 1, total = 0;
    static Lifetime ordinary;
    [[maybe_unused]] static Word met = 0;
    static HANDLE trace = INVALID_HANDLE_VALUE;
    char name[MAX_PATH];
    if (trace == INVALID_HANDLE_VALUE) {
        std::snprintf(name, sizeof(name), "%s.view", prefix);
        trace = CreateFileA(name, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (trace == INVALID_HANDLE_VALUE) return;
    }
    const auto binding = local(player, npc);
    bool ready = g.valid && g.same && g.mode == 2 && canRelease(g);
#ifdef ALTAR_CELL
    ready = ready && placed;
#endif
    bound = ready ? binding : Local {};
    display.observe(bound);
#ifdef ALTAR_CUE
    queued.observe(ready ? binding : Local {});
#ifdef ALTAR_OWN
    blows.observe(ready ? binding : Local {});
    parries.observe(ready ? binding : Local {});
#endif
#endif
    std::snprintf(name, sizeof(name), "%s.reply.%u", prefix, sequenceNo);
    bool settled = true;
#ifdef ALTAR_OWN
    settled = track.following();
#endif
    Packet packet {};
    Word seq = 0, event = 0;
    if (readFile(name, &packet, sizeof(packet))) {
        seq = sequenceNo++;
        event = 1;
        const auto& result = packet.result;
        if (ready && packet.binding == binding) {
            if (result.status == Status::armed && settled && display.arm(result.key, binding)) {
                event = 2;
                met = stopped();
            }
            else if (display.take(result, binding)) {
                event = 3;
                ++total;
#ifdef ALTAR_CUE
                // A blow on the target's guard has its own picture, see Guard.inl.
                if (stopped() == met) enqueue(player, npc, binding, result.key.swing);
#else
                reaction(player, npc, result.loss);
#endif
#if !defined(ALTAR_POSE) && !defined(ALTAR_CUE)
                if (safe(result.pose, result.loss))
                    forward(npc, { run, seq, 2, result.pose.x, result.pose.y, result.pose.z });
#endif
            }
        }
    }
    const auto* other = actor(lookup, 0x1cb99);
    const auto sample = observeHit(other, 0x223ab, ordinary);
    const float hp = playerHealth(player, binding.source);
    char line[320];
    const int n = std::snprintf(line, sizeof(line),
        "%llu %u %u %u %u %u %u %u %u %u %.6f %.6f %.6f %.3f %.3f %.3f %p %p %.6f\n",
        tick, binding.session, binding.epoch, binding.source, binding.target, seq, event, total,
        packet.result.key.swing, sample.generation, packet.result.pose.hp, packet.result.loss,
        health(other, sample), read<float>(other, 0x64), read<float>(other, 0x68), read<float>(other, 0x6c),
        player, read<const void*>(player, 0x48), hp);
    DWORD written = 0;
    if (n <= 0 || n >= static_cast<int>(sizeof(line)) ||
        !WriteFile(trace, line, static_cast<DWORD>(n), &written, nullptr) || written != static_cast<DWORD>(n)) {
        CloseHandle(trace);
        trace = INVALID_HANDLE_VALUE;
    }
}
} // namespace view
