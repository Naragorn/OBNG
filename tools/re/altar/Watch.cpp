// Diagnostic for Steam 19115871 in a disposable mirror. No game state writes.
// See knowledge/altar-pairing.md and the lab report for both layout checks.
#include "Observation.h"
#include <PluginAPI.h>
#include <Windows.h>
#include <cstdio>
#include <cstring>

extern "C" __declspec(dllexport) constinit OBSEPluginVersionData OBSEPlugin_Version { 1, 1, "AltarWatch",
    "OBNG", 0, 0, { 0x12000690, 0 }, 0, 0, 0, { } };

namespace
{
using namespace altar;
using Messages = OBSEMessagingInterface;
using Lookup = const void* (*)(std::uint32_t);
Lookup lookup;
UINT_PTR timer;
DWORD owner;
HANDLE output = INVALID_HANDLE_VALUE;
wchar_t report[MAX_PATH];
unsigned samples;

template <class T> T read(const void* ptr, unsigned offset)
{
    T result { };
    if (ptr)
        std::memcpy(&result, static_cast<const char*>(ptr) + offset, sizeof(result));
    return result;
}

const void* actor(std::uint32_t id)
{
    auto* ref = lookup(id);
    return read<unsigned char>(ref, 8) == 0x32 && read<unsigned>(ref, 0x10) == id ? ref : nullptr;
}

unsigned cell(const void* ref)
{
    const auto* c = read<const void*>(ref, 0x80);
    return read<unsigned char>(c, 8) == 0x30 ? read<unsigned>(c, 0x10) : 0;
}

void CALLBACK sample(HWND, UINT, UINT_PTR token, DWORD)
{
    if (output == INVALID_HANDLE_VALUE || !timer || token != timer || GetCurrentThreadId() != owner)
        return;
    if (++samples > 3600) {
        KillTimer(nullptr, timer);
        timer = 0;
        CloseHandle(output);
        output = INVALID_HANDLE_VALUE;
        return;
    }
    const auto* npc = actor(kNpc);
    const auto* player = actor(0x14);
    const auto* pair = read<const void*>(npc, 0x48);
    const unsigned flags = read<unsigned>(npc, 0xc);
    Reading r { npc ? kNpc : 0, read<unsigned>(read<const void*>(npc, 0x50), 0x10), cell(npc), cell(player),
        read<float>(npc, 0x64), read<float>(npc, 0x68), read<float>(npc, 0x6c),
        pair && read<const void*>(pair, 0) == npc, read<const void*>(pair, 8) != nullptr,
        read<unsigned char>(pair, 0x10) == 1, read<unsigned char>(npc, 0xe0) != 0, (flags & 0x800u) != 0 };
    char row[512];
    int n = std::snprintf(row, sizeof(row),
        "%llu %u %08x %08x %08x %08x %.3f %.3f %.3f %d %d %d %d %08x %.3f %.3f %.3f\n", GetTickCount64(),
        static_cast<unsigned>(classify(r)), r.id, r.base, r.actorCell, r.playerCell, r.x, r.y, r.z,
        r.backlink, r.host, r.active, r.pending, flags, read<float>(player, 0x64), read<float>(player, 0x68),
        read<float>(player, 0x6c));
    DWORD written = 0;
    if (n <= 0 || n >= static_cast<int>(sizeof(row))
        || !WriteFile(output, row, static_cast<DWORD>(n), &written, nullptr)
        || written != static_cast<DWORD>(n)) {
        KillTimer(nullptr, timer);
        timer = 0;
        CloseHandle(output);
        output = INVALID_HANDLE_VALUE;
    }
}

void loaded(Messages::Message* message)
{
    if (samples || timer || !message || message->type != Messages::kMessage_DataLoaded || !message->sender
        || std::strcmp(message->sender, "OBSE") != 0)
        return;
    owner = GetCurrentThreadId();
    output = CreateFileW(
        report, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output != INVALID_HANDLE_VALUE)
        timer = SetTimer(nullptr, 0, 250, sample);
}
} // namespace

extern "C" __declspec(dllexport) bool OBSEPlugin_Load(const OBSEInterface* api)
{
    if (!api || api->isEditor || api->runtimeVersion != 0x12000690 || !api->QueryInterface
        || !api->GetPluginHandle || GetFileAttributesW(L"AltarWatch.private") == INVALID_FILE_ATTRIBUTES)
        return false;
    auto length = GetFullPathNameW(L"AltarWatch.txt", MAX_PATH, report, nullptr);
    if (!length || length >= MAX_PATH)
        return false;
    auto* bus = static_cast<Messages*>(api->QueryInterface(kInterface_Messaging));
    if (!bus || !bus->RegisterListener || !bus->interfaceVersion)
        return false;
    // 0x1466114B0, verified against OBSE64 GameForms.cpp and the pinned image.
    const auto exe = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    if (!exe)
        return false;
    lookup = reinterpret_cast<Lookup>(exe + 0x066114b0);
    return bus->RegisterListener(api->GetPluginHandle(), "OBSE", loaded);
}
