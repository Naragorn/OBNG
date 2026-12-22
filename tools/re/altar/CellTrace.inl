// Private transition trace. Diverted calls reach the original function, except the late release
// under ALTAR_HOLD and the falls and blows of the bound actors under ALTAR_OWN.
namespace trace {
using altar::divert::Site;
constexpr unsigned actors[] { 0x14, 0x1fc43, 0x1cb97 };
HANDLE file = INVALID_HANDLE_VALUE;
altar::ready::Levels levels;
std::atomic<std::uintptr_t> travel { 0 }; // The presentation's own level change state.

const auto fetch = [](std::uintptr_t from, void* to, std::size_t size) {
    SIZE_T done = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(from), to, size, &done)
        && done == size;
};

template <class T> T peek(std::uintptr_t p, unsigned offset)
{
    T result {};
    altar::body::get(fetch, p, offset, result);
    return result;
}

template <class... Args> void log(const char* format, Args... args)
{
    char line[640];
    const int n = std::snprintf(line, sizeof(line), format, args...);
    DWORD written = 0;
    if (file != INVALID_HANDLE_VALUE && n > 0 && n < static_cast<int>(sizeof(line)))
        WriteFile(file, line, static_cast<DWORD>(n), &written, nullptr);
}

struct Subject {
    std::uintptr_t ref;
    unsigned id;
    float modifier; // Process AV 8 slot zero for an NPC, the +0x6B4 field for the player.
    float z;
};

Subject subject(std::uintptr_t entry)
{
    Subject s { peek<std::uintptr_t>(entry, 0), 0, 0, 0 };
    s.id = peek<unsigned>(s.ref, 0x10);
    s.z = peek<float>(s.ref, 0x6c);
    if (s.id == 0x14)
        s.modifier = peek<float>(s.ref, 0x6b4);
    else {
        const auto node = peek<std::uintptr_t>(peek<std::uintptr_t>(peek<std::uintptr_t>(s.ref, 0x138), 0xf0), 0);
        s.modifier = peek<unsigned char>(node, 0) == 8 ? peek<float>(node, 4) : 0;
    }
    return s;
}

// The health field on both sides of the original consumer, on its own thread.
void fall(std::uintptr_t entry, float seconds)
{
    const auto a = subject(entry);
#ifdef ALTAR_OWN
    // Health belongs to the authority. The report is kept as evidence and goes no further.
    if (altar::own::owned(a.id)) {
        log("kept %llu %lu %x %p %.6f %.6f %.3f\n", GetTickCount64(), GetCurrentThreadId(), a.id,
            reinterpret_cast<void*>(entry), seconds, a.modifier, a.z);
        return;
    }
#endif
    reinterpret_cast<decltype(&fall)>(exe + 0x06556090)(entry, seconds);
    const auto b = subject(entry);
    log("fall %llu %lu %x %p %.6f %.6f %.6f %.3f\n", GetTickCount64(), GetCurrentThreadId(), a.id,
        reinterpret_cast<void*>(entry), seconds, a.modifier, b.modifier, a.z);
}

void lost(std::uintptr_t entry)
{
    const auto a = subject(entry);
    reinterpret_cast<decltype(&lost)>(exe + 0x065541f0)(entry);
    const auto b = subject(entry);
    log("lost %llu %lu %x %p %.3f %.3f\n", GetTickCount64(), GetCurrentThreadId(), a.id,
        reinterpret_cast<void*>(entry), a.z, b.z);
}

template <unsigned Target, char Kind> void level(std::uintptr_t object)
{
    const auto loaded = peek<std::uintptr_t>(object, 0x1b0);
    log("level %llu %lu %c %p %llx %p %p\n", GetTickCount64(), GetCurrentThreadId(), Kind,
        reinterpret_cast<void*>(object), peek<unsigned long long>(object, 0x1a8), reinterpret_cast<void*>(loaded),
        reinterpret_cast<void*>(peek<std::uintptr_t>(loaded, 0x20)));
    if (Kind == 'h')
        levels.onHidden(object);
    else if (Kind == 'u')
        levels.onUnloaded(object);
    reinterpret_cast<void (*)(std::uintptr_t)>(exe + Target)(object);
    if (Kind == 's')
        levels.onShown(object);
    if (Kind == 's' || Kind == 'l')
        travel.store(reinterpret_cast<std::uintptr_t (*)(const void*)>(exe + 0x048858d0)(nullptr));
}

// Change_Level_With_Fade. Three string objects and a form ID, passed through unread.
void change(std::uintptr_t entry, bool first, bool second, const void* a, const void* b, const void* c, unsigned id)
{
    const auto state = travel.load();
    log("change %llu %lu %x %p %d%d %u %u %u\n", GetTickCount64(), GetCurrentThreadId(), id,
        reinterpret_cast<void*>(entry), first, second, peek<unsigned char>(state, 0xb9), peek<int>(state, 0xc0),
        peek<unsigned char>(state, 0x200));
    reinterpret_cast<decltype(&change)>(exe + 0x04704980)(entry, first, second, a, b, c, id);
}

// The fade's own steps. All of them receive the level change state.
void step(char kind, std::uintptr_t state, unsigned before)
{
    log("fade %llu %lu %c %u %u %d\n", GetTickCount64(), GetCurrentThreadId(), kind, before,
        peek<unsigned char>(state, 0x200), peek<int>(state, 0x78));
}

template <unsigned Target, char Kind> void fade(std::uintptr_t state)
{
    const unsigned before = peek<unsigned char>(state, 0x200);
    reinterpret_cast<void (*)(std::uintptr_t)>(exe + Target)(state);
    step(Kind, state, before);
}

// Two delayed callbacks that release the held actors. Neither checks which change it belongs to.
template <unsigned Target, char Kind> bool release(std::uintptr_t callback)
{
    const auto state = peek<std::uintptr_t>(callback, 0x18);
    const unsigned before = peek<unsigned char>(state, 0x200);
#ifdef ALTAR_HOLD
    // The previous change's release, arriving while the next one still holds the actors.
    if (altar::ready::travel(state, fetch).dark()) {
        step(Kind - 'a' + 'A', state, before);
        return true;
    }
#endif
    const bool result = reinterpret_cast<bool (*)(std::uintptr_t)>(exe + Target)(callback);
    step(Kind, state, before);
    return result;
}

void detach(std::uintptr_t entry)
{
    const auto host = peek<std::uintptr_t>(entry, 8);
    log("detach %llu %lu %x %p %p %u\n", GetTickCount64(), GetCurrentThreadId(),
        peek<unsigned>(peek<std::uintptr_t>(entry, 0), 0x10), reinterpret_cast<void*>(entry),
        reinterpret_cast<void*>(host), peek<unsigned char>(entry, 0x10));
    levels.onDetach(host);
    reinterpret_cast<decltype(&detach)>(exe + 0x047058b0)(entry);
    log("detached %llu %p\n", GetTickCount64(), reinterpret_cast<void*>(entry));
}

#ifdef ALTAR_OWN
#include "Place.inl"
#include "OwnHit.inl"
#endif

struct Diversion {
    Site site;
    void* function;
};

// All or nothing. A partial match leaves the image untouched.
bool install(const Diversion* list, unsigned count)
{
    unsigned char* page = nullptr;
    for (std::uintptr_t p = exe - 0x100000; !page && p > exe - 0x40000000; p -= 0x100000)
        page = static_cast<unsigned char*>(VirtualAlloc(
            reinterpret_cast<void*>(p), 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!page || count > 0x1000 / altar::divert::stubSize)
        return false;
    std::int32_t offsets[32];
    if (count > 32)
        return false;
    for (unsigned i = 0; i < count; ++i) {
        auto* out = page + i * altar::divert::stubSize;
        altar::divert::stub(out, reinterpret_cast<std::uint64_t>(list[i].function));
        if (!altar::divert::original(reinterpret_cast<const unsigned char*>(exe + list[i].site.rva), list[i].site)
            || !altar::divert::displacement(list[i].site,
                reinterpret_cast<std::intptr_t>(out) - static_cast<std::intptr_t>(exe), offsets[i]))
            return false;
    }
    DWORD old = 0;
    if (!VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old))
        return false;
    for (unsigned i = 0; i < count; ++i) {
        auto* at = reinterpret_cast<void*>(exe + list[i].site.rva + list[i].site.length);
        if (!VirtualProtect(at, 4, PAGE_EXECUTE_READWRITE, &old))
            return false;
        std::memcpy(at, &offsets[i], 4);
        VirtualProtect(at, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), at, 4);
    }
    return true;
}

// Function pointers in constant data. Checked before any site is written.
bool pointsToOriginal(const Diversion* list, unsigned count)
{
    for (unsigned i = 0; i < count; ++i)
        if (peek<std::uintptr_t>(exe, list[i].site.rva) != exe + list[i].site.target)
            return false;
    return true;
}

bool point(const Diversion* list, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        auto* at = reinterpret_cast<void*>(exe + list[i].site.rva);
        DWORD old = 0;
        if (!VirtualProtect(at, 8, PAGE_READWRITE, &old))
            return false;
        std::memcpy(at, &list[i].function, 8);
        VirtualProtect(at, 8, old, &old);
    }
    return true;
}

bool begin()
{
    const Diversion pointers[] {
        { { 0x07d7bc98, {}, 0, 0x04881640 }, reinterpret_cast<void*>(release<0x04881640, 'x'>) },
        { { 0x07d7bca0, {}, 0, 0x048817f0 }, reinterpret_cast<void*>(release<0x048817f0, 'y'>) },
#ifdef ALTAR_OWN
        { { 0x07d040e8, {}, 0, 0x04817c60 }, reinterpret_cast<void*>(beforeMove) },
        { { 0x07d04300, {}, 0, 0x02fd1430 }, reinterpret_cast<void*>(afterMove) },
        { { 0x07d03e40, {}, 0, 0x02ff5820 }, reinterpret_cast<void*>(resolve) },
        { { 0x07d041a8, {}, 0, 0x02fef550 }, reinterpret_cast<void*>(turn) },
        { { 0x07d04518, {}, 0, 0x02fcff40 }, reinterpret_cast<void*>(animated) },
#endif
    };
    const Diversion list[] {
        { { 0x0486972c, { 0x48, 0x8d, 0x0d }, 3, 0x06556090 }, reinterpret_cast<void*>(fall) },
        { { 0x048539c3, { 0x48, 0x8d, 0x0d }, 3, 0x065541f0 }, reinterpret_cast<void*>(lost) },
        { { 0x0482b11b, { 0x48, 0x8d, 0x0d }, 3, 0x065541f0 }, reinterpret_cast<void*>(lost) },
        { { 0x0467ab95, { 0xe9 }, 1, 0x048352e0 }, reinterpret_cast<void*>(level<0x048352e0, 'h'>) },
        { { 0x0467abb5, { 0xe9 }, 1, 0x04835440 }, reinterpret_cast<void*>(level<0x04835440, 'l'>) },
        { { 0x0467abd5, { 0xe9 }, 1, 0x048354b0 }, reinterpret_cast<void*>(level<0x048354b0, 's'>) },
        { { 0x0467abf5, { 0xe9 }, 1, 0x048357c0 }, reinterpret_cast<void*>(level<0x048357c0, 'u'>) },
        { { 0x0467a915, { 0xe9 }, 1, 0x0488be30 }, reinterpret_cast<void*>(fade<0x0488be30, 'a'>) },
        { { 0x0467a935, { 0xe9 }, 1, 0x0488c280 }, reinterpret_cast<void*>(fade<0x0488c280, 'm'>) },
        { { 0x0467ab35, { 0xe9 }, 1, 0x0488ca70 }, reinterpret_cast<void*>(fade<0x0488ca70, 'g'>) },
        { { 0x0467ab55, { 0xe9 }, 1, 0x0488ca80 }, reinterpret_cast<void*>(fade<0x0488ca80, 'b'>) },
        { { 0x0467ab15, { 0xe9 }, 1, 0x0488ca30 }, reinterpret_cast<void*>(fade<0x0488ca30, 'o'>) },
        { { 0x0665fc73, { 0x48, 0x8d, 0x05 }, 3, 0x04704980 }, reinterpret_cast<void*>(change) },
        { { 0x0665ff0c, { 0x48, 0x8d, 0x05 }, 3, 0x047058b0 }, reinterpret_cast<void*>(detach) },
#ifdef ALTAR_OWN
        { { 0x04865d4b, { 0x48, 0x8d, 0x05 }, 3, 0x06557770 }, reinterpret_cast<void*>(melee) },
        { { 0x04982bcd, { 0x48, 0x8d, 0x05 }, 3, 0x06557770 }, reinterpret_cast<void*>(melee) },
        { { 0x0484cb12, { 0xe8 }, 1, 0x04854e40 }, reinterpret_cast<void*>(spot) },
        { { 0x066fd4f1, { 0x48, 0x8d, 0x05 }, 3, 0x0476db70 }, reinterpret_cast<void*>(gauge) },
        { { 0x067004d3, { 0x48, 0x8d, 0x05 }, 3, 0x0476db70 }, reinterpret_cast<void*>(gauge) },
        { { 0x0486626f, { 0x48, 0x8d, 0x05 }, 3, 0x06557b30 }, reinterpret_cast<void*>(bash) },
#endif
    };
    char name[MAX_PATH];
    std::snprintf(name, sizeof(name), "%s.cell", prefix);
    file = CreateFileA(
        name, FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    constexpr unsigned pointerCount = sizeof(pointers) / sizeof(pointers[0]);
    const bool ok = file != INVALID_HANDLE_VALUE && pointsToOriginal(pointers, pointerCount)
        && install(list, sizeof(list) / sizeof(list[0])) && point(pointers, pointerCount);
    log("begin %llu %lu %d %p\n", GetTickCount64(), GetCurrentThreadId(), ok, reinterpret_cast<void*>(exe));
    return ok;
}

void sample(ULONGLONG tick)
{
    static altar::ready::Gate alone, together;
    altar::body::Body list[sizeof(actors) / sizeof(actors[0])];
    unsigned n = 0;
    for (const auto id : actors) {
        const auto ref = reinterpret_cast<std::uintptr_t>(actor(lookup, id));
        const auto& b = list[n++] = altar::body::observe(ref, fetch);
        const auto s = subject(b.entry);
        const auto outer = peek<std::uintptr_t>(b.base, 0x20), room = peek<std::uintptr_t>(outer, 0x20);
        log("body %llu %x %08x %d %u %u %.3f %.6f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.6f %d%d %p %p %p %p\n", tick, id,
            b.cell, b.active, b.mode, b.floor, b.distance, b.timer, b.speed, b.at[0], b.at[1], b.at[2], b.root[0],
            b.root[1], b.root[2], s.modifier, altar::body::supported(b), altar::body::agrees(b),
            reinterpret_cast<void*>(b.pawn), reinterpret_cast<void*>(b.base), reinterpret_cast<void*>(outer),
            reinterpret_cast<void*>(room));
    }
    const auto place = altar::ready::locate(list[0].ref, fetch);
    const bool shown = levels.isShown(place.level);
    const auto state = travel.load();
    const bool idle = altar::ready::travel(state, fetch).idle();
    static altar::ready::Latch latch;
    // Leaving needs only the player. A new binding needs everyone in it.
    const auto first = alone.observe(tick, place, shown, idle, list, 1);
    const auto all = together.observe(tick, place, shown, idle, list, n);
    placed = latch.observe(all);
    log("ready %llu %x %d %u %u %p %u %d %u %u %u %u %d %d\n", tick, place.id, shown,
        static_cast<unsigned>(first), static_cast<unsigned>(all), reinterpret_cast<void*>(place.level),
        peek<unsigned char>(state, 0xb9), peek<int>(state, 0xc0), peek<unsigned char>(state, 0x150),
        peek<unsigned char>(state, 0x1f1), peek<unsigned char>(state, 0x200), peek<unsigned char>(state, 0x210),
        peek<int>(state, 0x78), placed);
}
} // namespace trace
