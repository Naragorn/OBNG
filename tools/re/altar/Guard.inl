// Included in namespace trace under ALTAR_OWN. Viblivion's guards on Remastered's pair.
altar::guard::Shield shield;

// The game's own message for a raised or lowered guard. Its receiver sets the tag a key press would.
void cover(const void* ref, bool up)
{
    order(ref, 0x0659c940, 0x08618808, 0x0472f6f0, up);
}

// True when this frame brought a blow on the player's guard. Its reaction is part of the parry.
bool ward(ULONGLONG tick, const void* player, const void* npc, bool runs)
{
    using namespace altar::guard;
    if (!track.leads()) {
        // The guard was ours. Left up it would stay so, nobody holds a key.
        if ((shield.up() & mine) && player)
            cover(player, false);
        if ((shield.up() & his) && npc)
            cover(npc, false);
        shield.restart();
        return false;
    }
    const auto& f = track.wanted();
    const auto next = shield.observe(f.guard, runs);
    if (next.player.turn)
        cover(player, next.player.up);
    if (next.target.turn)
        cover(npc, next.target.up);
    unsigned sent = 0;
#ifdef ALTAR_CUE
    if (next.player.parry && view::parry(npc, player, view::bound, f.guard.player, true))
        sent |= mine;
    if (next.target.parry && view::parry(player, npc, view::bound, f.guard.target, false))
        sent |= his;
#endif
    if (next.player.turn || next.target.turn || next.player.parry || next.target.parry)
        log("guard %llu %lu %u %u %u %.6f %.6f %u%u %u\n", tick, GetCurrentThreadId(), f.guard.up, f.guard.player.hits,
            f.guard.target.hits, f.guard.player.part, f.guard.target.part, f.guard.player.recoil, f.guard.target.recoil,
            sent);
    return next.player.parry;
}
