#pragma once
#include "RoundTrip.h"
#include <atomic>

// Local identities only. Nothing here travels to the authority.
namespace altar::cue
{
struct Partner {
    const void *ref, *entry, *host, *process;

    bool operator==(const Partner&) const = default;
    bool valid() const { return ref && entry && host && process; }
};

struct Stamp {
    Partner player, target;
    loop::Local local;
    loop::Word swing;
};

inline bool current(const Stamp& sent, const Stamp& now)
{
    return sent.swing && sent.swing == now.swing && sent.local == now.local &&
        now.local.session && now.local.epoch && now.local.source && now.local.target &&
        now.player.valid() && now.target.valid() && now.player == sent.player &&
        now.target == sent.target && now.player.host != now.target.host;
}

// Single producer on the timer thread, single consumer on the UE game thread.
// Swing IDs never repeat for this session. Only the producer reads binding.
class Ticket {
    loop::Local binding {};
    std::atomic<loop::Word> pending {0};
public:
    void publish(const Stamp& stamp)
    {
        binding = stamp.local;
        pending.store(stamp.swing);
    }
    void observe(loop::Local now)
    {
        if (!(binding == now))
            pending.store(0);
    }
    bool claim(loop::Word swing)
    {
        return swing && pending.compare_exchange_strong(swing, 0);
    }
};

struct Listener {
    const void* object;
    std::uint64_t handle;
    bool supported;
    bool expired = false;
};

// Limit this lab to the pair observed on Valen, with no unrelated subscribers.
inline bool matches(const Listener* pair, int count)
{
    if (!pair || count != 2 || pair[0].object == pair[1].object || pair[0].handle == pair[1].handle)
        return false;
    for (int i = 0; i < count; ++i)
        if (!pair[i].object || !pair[i].handle || !pair[i].supported)
            return false;
    return !pair[0].expired || !pair[1].expired;
}
} // namespace altar::cue
