#pragma once

#include <cstdio>

#include "PeriodicAllies.h"

namespace obng::engine::allies {

enum class Mode { Original, Compact, Check, Alternate, Reverse };

constexpr Mode Setting(int value) {
	return value >= 1 && value <= 4 ? static_cast<Mode>(value) : Mode::Original;
}

using Tick = unsigned long long;
struct AllyFrame {
	unsigned calls{}, built{}, raw{}, unique{}, wrong{}, micros{};
};

// Private to the main thread. The production route has no timer or frame logging.
template <class Id>
class Route {
	Collection<Id> collection;
	unsigned serial{}, used{};
	Tick start{}, batch{};
	char line[1900]{};
	unsigned pos{};

	template <class Port>
	bool Materialize(Port& p, Id& list) {
		bool ok = true;
		collection.Emit([&](Id m) {
			if (ok) ok = p.Prepend(list, m);
		});
		if (!ok) {
			p.Free(list);
			return false;
		}
		collection.Apply(p);
		return true;
	}

public:
	bool busy{};
	Mode mode{};
	AllyFrame frame{};

	bool Active() const {
		if (mode == Mode::Compact) return true;
		if (mode != Mode::Alternate && mode != Mode::Reverse) return false;
		return (((serial + 1) & 2) != 0) != (mode == Mode::Reverse);
	}

	template <class Port, class Original>
	Id Get(Port& p, Id events, Id owner, Original original) {
		if (busy || mode == Mode::Original) return original();
		const bool timed = mode == Mode::Alternate || mode == Mode::Reverse;
		const Tick then = timed ? p.Now() : 0;
		const bool check = mode == Mode::Check;
		const bool trace = timed || check;
		Id list = 0;
		busy = true;
		if ((check || Active()) && collection.Build(p, events, owner)) {
			if (check) {
				list = original();
				frame.wrong += !collection.Matches(p, list);
			} else if (!Materialize(p, list)) {
				busy = false;
				return original();
			}
			if (trace) {
				++frame.built;
				frame.raw += collection.count;
				frame.unique += collection.unique;
			}
		} else {
			list = original();
		}
		busy = false;
		if (trace) ++frame.calls;
		if (timed) frame.micros += static_cast<unsigned>(p.Now() - then);
		return list;
	}

	template <class Log>
	void Step(Tick now, Log log) {
		if (!start) {
			start = now;
			frame = {};
			return;
		}
		if (!used) {
			batch = start;
			pos = std::snprintf(line, sizeof(line), "AllySteps %u %u %llu", static_cast<unsigned>(mode), serial, start);
		}
		// 16 rows of seven decimal fields fit even at the 32-bit counter limit.
		pos += std::snprintf(line + pos, sizeof(line) - pos, " %llu/%u/%u/%u/%u/%u/%u", now - start,
		                     frame.calls, frame.built, frame.raw, frame.unique, frame.wrong, frame.micros);
		if (++used == 16 || now - batch >= 1000000 || frame.wrong) {
			log(line);
			used = 0;
		}
		++serial;
		frame = {};
		start = now;
	}
};
}  // namespace obng::engine::allies
