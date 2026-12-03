// Every flow of the texture upload ahead's decisions (plugin/src/TextureUploadAheadLogic.h).

#include "Check.h"
#include "TextureUploadAheadLogic.h"

#include <string>

using namespace obng::plugin::texture_upload_ahead;

int main() {
	Section("ModeOf");
	{
		Check(ModeOf(0) == Mode::kOff && ModeOf(1) == Mode::kCount && ModeOf(2) == Mode::kOn, "0 off, 1 counting, 2 on");
		Check(ModeOf(3) == Mode::kOff && ModeOf(-1) == Mode::kOff, "anything else off");
	}

	Section("Noted: managed, and created by the thread that holds the renderer's lock");
	{
		Check(Noted(kPoolManaged, 77, 77), "managed under the creator's own lock: noted");
		Check(!Noted(0, 77, 77) && !Noted(2, 77, 77), "the default and system-memory pools: not");
		Check(!Noted(kPoolManaged, 0, 77), "the lock free: the creator is not the engine's guarded path");
		Check(!Noted(kPoolManaged, 78, 77), "the lock another thread's: not");
		Check(!Noted(kPoolManaged, 0, 0), "a free lock never matches thread 0");
	}

	Section("EstimatedBytes");
	{
		const std::uint32_t dxt1 = FourCc('D', 'X', 'T', '1');
		const std::uint32_t dxt5 = FourCc('D', 'X', 'T', '5');
		Check(dxt1 == 0x31545844u, "the four-character code as D3DFORMAT has it");
		Check(BitsPerPixel(dxt1) == 4 && BitsPerPixel(dxt5) == 8 && BitsPerPixel(FourCc('D', 'X', 'T', '3')) == 8, "the DXT formats");
		Check(BitsPerPixel(21) == 32 && BitsPerPixel(20) == 24 && BitsPerPixel(23) == 16 && BitsPerPixel(50) == 8 && BitsPerPixel(999) == 32, "the plain formats; unknown as 32");
		Check(EstimatedBytes(1024, 1024, 1, dxt1, false) == 524288, "a 1024 DXT1 top level: half a megabyte");
		Check(EstimatedBytes(1024, 1024, 0, dxt5, false) == 1048576 + 349525, "a full chain: a third more");
		Check(EstimatedBytes(1024, 1024, 11, dxt5, false) == 1048576 + 349525, "any level count but 1 is a chain");
		Check(EstimatedBytes(64, 64, 1, 21, true) == 6 * 64 * 64 * 4, "a cube: six faces");
		Check(EstimatedBytes(4096, 4096, 0, 21, true) == 6ull * (67108864ull + 22369621ull), "no 32-bit overflow");
	}

	Section("Queue: in order, full refuses");
	{
		static Queue q;
		Check(q.Size() == 0, "empty");
		Check(q.Push(Entry{1, 10, 100}) && q.Push(Entry{2, 11, 200}), "two noted");
		Check(q.Size() == 2 && q.Front().texture == 1, "the first created first");
		q.Pop();
		Check(q.Size() == 1 && q.Front().texture == 2 && q.Front().bytes == 200, "then the second");
		q.Pop();
		bool all = true;
		for (std::uint32_t i = 0; i < Queue::kCapacity; ++i) {
			all = q.Push(Entry{100 + i, 0, 1}) && all;
		}
		Check(all && q.Size() == Queue::kCapacity, "filled to capacity (wrapping the ring)");
		Check(!q.Push(Entry{9, 0, 1}), "full: refused");
		q.Pop();
		Check(q.Push(Entry{9, 0, 1}) && q.Front().texture == 101, "room again after a take");
	}

	Section("TakeNow: age, the first whatever its size, the rest within the budget");
	{
		const Budget b{1000, 2};
		Check(!TakeNow(Entry{1, 10, 10}, 11, b, 0, 0, false), "one step old: waits");
		Check(TakeNow(Entry{1, 10, 10}, 12, b, 0, 0, false), "two steps old: taken");
		Check(TakeNow(Entry{1, 10, 5000}, 12, b, 0, 0, false), "the step's first is taken though it is over the budget");
		Check(TakeNow(Entry{1, 10, 5000}, 12, b, 0, 0, true), "the first even when the time is said to be up");
		Check(TakeNow(Entry{1, 10, 400}, 12, b, 600, 1, false), "a later one that just fits");
		Check(!TakeNow(Entry{1, 10, 401}, 12, b, 600, 1, false), "a later one over the bytes left: not");
		Check(!TakeNow(Entry{1, 10, 1}, 12, b, 0, 1, true), "a later one after the time is up: not");
		Check(TakeNow(Entry{1, 0xFFFFFFFFu, 1}, 1, b, 0, 0, false), "the step counter's wrap keeps the age right");
	}

	Section("FormatSummary");
	{
		Counts c;
		c.steps = 450;
		c.created = 30;
		c.noted = 20;
		c.notedBytes = 10 << 20;
		c.preloaded = 18;
		c.preloadedBytes = 9 << 20;
		c.ticks = 6000;
		c.longestTicks = 1500;
		c.stepsWithWork = 5;
		c.lockBusy = 2;
		char line[600];
		FormatSummary(c, Mode::kOn, 2, 1000.0, line, sizeof(line));
		const std::string text(line);
		Check(text.find("(on) - 450 steps; textures created 30, noted 20 (10.0 MB), dropped 0; pre-loaded 18 (9.0 MB) in 5 steps, 6.00 ms in all, the longest step 1.50 ms") !=
		          std::string::npos,
		      "the counts and times");
		Check(text.find("2 steps found the renderer's lock held; 2 waiting") != std::string::npos, "the lock and the queue");
		FormatSummary(Counts{}, Mode::kCount, 0, 0.0, line, sizeof(line));
		Check(std::string(line).find("(counting only) - 0 steps") != std::string::npos, "empty, counting, no tick rate");
	}
	return Failures();
}
