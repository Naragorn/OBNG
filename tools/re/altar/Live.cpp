// Private Remastered 19115871 experiment. See knowledge/altar-live.md for the call sites.
#ifdef ALTAR_LOOP
#define ALTAR_HIT
#include "RoundTrip.h"
#ifdef ALTAR_CUE
#include "Cue.h"
#endif
#endif
#include "Live.h"
#include "Sample.h"
#ifdef ALTAR_HIT
#include "HitSample.h"
#endif
#ifdef ALTAR_CELL
#include "Divert.h"
#include "Ready.h"
#endif
#ifdef ALTAR_OWN
#if !defined(ALTAR_CELL) || !defined(ALTAR_LOOP)
#error "Ownership needs the cell gate and the loop"
#endif
#include "Own.h"
#include "Place.h"
#include "Swing.h"
#include "Harm.h"
#include "Guard.h"
#include "Gait.h"
#endif
#include <PluginAPI.h>
#include <Windows.h>
#include <cstdio>

extern "C" __declspec(dllexport) constinit OBSEPluginVersionData OBSEPlugin_Version { 1, 1, "AltarLive",
    "OBNG", 0, 0, { 0x12000690, 0 }, 0, 0, 0, { } };

namespace
{
using namespace altar;
using Messages = OBSEMessagingInterface;
using Toggle = void (*)();
using Send = void (*)(const void*, const void*, const void*, const float*, const float*, const float*,
    const float*, const float*, const float*, const float*, const unsigned*);
std::uintptr_t exe;
Lookup lookup;
UINT_PTR timer;
DWORD owner;
HANDLE output = INVALID_HANDLE_VALUE;
char prefix[MAX_PATH];
unsigned run, sequence = 1;
const void *heldController, *heldPair, *heldHost, *heldNpc;
ULONGLONG deadline;
bool busy;
#ifdef ALTAR_CELL
bool placed; // The whole scene passed the cell gate and nothing structural changed since.
#endif
#ifdef ALTAR_OWN
namespace trace { altar::stream::Frame latest(); }
place::Track track; // Viblivion's movement. No swing starts while the shown pair is not with it.
#endif

bool readFile(const char* path, void* dest, DWORD size)
{
    HANDLE file = CreateFileA(
        path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD readCount = 0;
    bool ok = GetFileSize(file, nullptr) == size && ReadFile(file, dest, size, &readCount, nullptr)
        && size == readCount;
    CloseHandle(file);
    return ok;
}

void forward(const void* npc, const Request& r)
{
    // Same typed arguments as the paired branch of SetPos. Leave the TES and physics setters alone.
    const float zero = 0, scale = 1;
    const unsigned flags = 0x16;
    reinterpret_cast<Send>(exe + 0x06a06370)(npc, reinterpret_cast<const void*>(exe + 0x0868ff08),
        reinterpret_cast<const void*>(exe + 0x0472fc60), &r.x, &r.y, &r.z, &zero, &zero, &zero, &scale,
        &flags);
}

struct Binding {
    const void *controller, *npc, *pair, *host;
};

void apply(Action action, const Request& request, const Binding& b)
{
    if (action == Action::freeze) {
        heldController = b.controller;
        heldPair = b.pair;
        heldHost = b.host;
        heldNpc = b.npc;
        deadline = GetTickCount64() + 90000;
        reinterpret_cast<Toggle>(exe + 0x06571d70)();
    } else if (action == Action::send) {
        forward(b.npc, request);
    } else if (action == Action::release) {
        reinterpret_cast<Toggle>(exe + 0x06571de0)();
        heldController = heldPair = heldHost = heldNpc = nullptr;
        deadline = 0;
    }
}

#ifdef ALTAR_HIT
// Only the two pinned NPCs. Never call a getter on an unexpected implementation.
float health(const void* ref, const HitSample& sample)
{
    using Getter = float (*)(const void*, unsigned);
    auto slot = read<std::uintptr_t>(read<const void*>(ref, 0), 0x580);
    if (!sample.generation || slot != exe + 0x065ae560)
        return -1;
    return reinterpret_cast<Getter>(slot)(ref, 8);
}

void observePair(HANDLE file, ULONGLONG tick, const void* npc)
{
    static Lifetime target, control;
    auto* other = actor(lookup, 0x1cb97);
    const auto a = observeHit(npc, kBase, target);
    const auto b = observeHit(other, 0x223ad, control);
    char line[512];
    int n = std::snprintf(line, sizeof(line),
        "hit %llu %u %.6f %.6f %u %.6f %.6f %.3f %.3f %.3f %lu %p %p %p %p %p %p %p %p %p\n",
        tick, a.generation, health(npc, a), a.modifier, b.generation, health(other, b), b.modifier,
        read<float>(other, 0x64), read<float>(other, 0x68), read<float>(other, 0x6c), owner,
        reinterpret_cast<void*>(exe), target.ref, target.entry, target.host, target.process, control.ref,
        control.entry, control.host, control.process);
    DWORD written = 0;
    if (n <= 0 || n >= static_cast<int>(sizeof(line))
        || !WriteFile(file, line, static_cast<DWORD>(n), &written, nullptr)
        || written != static_cast<DWORD>(n)) {
        CloseHandle(file);
        output = INVALID_HANDLE_VALUE;
    }
}
#endif

#ifdef ALTAR_LOOP
#include "LoopView.inl"
#ifdef ALTAR_POSE
#include "PoseSample.inl"
#endif
#endif

#ifdef ALTAR_CELL
#include "CellTrace.inl"
#endif

void record()
{
    auto tick = GetTickCount64();
#ifdef ALTAR_CELL
    trace::sample(tick);
#endif
    auto* npc = actor(lookup, kNpc);
    auto* player = actor(lookup, 0x14);
    auto r = inspect(npc, player);
    auto* pair = read<const void*>(npc, 0x48);
    auto* host = read<const void*>(pair, 8);
    auto* ctrl = read<const void*>(reinterpret_cast<const void*>(exe + 0x0941f808), 0);
    auto* hour = lookup(0x38);
    const bool clockOk = read<unsigned char>(hour, 8) == 4 && read<unsigned>(hour, 0x10) == 0x38
        && read<const void*>(reinterpret_cast<const void*>(exe + 0x09483438), 0x18) == hour;
    const float time = clockOk ? read<float>(hour, 0x44) : -1;
    Gate g { classify(r) == State::linked && r.actorCell == 0x260df && ctrl && time >= 0 && time < 24,
        heldController && heldController == ctrl, npc == heldNpc && pair == heldPair && host == heldHost,
        read<unsigned char>(ctrl, 0x10), read<unsigned>(ctrl, 0x178), read<unsigned>(ctrl, 0x17c) };
    char name[MAX_PATH];
    std::snprintf(name, sizeof(name), "%s.%u", prefix, sequence);
    Request request { };
    Action action = Action::idle;
    if (deadline && tick >= deadline && canRelease(g))
        action = Action::release;
    else if (readFile(name, &request, sizeof(request))) {
        action = decide(g, request, run, sequence++);
        if (deadline && action == Action::freeze)
            action = Action::reject;
    }
#ifdef ALTAR_HIT
    if (output != INVALID_HANDLE_VALUE)
        observePair(output, tick, npc);
#ifdef ALTAR_LOOP
#ifdef ALTAR_CUE
    if (action == Action::release || output == INVALID_HANDLE_VALUE) {
        view::queued.observe({});
#ifdef ALTAR_OWN
        view::blows.observe({});
        view::parries.observe({});
#endif
        g.valid = false;
    }
#endif
    if (output != INVALID_HANDLE_VALUE)
        view::sampleLoop(tick, g, player, npc);
#ifdef ALTAR_POSE
    if (output != INVALID_HANDLE_VALUE)
        pose::sample(tick, g, host);
#endif
#endif
    if (action == Action::send)
        action = Action::reject;
#endif
    if (output != INVALID_HANDLE_VALUE) {
        char line[512];
        int n = std::snprintf(line, sizeof(line),
            "%llu %u %u %u %.9f %u %08x %08x %.3f %.3f %.3f %d %.3f %.3f %.3f %u %u %.3f %.3f %.3f\n", tick,
            g.mode, g.first, g.next, time, static_cast<unsigned>(classify(r)), r.actorCell, r.playerCell, r.x,
            r.y, r.z, g.same, read<float>(player, 0x64), read<float>(player, 0x68), read<float>(player, 0x6c),
            request.sequence, static_cast<unsigned>(action), request.x, request.y, request.z);
        DWORD written = 0;
        if (n <= 0 || n >= static_cast<int>(sizeof(line))
            || !WriteFile(output, line, static_cast<DWORD>(n), &written, nullptr)
            || written != static_cast<DWORD>(n)) {
            CloseHandle(output);
            output = INVALID_HANDLE_VALUE;
        }
    }
    if (output != INVALID_HANDLE_VALUE || action == Action::release)
        apply(action, request, { ctrl, npc, pair, host });
}

void CALLBACK sample(HWND, UINT, UINT_PTR token, DWORD)
{
    if (!busy && timer && timer == token && owner == GetCurrentThreadId()) {
        busy = true;
        record();
        busy = false;
    }
}

#ifdef ALTAR_OWN
// Between the samples, at most once per message pump of the game.
void CALLBACK glide(HWND, UINT, UINT_PTR, DWORD)
{
    if (!busy && output != INVALID_HANDLE_VALUE && owner == GetCurrentThreadId()) {
        busy = true;
        trace::follow(GetTickCount64());
        busy = false;
    }
}
#endif

void loaded(Messages::Message* msg)
{
    if (timer || !msg || msg->type != Messages::kMessage_DataLoaded || !msg->sender
        || std::strcmp(msg->sender, "OBSE"))
        return;
    owner = GetCurrentThreadId();
    char name[MAX_PATH];
    std::snprintf(name, sizeof(name), "%s.log", prefix);
    output = CreateFileA(
        name, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE)
        return;
#ifdef ALTAR_CELL
    if (!trace::begin()) {
        CloseHandle(output);
        output = INVALID_HANDLE_VALUE;
        return;
    }
#endif
    timer = SetTimer(nullptr, 0, 100, sample);
    if (!timer) {
        CloseHandle(output);
        output = INVALID_HANDLE_VALUE;
    }
#ifdef ALTAR_OWN
    else
        SetTimer(nullptr, 0, 10, glide);
#endif
}
} // namespace

extern "C" __declspec(dllexport) bool OBSEPlugin_Load(const OBSEInterface* api)
{
    if (!api || api->isEditor || api->runtimeVersion != 0x12000690 || !api->QueryInterface
        || !api->GetPluginHandle || !readFile("AltarLive.private", &run, sizeof(run)) || !run)
        return false;
    const auto length = GetFullPathNameA("AltarLive", MAX_PATH, prefix, nullptr);
    if (!length || length > MAX_PATH - 16)
        return false;
    auto* bus = static_cast<Messages*>(api->QueryInterface(kInterface_Messaging));
    if (!bus || !bus->RegisterListener || !bus->interfaceVersion)
        return false;
    exe = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    if (!exe)
        return false;
    lookup = reinterpret_cast<Lookup>(exe + 0x066114b0);
    return bus->RegisterListener(api->GetPluginHandle(), "OBSE", loaded);
}
