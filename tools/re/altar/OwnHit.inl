// Included in namespace trace. Contacts of owned actors leave the TES consumers here.
altar::own::Contacts contacts;

bool publish(const altar::own::Report& report)
{
    char temporary[MAX_PATH], name[MAX_PATH];
    std::snprintf(temporary, sizeof(temporary), "%s.contact.new", prefix);
    std::snprintf(name, sizeof(name), "%s.contact.%u", prefix, report.key.swing);
    HANDLE out = CreateFileA(temporary, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const bool ok = WriteFile(out, &report, sizeof(report), &written, nullptr) && written == sizeof(report);
    CloseHandle(out);
    return ok && MoveFileA(temporary, name); // Refuses an existing report.
}

altar::own::Route capture(std::uintptr_t source, std::uintptr_t target, Subject a, Subject b, bool melee)
{
    using namespace altar::own;
    const auto* player = actor(lookup, altar::loop::playerId);
    const auto* npc = actor(lookup, altar::loop::npcId);
    // Same thread as the sampler. Read everything again, the last sample can be 100 ms old.
    const bool same = melee && held(player, npc) && a.ref == reinterpret_cast<std::uintptr_t>(player)
        && b.ref == reinterpret_cast<std::uintptr_t>(npc) && peek<std::uintptr_t>(a.ref, 0x48) == source
        && peek<std::uintptr_t>(b.ref, 0x48) == target;
    const auto* key = view::display.open();
    const auto route = contacts.observe(a.id, b.id, same, key, view::bound);
    if (route != Route::capture)
        return route;
    const Report report { *key, a.id, b.id, standing(player, view::playerHealth(player, view::bound.source)),
        standing(npc, health(npc, { view::bound.target, 0 })) };
    return publish(report) ? route : Route::drop;
}

// The target's blow at the player goes to Viblivion, once for each swing it asked for.
void struck(std::uintptr_t source, std::uintptr_t target, Subject a, Subject b)
{
    const auto* player = actor(lookup, altar::loop::playerId);
    const auto* npc = actor(lookup, altar::loop::npcId);
    if (a.id != altar::loop::npcId || b.id != altar::loop::playerId || !held(player, npc)
        || peek<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(npc), 0x48) != source
        || peek<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(player), 0x48) != target)
        return;
    const auto swing = show.touch(GetTickCount64());
    const bool sent = swing && answer(standing(npc, health(npc, { view::bound.target, 0 })),
        standing(player, view::playerHealth(player, view::bound.source)));
    log("blow %llu %lu %u %d\n", GetTickCount64(), GetCurrentThreadId(), swing, sent);
}

void note(const char* kind, Subject a, Subject b, float power, altar::own::Route route, int hand)
{
    log("%s %llu %lu %x %x %.3f %u %.6f %d\n", kind, GetTickCount64(), GetCurrentThreadId(), a.id, b.id, power,
        static_cast<unsigned>(route), subject(peek<std::uintptr_t>(b.ref, 0x48)).modifier, hand);
}

void melee(std::uintptr_t source, bool first, std::uintptr_t target, int hand, float power)
{
    const auto a = subject(source), b = subject(target);
    const auto route = capture(source, target, a, b, true);
    if (route == altar::own::Route::original)
        reinterpret_cast<decltype(&melee)>(exe + 0x06557770)(source, first, target, hand, power);
    struck(source, target, a, b);
    note("melee", a, b, power, route, hand);
}

void bash(std::uintptr_t source, std::uintptr_t target)
{
    const auto a = subject(source), b = subject(target);
    const auto route = capture(source, target, a, b, false);
    if (route == altar::own::Route::original)
        reinterpret_cast<decltype(&bash)>(exe + 0x06557b30)(source, target);
    note("bash", a, b, 0, route, 0);
}
