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

// Two slots of the paired pawn's movement component, called on the UE game thread around each move.
// The component must not carry the pawn as well, so it sees no velocity until its move is over.
altar::gait::Stride strides[2];
constexpr std::uintptr_t speedAt = 0xd0, requestAt = 0x570;
// Overlapping pawns get a speed that parts them, added to their own while walking. Viblivion decides the distance.
constexpr std::uintptr_t shoveAt = 0x1188;
void beforeMove(std::uintptr_t movement, float seconds)
{
    if (strides[0].leads(movement) || strides[1].leads(movement)) {
        *reinterpret_cast<altar::gait::Vector*>(movement + speedAt) = {};
        *reinterpret_cast<altar::gait::Vector*>(movement + shoveAt) = {};
    }
    reinterpret_cast<decltype(&beforeMove)>(exe + 0x04817c60)(movement, seconds);
}
// A capsule inside another shape is moved out of it, which put the pair up to 7 units beside its place.
bool resolve(std::uintptr_t movement, const void* adjustment, const void* hit, const void* rotation)
{
    if (strides[0].leads(movement) || strides[1].leads(movement))
        return false;
    return reinterpret_cast<decltype(&resolve)>(exe + 0x02ff5820)(movement, adjustment, hit, rotation);
}
// After a move the pawn turns towards the rotation its controller wants, at up to 600 degrees a second.
// That may be the player while Viblivion has the target look elsewhere.
void turn(std::uintptr_t movement, float seconds)
{
    if (!strides[0].leads(movement) && !strides[1].leads(movement))
        reinterpret_cast<decltype(&turn)>(exe + 0x02fef550)(movement, seconds);
}
// The path an animation covers, as a speed. Attacks step forward by up to 10 units within a frame or two.
altar::gait::Vector* animated(std::uintptr_t movement, altar::gait::Vector* out, const altar::gait::Vector* path,
    float seconds, const altar::gait::Vector* speed)
{
    if (!strides[0].leads(movement) && !strides[1].leads(movement))
        return reinterpret_cast<decltype(&animated)>(exe + 0x02fcff40)(movement, out, path, seconds, speed);
    *out = {};
    return out;
}
void afterMove(std::uintptr_t movement, float seconds, const void* place, const void* velocity)
{
    for (const auto& stride : strides) {
        const auto move = stride.moves(movement, GetTickCount64());
        if (!move.valid)
            continue;
        *reinterpret_cast<altar::gait::Vector*>(movement + speedAt) = altar::gait::velocity(move.pace);
        *reinterpret_cast<altar::gait::Vector*>(movement + requestAt) = altar::gait::request(move.pace);
    }
    reinterpret_cast<decltype(&afterMove)>(exe + 0x02fd1430)(movement, seconds, place, velocity);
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

// A pawn under this restriction reports contacts only with the targets on its list. Remastered fills the
// list for its own fights, so the target's blows at the player would pass through. Put back afterwards.
constexpr std::uintptr_t restrictedAt = 0x868;
void allow(std::uintptr_t pawn, bool ours)
{
    static std::uintptr_t opened = 0;
    if (pawn && pawn == opened && !ours)
        *reinterpret_cast<unsigned char*>(pawn + restrictedAt) = 1;
    if (!pawn || !ours) {
        opened = 0;
        return;
    }
    if (peek<unsigned char>(pawn, restrictedAt) == 1) {
        *reinterpret_cast<unsigned char*>(pawn + restrictedAt) = 0;
        opened = pawn;
    }
}

// The combat AI's own two messages to its pawn. The game picks the animation, as for a key press.
altar::swing::Show show;
template <class Argument> void order(const void* ref, unsigned send, unsigned label, unsigned function, Argument value)
{
    using Post = void (*)(const void*, const void*, const void*, const Argument*);
    reinterpret_cast<Post>(exe + send)(
        ref, reinterpret_cast<const void*>(exe + label), reinterpret_cast<const void*>(exe + function), &value);
}

bool answer(altar::loop::Pose from, altar::loop::Pose to)
{
    static HANDLE out = INVALID_HANDLE_VALUE;
    if (out == INVALID_HANDLE_VALUE) {
        char name[MAX_PATH];
        std::snprintf(name, sizeof(name), "%s.blow", prefix);
        out = CreateFileA(name, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (out == INVALID_HANDLE_VALUE)
            return false;
    }
    const auto note = altar::swing::seal({ track.wanted().world, show.current(), show.touched(), from, to, 0 });
    DWORD count = 0;
    SetFilePointer(out, 0, nullptr, FILE_BEGIN);
    return WriteFile(out, &note, sizeof(note), &count, nullptr) && count == sizeof(note);
}

void strike(ULONGLONG tick, const void* npc, bool runs, altar::loop::Pose from, altar::loop::Pose to)
{
    if (!track.leads()) {
        show.restart();
        return;
    }
    const auto& act = track.wanted().act;
    const auto next = show.observe(act, runs, tick);
    if (next.draw)
        order(npc, 0x0659c940, 0x08619220, 0x04730990, act.drawn != 0);
    // Announced first. Without the announcement Viblivion settles this swing alone.
    const bool told = next.strike && answer(from, to);
    if (told)
        order(npc, 0x06597fc0, 0x08627180, 0x0472f880, act.group);
    if (next.draw || next.strike)
        log("act %llu %lu %u %u %u %d%d\n", tick, GetCurrentThreadId(), act.serial, act.group, act.drawn, next.draw,
            told);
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

#include "Guard.inl"
#include "Harm.inl"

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
    const bool runs = step.verdict == altar::place::Verdict::moving || step.verdict == altar::place::Verdict::there;
    const altar::stream::Pace paces[] { track.wanted().player.pace, track.wanted().target.pace };
    for (unsigned i = 0; i < 2; ++i) {
        const auto entry = peek<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(pair[i]), 0x48);
        const auto pawn = track.leads() ? peek<std::uintptr_t>(entry, 8) : 0;
        led[i] = pawn;
        const auto movement = pawn ? peek<std::uintptr_t>(pawn, 0x770) : 0;
        if (movement)
            strides[i].lead(movement, runs ? paces[i] : altar::stream::Pace {}, tick);
        else
            strides[i].release();
    }
    const auto body = peek<std::uintptr_t>(peek<std::uintptr_t>(reinterpret_cast<std::uintptr_t>(npc), 0x48), 8);
    allow(body, track.leads());
    if (step.player)
        put(player, track.wanted().player);
    if (step.target)
        put(npc, track.wanted().target);
    strike(tick, npc, runs, b.at, a.at);
    const bool parried = ward(tick, player, npc, runs);
    suffer(tick, player, npc, runs, parried);
    if (step.verdict == altar::place::Verdict::none || (step.verdict == shown && !step.player && !step.target))
        return;
    shown = step.verdict;
    const auto& f = track.wanted();
    log("glide %llu %u %u %u %.3f %.3f %.4f %.3f %.3f %.4f %.3f %.3f %.4f %.3f %.3f %.4f %.3f %.3f\n", tick, f.tick,
        static_cast<unsigned>(shown), step.player | step.target << 1, a.at.x, a.at.y, a.yaw, b.at.x, b.at.y, b.yaw,
        f.player.at.x, f.player.at.y, f.player.yaw, f.target.at.x, f.target.at.y, f.target.yaw, pawnYaw(player),
        pawnYaw(npc));
}
