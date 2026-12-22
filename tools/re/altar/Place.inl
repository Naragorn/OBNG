// Included in namespace trace under ALTAR_OWN. Moves the bound pair to where Viblivion has it.
altar::loop::Pose standing(const void* ref, float hp)
{
    return { hp, altar::read<float>(ref, 0x64), altar::read<float>(ref, 0x68), altar::read<float>(ref, 0x6c) };
}

void notePlace(ULONGLONG tick, unsigned seq, altar::place::Verdict verdict, unsigned moved, const altar::loop::Pose& a,
    const altar::loop::Pose& b)
{
    log("place %llu %lu %u %u %u %.3f %.3f %.3f %.3f %.3f %.3f\n", tick, GetCurrentThreadId(), seq,
        static_cast<unsigned>(verdict), moved, a.x, a.y, a.z, b.x, b.y, b.z);
}

void follow(ULONGLONG tick, const void* player, const void* npc)
{
    static unsigned next = 1, active = 0; // The next file and the order being carried out.
    const auto now = view::bound;
    const auto a = standing(player, view::playerHealth(player, now.source));
    const auto b = standing(npc, health(npc, { now.target, 0 }));
    using altar::place::Verdict;
    const auto seen = orders.observe(now, a, b);
    if (seen != Verdict::none && seen != Verdict::moving)
        notePlace(tick, active, seen, 0, a, b);
    char name[MAX_PATH];
    std::snprintf(name, sizeof(name), "%s.place.%u", prefix, next);
    altar::place::Order order;
    if (!readFile(name, &order, sizeof(order)))
        return;
    const auto verdict = orders.take(order, now, view::display.open() != nullptr, a, b);
    unsigned moved = 0;
    if (verdict == Verdict::moving) {
        active = next;
        // The floors differ by six units, so each actor keeps its own height.
        if (orders.movesPlayer(a)) {
            forward(player, { run, next, 2, order.player.x, order.player.y, a.z });
            moved |= 1;
        }
        if (orders.movesTarget(b)) {
            forward(npc, { run, next, 2, order.target.x, order.target.y, b.z });
            moved |= 2;
        }
    }
    notePlace(tick, next++, verdict, moved, a, b);
}
