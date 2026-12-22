// Included in namespace trace under ALTAR_OWN. The player's health bar and the reaction to a blow come
// from Viblivion. The health in Remastered's own game state stays as it is.
altar::harm::Flinch flinch;
std::atomic<float> part { -1 }; // Viblivion's share of the bar, negative while nothing is bound.

// Receiver of Set_New_Health_Bar_Value on the UE game thread. Both senders in the HUD end here.
void gauge(std::uintptr_t menu, float local)
{
    static float last = -1;
    const float wanted = part.load();
    const float shown = wanted >= 0 ? wanted : local;
    reinterpret_cast<decltype(&gauge)>(exe + 0x0476db70)(menu, shown);
    if (shown != last) {
        // What the widget's own model holds now, the field that 0x14492F100 writes.
        const auto model = reinterpret_cast<std::uintptr_t (*)(std::uintptr_t)>(exe + 0x00d890e0)(menu);
        log("bar %llu %lu %.6f %.6f %d %.6f\n", GetTickCount64(), GetCurrentThreadId(), local, shown, wanted >= 0,
            peek<float>(model, 0xd0));
    }
    last = shown;
}

// The game's own HUDMainMenu, found as its refresh at 0x14656CB50 does. TES thread only.
const void* hud()
{
    const auto* tile = reinterpret_cast<const void* (*)(unsigned)>(exe + 0x066f1f80)(0x3ec);
    if (!tile)
        return nullptr;
    const auto* menu = reinterpret_cast<const void* (*)(const void*)>(exe + 0x066f1f30)(tile);
    using Cast = const void* (*)(const void*, long, const void*, const void*, int);
    return reinterpret_cast<Cast>(exe + 0x06bfc4d6)(
        menu, 0, reinterpret_cast<const void*>(exe + 0x08fe4b60), reinterpret_cast<const void*>(exe + 0x08fe4df0), 0);
}

// The hold hides the whole HUD like a menu would. The pair's fight goes on, so its bar has to be there.
void unveil(ULONGLONG tick, const void* menu, bool ours)
{
    static bool opened = false;
    const bool visible = altar::read<unsigned char>(menu, 0x100) != 0;
    if (ours && !visible) {
        reinterpret_cast<void (*)(const void*)>(exe + 0x066fe270)(menu);
        opened = true;
        log("hud %llu 1\n", tick);
    }
    // Released, the game shows it itself. Only a hold without a bound pair hides it again.
    if (!ours && opened && visible && heldController) {
        reinterpret_cast<void (*)(const void*)>(exe + 0x066fe110)(menu);
        log("hud %llu 0\n", tick);
    }
    opened = opened && ours;
}

void suffer(ULONGLONG tick, [[maybe_unused]] const void* player, const void* npc, bool runs, bool parried)
{
    static bool led = false;
    const bool leads = track.leads();
    if (!leads && !led)
        return;
    led = leads;
    const auto& f = track.wanted();
    const float wanted = leads && altar::harm::sound(f.harm) ? f.harm.part : -1;
    const bool changed = part.exchange(wanted) != wanted;
    const auto* menu = hud();
    if (menu) {
        unveil(tick, menu, leads);
        if (changed) // The HUD's own refresh, 8 is health.
            reinterpret_cast<void (*)(const void*, unsigned)>(exe + 0x067002d0)(menu, 8);
    }
    if (!leads) {
        flinch.restart();
        return;
    }
    if (!flinch.observe(f.harm, runs))
        return;
#ifdef ALTAR_CUE
    const bool sent = !parried && view::blow(npc, player, view::bound, f.harm.hits, f.harm.loss);
#else
    const bool sent = false && parried;
#endif
    // Blood on the screen from the attacker's side, stronger for a larger share of the health.
    const float share = altar::harm::share(f.harm.loss, f.player.at.hp);
    if (menu)
        reinterpret_cast<void (*)(const void*, const void*, float)>(exe + 0x066fe170)(menu, npc, share);
    log("hurt %llu %lu %u %.6f %.6f %d%d\n", tick, GetCurrentThreadId(), f.harm.hits, f.harm.loss, share, sent,
        menu != nullptr);
}
