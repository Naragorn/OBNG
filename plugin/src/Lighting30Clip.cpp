#include "Lighting30Clip.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "Lighting30List.h"
#include "Lighting30ShadowBias.h"
#include "Lighting30Specular.h"
#include "Memory.h"
#include "engine/render/Lighting30ClipLogic.h"

namespace obng::plugin {

namespace {

namespace clip = obng::engine::render::lighting30_clip;

using MakerFn = UInt32(__thiscall*)(UInt32 shader, UInt32 path, UInt32 macros, UInt32 profile, const char* name, UInt32 a5, UInt32 a6);
using LookupFn = UInt32(__thiscall*)(UInt32 package, const char* name);

LogFn g_log = nullptr;
bool g_on = false;      // the clip: the saturate written
bool g_hdrSeen = false; // a program was made with the game's HDR on: left unclipped
clip::Counts g_counts;  // the loader runs on one thread, at the renderer's start

template <typename Fn>
Fn Game(std::uint32_t address) {
	return reinterpret_cast<Fn>(static_cast<std::uintptr_t>(address));
}

UInt32 ValueAt(std::uint32_t address) {
	UInt32 value;
	std::memcpy(&value, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(address)), sizeof(value));
	return value;
}

// The named program's bytecode in the package: its light count noted for the list rule, an actor shadow's program given
// the game's depth bias, and - with the clip on - its light sum's add given the saturate.
void ReadProgram(const char* name) {
	const UInt32 package = ValueAt(clip::kPackage);
	const UInt32 entry = package != 0 && name != nullptr ? Game<LookupFn>(clip::kLookup)(package, name) : 0;
	if (entry == 0) {
		if (g_on) {
			clip::Count(g_counts, false, clip::Outcome::kBroken, false);
		}
		return;
	}
	const std::uint32_t* tokens = reinterpret_cast<const std::uint32_t*>(static_cast<std::uintptr_t>(entry) + clip::kEntryCode);
	const std::size_t count = clip::TokensOf(ValueAt(entry + clip::kEntryLength));
	NoteProgramLights(name, clip::ConstantRegisters(tokens, count, "LightData"));
	GiveGameShadowBias(name, entry + clip::kEntryCode, tokens, count);
	if (!g_on) {
		return;
	}
	const bool hdr = (ValueAt(clip::kHdr) & 0xFF) != 0;
	if (!clip::ClipsNow(g_on, hdr)) {
		g_hdrSeen = true;
		return;
	}
	const clip::Found found = clip::FindLightSum(tokens, count);
	bool written = false;
	if (found.outcome == clip::Outcome::kClip) {
		const std::uint32_t token = clip::WithSaturate(tokens[found.destination]);
		written = SafeWrite(entry + clip::kEntryCode + static_cast<UInt32>(found.destination) * 4, &token, sizeof(token));
	}
	clip::Count(g_counts, true, found.outcome, written);
}

// In place of the loader's calls of the pixel program maker: ECX the shader, six arguments, the name the fourth.
UInt32 __fastcall MakeProgram(UInt32 shader, void*, UInt32 path, UInt32 macros, UInt32 profile, const char* name, UInt32 a5, UInt32 a6) {
	ReadProgram(name);
	SetMakingLighting30Program(true);  // the maker's package lookup inside may hand it a program with the specular fade
	const UInt32 made = Game<MakerFn>(clip::kMaker)(shader, path, macros, profile, name, a5, a6);
	SetMakingLighting30Program(false);
	return made;
}

void CallBytes(std::uint32_t site, std::uintptr_t target, UInt8 bytes[5]) {
	const UInt32 relative = static_cast<UInt32>(target) - (site + 5);
	bytes[0] = 0xE8;
	std::memcpy(bytes + 1, &relative, 4);
}

// All three calls or none: a part of the programs clipped would be a third look.
bool RedirectMakerCalls() {
	UInt8 bytes[5];
	for (const std::uint32_t site : clip::kMakerCalls) {
		CallBytes(site, clip::kMaker, bytes);
		if (!Verify(site, bytes, sizeof(bytes))) {
			return false;
		}
	}
	bool written = true;
	for (const std::uint32_t site : clip::kMakerCalls) {
		CallBytes(site, reinterpret_cast<std::uintptr_t>(&MakeProgram), bytes);
		written = SafeWrite(site, bytes, sizeof(bytes)) && written;
	}
	return written;
}

}  // namespace

void InstallLighting30Clip(const char* iniPath, LogFn log, bool kindsOn) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	if (!kindsOn) {
		return;
	}
	const bool wanted = clip::On(static_cast<int>(GetPrivateProfileIntA("Probe", "Lighting30Clip", clip::Shipped(), iniPath)), kindsOn);
	g_log = log;
	if (!RedirectMakerCalls()) {
		log("Probe: Lighting30 clip - the loader's calls of the pixel program maker at %08X, %08X, %08X are not the game's own or could not "
		    "all be written; the light sum is not clipped, and the programs' light counts are not read (seven taken for every program)",
		    clip::kMakerCalls[0], clip::kMakerCalls[1], clip::kMakerCalls[2]);
		return;
	}
	g_on = wanted;
	log("Probe: Lighting30 clip - %s at %08X, %08X, %08X: as Lighting30Shader makes its pixel programs, each one's light count is read "
	    "from its constant table%s",
	    wanted ? "on" : "off (the light counts read only)", clip::kMakerCalls[0], clip::kMakerCalls[1], clip::kMakerCalls[2],
	    wanted ? ", and the add that completes ambient plus lights gets the saturate in the shader package's bytecode - the light sum clipped "
	             "at 1 before the texture, as the game's multi-pass path clips it. For everything this shader draws, the game's own hair and "
	             "heads too"
	           : "");
}

void LogLighting30ClipSummary() {
	if (!g_on) {
		return;
	}
	if (g_hdrSeen) {
		g_log("Probe: Lighting30 clip - the game renders with HDR: its multi-pass path leaves the light sum open there, so the one-pass "
		      "programs are left unclipped too");
		return;
	}
	g_log("Probe: Lighting30 clip - since the start %llu pixel programs made by the shader's loader: %llu clipped, %llu clipped already; left "
	      "as they are: %llu without the constant AmbientColor (no lighting programs), %llu whose sum has another shape, %llu no version 2 or "
	      "3 pixel program, %llu broken, %llu not in the package, %llu found and not written",
	      g_counts.asked, g_counts.clipped, g_counts.already, g_counts.noAmbient, g_counts.noSum, g_counts.noProgram, g_counts.broken,
	      g_counts.noEntry, g_counts.notWritten);
}

}  // namespace obng::plugin
