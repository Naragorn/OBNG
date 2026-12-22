// Included in namespace trace under ALTAR_OWN. The bound pair follows Viblivion's in every frame.
altar::loop::Pose standing(const void* ref, float hp)
{
    return { hp, altar::read<float>(ref, 0x64), altar::read<float>(ref, 0x68), altar::read<float>(ref, 0x6c) };
}

altar::stream::Stand stand(const void* ref, float hp)
{
    return { standing(ref, hp), altar::read<float>(ref, 0x60) };
}

// The label and the arguments of the paired branch of SetAngle. 0x5D there keeps the place, 0x5C moves as well.
void put(const void* ref, const altar::stream::Stand& to)
{
    const float x = to.at.x, y = to.at.y, z = altar::read<float>(ref, 0x6c), yaw = to.yaw, scale = 1;
    const float pitch = altar::read<float>(ref, 0x58), roll = altar::read<float>(ref, 0x5c);
    const unsigned flags = 0x5c;
    reinterpret_cast<Send>(exe + 0x06a06370)(ref, reinterpret_cast<const void*>(exe + 0x0868ff28),
        reinterpret_cast<const void*>(exe + 0x0472fc60), &x, &y, &z, &pitch, &roll, &yaw, &scale, &flags);
}

// Every move looks for a free spot first and puts the pawn 47.6 units aside when its capsule touches
// anything. Viblivion's actors come closer to each other and to furniture. The bound pair stays there.
std::atomic<std::uintptr_t> led[2]; // Pawns whose place is the authority's. May be read on another thread.
struct Vector { double x, y, z; };
Vector* spot(std::uintptr_t pawn, Vector* out, const Vector* wanted, const void* rotation)
{
    const bool ours = pawn && (pawn == led[0].load() || pawn == led[1].load());
    if (ours)
        *out = *wanted;
    else
        out = reinterpret_cast<decltype(&spot)>(exe + 0x04854e40)(pawn, out, wanted, rotation);
    log("spot %llu %lu %p %d %.3f %.3f %.3f %.3f\n", GetTickCount64(), GetCurrentThreadId(),
        reinterpret_cast<void*>(pawn), ours, wanted->x, wanted->y, out->x, out->y);
    return out;
}

// The pawn's own answer in degrees, from the root component's rotation. Evidence only.
double pawnYaw(const void* ref)
{
    const auto entry = peek<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(ref), 0x48);
    const auto root = peek<std::uintptr_t>(peek<std::uintptr_t>(entry, 8), 0x1a0);
    const double x = peek<double>(root, 0x260), y = peek<double>(root, 0x268), z = peek<double>(root, 0x270),
                 w = peek<double>(root, 0x278);
    return std::atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)) * 57.295779513;
}

// The controller that holds the clock is ours and nothing changed since the last sample.
bool held(const void* player, const void* npc)
{
    const auto* controller = altar::read<const void*>(reinterpret_cast<const void*>(exe + 0x0941f808), 0);
    return controller && controller == heldController && altar::read<unsigned char>(controller, 0x10) == 2
        && view::local(player, npc) == view::bound;
}

altar::stream::Frame latest()
{
    static HANDLE in = INVALID_HANDLE_VALUE;
    altar::stream::Frame frame {};
    if (in == INVALID_HANDLE_VALUE) {
        char name[MAX_PATH];
        std::snprintf(name, sizeof(name), "%s.stream", prefix);
        in = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (in == INVALID_HANDLE_VALUE)
            return {};
    }
    DWORD count = 0;
    SetFilePointer(in, 0, nullptr, FILE_BEGIN);
    return ReadFile(in, &frame, sizeof(frame), &count, nullptr) && count == sizeof(frame) ? frame
                                                                                            : altar::stream::Frame {};
}

void follow(ULONGLONG tick)
{
    static unsigned next = 1;
    static auto shown = altar::place::Verdict::none;
    const auto* player = actor(lookup, altar::loop::playerId);
    const auto* npc = actor(lookup, altar::loop::npcId);
    const auto now = held(player, npc) ? view::bound : altar::loop::Local {};
    char name[MAX_PATH];
    std::snprintf(name, sizeof(name), "%s.place.%u", prefix, next);
    altar::place::Grant grant;
    if (readFile(name, &grant, sizeof(grant)))
        log("place %llu %lu %u %u\n", tick, GetCurrentThreadId(), next++,
            static_cast<unsigned>(track.join(grant, now)));
    const auto a = stand(player, view::playerHealth(player, now.source));
    const auto b = stand(npc, health(npc, { now.target, 0 }));
    const auto step = track.step(latest(), now, tick, a, b);
    const void* pair[] { player, npc };
    for (unsigned i = 0; i < 2; ++i)
        led[i] = track.leads()
            ? peek<std::uintptr_t>(peek<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(pair[i]), 0x48), 8)
            : 0;
    if (step.player)
        put(player, track.wanted().player);
    if (step.target)
        put(npc, track.wanted().target);
    if (step.verdict == altar::place::Verdict::none || (step.verdict == shown && !step.player && !step.target))
        return;
    shown = step.verdict;
    const auto& f = track.wanted();
    log("glide %llu %u %u %u %.3f %.3f %.4f %.3f %.3f %.4f %.3f %.3f %.4f %.3f %.3f %.4f %.3f %.3f\n", tick, f.tick,
        static_cast<unsigned>(shown), step.player | step.target << 1, a.at.x, a.at.y, a.yaw, b.at.x, b.at.y, b.yaw,
        f.player.at.x, f.player.at.y, f.player.yaw, f.target.at.x, f.target.at.y, f.target.yaw, pawnYaw(player),
        pawnYaw(npc));
}
