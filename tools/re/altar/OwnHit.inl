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
    const auto now = view::local(player, npc);
    const auto* controller = altar::read<const void*>(reinterpret_cast<const void*>(exe + 0x0941f808), 0);
    const bool same = melee && now == view::bound && controller && controller == heldController
        && altar::read<unsigned char>(controller, 0x10) == 2 && a.ref == reinterpret_cast<std::uintptr_t>(player)
        && b.ref == reinterpret_cast<std::uintptr_t>(npc) && peek<std::uintptr_t>(a.ref, 0x48) == source
        && peek<std::uintptr_t>(b.ref, 0x48) == target;
    const auto* key = view::display.open();
    const auto route = contacts.observe(a.id, b.id, same, key, now);
    if (route != Route::capture)
        return route;
    const auto pose = [](const void* ref, float hp) {
        return altar::loop::Pose { hp, altar::read<float>(ref, 0x64), altar::read<float>(ref, 0x68),
            altar::read<float>(ref, 0x6c) };
    };
    const Report report { *key, a.id, b.id, pose(player, view::playerHealth(player, now.source)),
        pose(npc, health(npc, { now.target, 0 })) };
    return publish(report) ? route : Route::drop;
}

void note(const char* kind, Subject a, Subject b, float power, altar::own::Route route)
{
    log("%s %llu %lu %x %x %.3f %u %.6f\n", kind, GetTickCount64(), GetCurrentThreadId(), a.id, b.id, power,
        static_cast<unsigned>(route), subject(peek<std::uintptr_t>(b.ref, 0x48)).modifier);
}

void melee(std::uintptr_t source, bool first, std::uintptr_t target, int hand, float power)
{
    const auto a = subject(source), b = subject(target);
    const auto route = capture(source, target, a, b, true);
    if (route == altar::own::Route::original)
        reinterpret_cast<decltype(&melee)>(exe + 0x06557770)(source, first, target, hand, power);
    note("melee", a, b, power, route);
}

void bash(std::uintptr_t source, std::uintptr_t target)
{
    const auto a = subject(source), b = subject(target);
    const auto route = capture(source, target, a, b, false);
    if (route == altar::own::Route::original)
        reinterpret_cast<decltype(&bash)>(exe + 0x06557b30)(source, target);
    note("bash", a, b, 0, route);
}
