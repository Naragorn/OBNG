#pragma once

namespace obng::engine::events {
// "Explicit" includes deliberate skips of team selection for duplicate entries.
enum class JoinSource : unsigned { Explicit, Player, Guard, Unknown, PlayerMember, OtherTarget, NullEvent, Count };

constexpr JoinSource ClassifyJoin(bool explicitTeam, bool player, bool unknownDisposition,
                                  bool eligible, bool playerBlocked) {
	if (explicitTeam) return JoinSource::Explicit;
	if (player) return JoinSource::Player;
	if (unknownDisposition) return JoinSource::Unknown;
	if (!eligible) return JoinSource::Guard;
	return playerBlocked ? JoinSource::PlayerMember : JoinSource::Unknown;
}

struct JoinSources {
	using Tick = unsigned long long;
	struct Row { Tick total{}, longest{}; unsigned calls{}, actor{}; };
	Row rows[unsigned(JoinSource::Count)]{};

	void Add(JoinSource source, Tick duration, unsigned actor) {
		auto& r = rows[unsigned(source)];
		++r.calls;
		r.total += duration;
		if (duration > r.longest) {
			r.longest = duration;
			r.actor = actor;
		}
	}
	template<class Emit> void Report(Emit emit) const {
		constexpr const char* names[]{"explicit", "player", "guard", "other", "playerMember", "target", "nullEvent"};
		static_assert(sizeof(names) / sizeof(*names) == unsigned(JoinSource::Count));
		for (unsigned i = 0; i < unsigned(JoinSource::Count); ++i)
			if (rows[i].calls) emit(names[i], rows[i]);
	}
};
}
