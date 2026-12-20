#include "engine/diagnostics/CombatJoinSources.h"
#include <cassert>
namespace e = obng::engine::events;
using S = e::JoinSource;
int main() {
	using e::ClassifyJoin;
	assert(ClassifyJoin(true, false, false, false, false) == S::Explicit);
	assert(ClassifyJoin(false, true, true, false, false) == S::Player);
	assert(ClassifyJoin(false, false, false, false, false) == S::Guard);
	assert(ClassifyJoin(false, false, false, true, false) == S::Unknown);
	assert(ClassifyJoin(false, false, false, true, true) == S::PlayerMember);
	e::JoinSources sources;
	sources.Add(S::Guard, 45, 0x11);
	sources.Add(S::Guard, 50, 0x22);
	sources.Add(S::Guard, 30, 0x33);
	sources.Add(S::OtherTarget, 12, 0x44);
	const auto& guard = sources.rows[unsigned(S::Guard)];
	assert(guard.total == 125 && guard.calls == 3 && guard.longest == 50 && guard.actor == 0x22);
	assert(sources.rows[unsigned(S::OtherTarget)].total == 12);
}
