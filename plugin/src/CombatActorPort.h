#pragma once

#include <cstdint>
#include <cstring>

namespace obng::plugin {
struct CombatContext {
	std::uint32_t script{}, owner{};
};

enum class ScriptEntry { Other, Runner, Command };

// Entry thunk slot 0 holds the return address. ScriptRunner::Run receives
// script, owner. SCRIPT_FUNCTION_ARGS receives reference third, script fifth.
template<class Read>
CombatContext ReadScriptContext(ScriptEntry entry, const std::uint32_t* slot, Read word) {
	if (entry == ScriptEntry::Other) return {};
	const bool runner = entry == ScriptEntry::Runner;
	auto id = [&](std::uint32_t form) { return form ? word(form + 0x0C) : 0u; };
	return {id(slot[runner ? 1 : 5]), id(slot[runner ? 2 : 3])};
}

struct CombatScope {
	CombatContext& current;
	CombatContext saved;
	CombatScope(CombatContext& slot, CombatContext value) : current(slot), saved(slot) { slot = value; }
	~CombatScope() { current = saved; }
};

inline std::uint32_t PlacedReference(const double* value) {
	std::uint32_t id{};
	if (value) std::memcpy(&id, value, sizeof(id));
	return id;
}

template<unsigned N>
void CombatName(char (&out)[N], const char* text) {
	unsigned i{};
	while (text && i + 1 < N && text[i]) {
		out[i] = static_cast<unsigned char>(text[i]) < 32 ? ' ' : text[i];
		++i;
	}
	out[i] = 0;
}

struct CombatActorId {
	std::uint32_t ref, base;
};

// Classic-only diagnostic port. Offsets from ActorCensus.cpp, checked against
// xOBSE GameForms.h and GameObjects.h. Never retain or log engine addresses.
static_assert(sizeof(CombatActorId) == 8);

template<class Read>
CombatActorId ReadClassicActor(std::uint32_t ref, Read word) {
	if (!ref) return {};
	const auto base = word(ref + 0x1C);
	return {word(ref + 0x0C), base ? word(base + 0x0C) : 0u};
}

}  // namespace obng::plugin
