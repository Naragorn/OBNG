// The memo of [Route] GrassChunkIndex (src/engine/render/GrassChunkIndexLogic.h).
#include <memory>

#include "Check.h"
#include "engine/render/GrassChunkIndexLogic.h"

using namespace obng::engine::render::grass_chunk_index;

int main() {
	auto memo = std::make_unique<Memo>();
	Memo& m = *memo;
	Section("Kept answers");
	Check(m.Find(7, 100) == Answer::Unknown, "nothing kept: unknown");
	m.Keep(7, 100, true);
	m.Keep(8, 100, false);
	Check(m.Find(7, 100) == Answer::Yes && m.Find(8, 100) == Answer::No && m.Find(9, 100) == Answer::Unknown && m.Find(7, 101) == Answer::Unknown,
	      "an answer is kept by kind and seed");
	m.Keep(8, 100, true);
	Check(m.Find(8, 100) == Answer::Yes, "a new answer takes the old one's place");
	m.Keep(7, -5, true);
	Check(m.Find(7, -5) == Answer::Yes, "a negative seed");

	Section("Forgetting");
	m.ForgetSeed(100);
	Check(m.Find(7, 100) == Answer::Unknown && m.Find(8, 100) == Answer::Unknown && m.Find(7, -5) == Answer::Yes, "a seed forgotten, the others kept");
	m.Keep(7, 100, false);
	m.ForgetAll();
	Check(m.Find(7, 100) == Answer::Unknown && m.Find(7, -5) == Answer::Unknown, "everything forgotten");
	m.Keep(7, 100, true);
	Check(m.Find(7, 100) == Answer::Yes, "and kept again after it");

	Section("A full bucket");
	Memo& f = *memo;
	f.ForgetAll();
	for (std::uint32_t kind = 0; kind < 3 * Memo::kWays; ++kind) {
		f.Keep(kind, 42, kind % 2 == 0);
	}
	unsigned known = 0;
	bool right = true;
	for (std::uint32_t kind = 0; kind < 3 * Memo::kWays; ++kind) {
		const Answer a = f.Find(kind, 42);
		known += a != Answer::Unknown ? 1u : 0u;
		right = right && (a == Answer::Unknown || (a == Answer::Yes) == (kind % 2 == 0));
	}
	Check(known == Memo::kWays && right, "as many kept as the bucket holds, none of them wrong");
	return Failures();
}
