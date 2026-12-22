// Real texconv, real files: every texture of a folder through PackedTextures twice, then once more from a new
// session. Usage: PackedTexturesWindowsTest <OBNG-texconv.exe> <folder of DDS copies> <empty cache folder>
#include "../src/PackedTextures.h"

#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace obng::plugin;
namespace dds = obng::engine::dds;

namespace {
void Log(const char* format, ...) {
	std::va_list args;
	va_start(args, format);
	std::vprintf(format, args);
	va_end(args);
	std::printf("\n");
}

PackedTextures* Start(const mips::Path& cache, const mips::Path& tool) {
	auto* packed = new PackedTextures(cache, tool, &Log);
	CloseHandle(CreateThread(nullptr, 0, [](void* p) -> DWORD { static_cast<PackedTextures*>(p)->Work(); return 0; }, packed, 0, nullptr));
	Sleep(500);
	return packed;
}

double Milliseconds(LARGE_INTEGER from) {
	LARGE_INTEGER now, rate;
	QueryPerformanceCounter(&now), QueryPerformanceFrequency(&rate);
	return 1000.0 * static_cast<double>(now.QuadPart - from.QuadPart) / static_cast<double>(rate.QuadPart);
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
	if (argc != 4) return 2;
	const mips::Path tool(argv[1]), folder(argv[2]), cache(argv[3]);
	auto* first = Start(cache, tool);
	unsigned eligible = 0, copies = 0, wrong = 0, lost = 0;
	double longest = 0, before = 0, after = 0;
	for (int session = 0; session < 2; ++session) {
		auto* const packed = session ? Start(cache, tool) : first;
		for (const auto& entry : std::filesystem::directory_iterator(folder)) {
			std::ifstream in(entry.path(), std::ios::binary);
			const mips::Bytes source((std::istreambuf_iterator<char>(in)), {});
			const auto plain = dds::PlainOf(source);
			if (!plain.bytes) continue;
			if (!session) {
				++eligible;
				if (!packed->Prepared(source).empty()) ++wrong;
				const auto start = GetTickCount64();
				mips::Bytes copy;
				while ((copy = packed->Prepared(source)).empty() && GetTickCount64() - start < 1500) Sleep(5);
				copies += !copy.empty();
				continue;
			}
			LARGE_INTEGER from;
			QueryPerformanceCounter(&from);
			const auto copy = packed->Prepared(source);
			if (copy.empty()) continue;
			longest = std::max(longest, Milliseconds(from));
			++lost;
			wrong += !dds::Close(source, plain, copy);
			before += static_cast<double>(source.size()) / 1e6, after += static_cast<double>(copy.size()) / 1e6;
		}
	}
	std::printf("RESULT %u eligible, %u copies, %u again in a new session, %u wrong, %.0f to %.0f MB, longest lookup and read %.1f ms\n", eligible,
	            copies, lost, wrong, before, after, longest);
	return !eligible || wrong || copies != lost;
}
