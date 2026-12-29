#pragma once

// Ownership of one cached MMIO open. A refused fill must leave the game
// with its own file open at the beginning, even after a partial read.
// All optional per-handle allocations precede opening that file.
#include "SoundReadLogic.h"

namespace obng::engine::sound::file_cache {

struct Reader {
	std::shared_ptr<const Bytes> bytes;
	Cursor cursor;
	bool beside = false;
};

template<class Port>
std::uint32_t OpenCached(Port& p, std::shared_ptr<const Bytes> kept, bool compare) {
	const bool hit = kept != nullptr;
	std::unique_ptr<Reader> reader;
	std::shared_ptr<Bytes> payload;
	try {
		reader = std::make_unique<Reader>();
		if (!hit) payload = std::make_shared<Bytes>();
	} catch (const std::bad_alloc&) {
		reader.reset();
		p.NoMemory();
		return p.Open();
	}
	if (!hit || compare) {
		const auto opened = p.Open();
		if (opened != kAnswerOk) {
			p.OpenFailed(hit,opened);
			return opened;
		}
	}
	if (hit) {
		p.Hit();
		reader->bytes = std::move(kept);
	} else {
		const auto result = p.Read(*payload);
		bool stored = false;
		try {
			stored = p.Store(payload,result);
		} catch (const std::bad_alloc&) {
			p.NoMemory();
		}
		p.Close();
		if (!stored || compare) {
			// A refused fill can release up to a full file before the
			// engine retries. Retain the successful comparison payload.
			if (!stored) {
				payload.reset();
				reader.reset();
			}
			const auto reopened = p.Open();
			if (!stored || reopened != kAnswerOk) return reopened;
		}
		reader->bytes = std::move(payload);
	}
	reader->beside = compare;
	p.Publish(std::move(reader));
	return kAnswerOk;
}
}  // namespace obng::engine::sound::file_cache
