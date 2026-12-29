// File ownership on an MMIO cache miss and at each allocator boundary.
#include "Check.h"
#include "engine/sound/SoundOpenLogic.h"

#include <cstdlib>
#include <new>

namespace {
int failAfter = -1;
}

void* operator new(std::size_t n) {
	if (failAfter == 0) {
		failAfter = -1;
		throw std::bad_alloc();
	}
	if (failAfter > 0) --failAfter;
	if (void* p = std::malloc(n ? n : 1)) return p;
	throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace {
namespace fc = obng::engine::sound::file_cache;
using File = std::shared_ptr<const fc::Bytes>;
using H = std::uint32_t;

struct Port {
	int opens{}, closes{}, reads{}, stores{}, allocations{}, failures{}, hits{}, failOn{};
	bool live{}, consumed{}, failStore{}, bad{};
	fc::ReadResult read = fc::ReadResult::Complete;
	std::unique_ptr<fc::Reader> reader;
	File saved;

	H Open() {
		if (live || reader) bad = true;
		consumed = false;
		live = ++opens != failOn;
		return live ? fc::kAnswerOk : fc::kAnswerNotFound;
	}
	void Close() {
		if (!live || !consumed) bad = true;
		live = false;
		++closes;
	}
	void OpenFailed(bool, H code) {
		++failures;
		if (live || code != fc::kAnswerNotFound) bad = true;
	}
	void NoMemory() { ++allocations; }
	void Hit() { ++hits; }
	fc::ReadResult Read(fc::Bytes& dest) {
		if (!live) bad = true;
		++reads;
		consumed = true;
		dest = {3,2,1};
		return read;
	}
	bool Store(const File& file, fc::ReadResult result) {
		++stores;
		if (failStore) throw std::bad_alloc();
		if (result != fc::ReadResult::Complete) return false;
		saved = file;
		return true;
	}
	void Publish(std::unique_ptr<fc::Reader> f) {
		if (!f || !f->bytes || reader || f->beside != live || (live && consumed)) bad = true;
		reader = std::move(f);
	}
};

void Opens() {
	auto hit = std::make_shared<const fc::Bytes>(1,7);
	for (bool check : {false,true}) {
		Port a;
		Check(fc::OpenCached(a,hit,check) == 0 && !a.bad && a.reader && a.reader->bytes == hit &&
		      a.opens == int(check) && a.hits == 1 && !a.reads && !a.closes, "hit, optional original");
		Port b;
		Check(fc::OpenCached(b,nullptr,check) == 0 && !b.bad && b.reader && b.reader->bytes == b.saved &&
		      b.opens == 1+int(check) && b.reads == 1 && b.stores == 1 && b.closes == 1, "fill, optional reopen");
		for (auto read : {fc::ReadResult::NoMemory,fc::ReadResult::Invalid,fc::ReadResult::TooLarge}) {
			Port c;
			c.read = read;
			Check(fc::OpenCached(c,nullptr,check) == 0 && !c.bad && !c.reader && !c.saved && c.opens == 2 &&
			      c.closes == 1 && c.live && !c.consumed, "failed fill leaves one original at the start");
		}
		Port d;
		d.failOn = 1;
		Check(fc::OpenCached(d,nullptr,check) == fc::kAnswerNotFound && !d.bad && !d.reader &&
		      d.failures == 1 && !d.live && !d.reads, "open failure");
		Port e;
		e.failOn = 2;
		e.failStore = true;
		Check(fc::OpenCached(e,nullptr,check) == fc::kAnswerNotFound && !e.bad && !e.live && !e.reader &&
		      e.allocations == 1 && e.closes == 1, "report failed reopen after failed admission");
		Port f;
		f.failStore = true;
		Check(fc::OpenCached(f,nullptr,check) == 0 && !f.bad && f.live && !f.reader &&
		      !f.consumed && f.allocations == 1 && f.closes == 1, "recover when insertion throws");
	}
	Port g;
	g.failOn = 1;
	Check(fc::OpenCached(g,hit,true) == fc::kAnswerNotFound && !g.reader && !g.live &&
	      g.failures == 1 && !g.hits, "check preserves failed original open");
	Port h;
	h.failOn = 2;
	Check(fc::OpenCached(h,nullptr,true) == fc::kAnswerNotFound && h.saved && !h.reader &&
	      !h.live && h.closes == 1, "reopen fails after a complete cached read");
	for (int failure : {0,1}) {
		Port fault;
		failAfter = failure;
		const auto result = fc::OpenCached(fault,nullptr,true);
		failAfter = -1;
		Check(result == 0 && !fault.bad && fault.allocations == 1 && fault.live &&
		      fault.opens == 1 && !fault.reads && !fault.reader, "reader or payload allocation fails before I/O");
	}
}

bool TableFaults(bool prepare) {
	const std::string path(96,'a');
	auto file = std::make_shared<fc::Bytes>(35,91);
	file->reserve(140);
	int failures = 0;
	for (int index = 0; index != 10; ++index) {
		fc::Store store;
		failAfter = index;
		try {
			if (prepare) store.Prepare(path,file);
			else store.Keep(path,file);
		} catch (const std::bad_alloc&) {
			failAfter = -1;
			++failures;
			if (store.Files() || store.Total() || store.Reserved() || store.Refused(path)) return false;
			if (store.Keep(path,file) != fc::Kept::New || store.Find(path) != file) return false;
			continue;
		}
		failAfter = -1;
		return failures >= 2 && store.Files() == 1 && store.Total() == file->size() &&
		       store.Reserved() == file->capacity() && store.Find(path) == file;
	}
	return false;
}

void Advance() {
	const fc::Bytes data{0,7,8,2,1};
	fc::Cursor c{1};
	Check(fc::Advance(data,&c,UINT32_MAX,4) == fc::Answer{4,8} && c.position == 5,
	      "a huge request advances only the remaining bytes");
	Check(fc::Advance(data,&c,3,7) == fc::Answer{0,7} && c.position == 5, "no data past EOF");
	c.position = UINT32_MAX;
	Check(fc::Advance(data,&c,1,7) == fc::Answer{0,7} && c.position == UINT32_MAX, "seek past EOF");
	fc::Store none(5,32,0);
	Check(none.Keep("x",std::make_shared<fc::Bytes>(1)) == fc::Kept::TooLarge &&
	      !none.Files() && !none.Total(), "zero-slot cache keeps no file");
}
}  // namespace

int main() {
	Section("WAV ownership, allocation failure and bounded comparison");
	Opens();
	Check(TableFaults(true), "all failed preload allocations keep counters and retry intact");
	Check(TableFaults(false), "all failed fill allocations keep counters and retry intact");
	Advance();
	return Failures();
}
