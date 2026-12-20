// Read framed buffers on stdin so no archive filenames reach filesystem APIs.
#include "engine/io/DdsMipmaps.h"
#include "engine/io/NifCopy.h"

#include <cstdio>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main() {
#ifdef _WIN32
	_setmode(_fileno(stdin), _O_BINARY);
#endif
	using namespace obng::engine;
	std::uint32_t fields[3];
	nif::Bytes bytes;
	for (;;) {
		const auto n = std::fread(fields, 1, sizeof(fields), stdin);
		if (!n && std::feof(stdin)) return 0;
		if (n != sizeof(fields) || fields[0] > 1 || fields[1] > nif::MaxFile) return 1;
		bytes.resize(fields[1]);
		if (std::fread(bytes.data(), 1, bytes.size(), stdin) != bytes.size()) return 2;
		if (fields[0]) {
			auto layout = dds::Candidate(bytes, fields[2]);
			std::printf("{\"reason\":\"%s\",\"mipBytes\":%u}\n", layout.levels ? "eligible" : "pass", layout.tail);
		} else {
			auto s = nif::Inspect(bytes);
			std::size_t saved = 0;
			if (s.valid && (s.duplicates || s.unreferenced)) {
				try {
					auto copy = nif::BuildCopy(nif::SceneData(bytes));
					if (!copy.empty()) saved = bytes.size() - copy.size();
				} catch (nif::Rejected) {
					std::puts("{\"reason\":\"error\",\"error\":\"verification failed\"}");
					if (std::fflush(stdout)) return 3;
					continue;
				}
			}
			std::printf("{\"reason\":\"%s\",\"shapes\":%u,\"vertices\":%u,\"duplicates\":%u,\"unused\":%u,"
			            "\"drawCandidates\":%u,\"bare\":%u,\"bareTriangles\":%u,\"trees\":%u,\"protected\":%u,"
			            "\"compacted\":%u,\"bytesSaved\":%zu}\n",
			            s.reason, s.shapes, s.vertices, s.duplicates, s.unreferenced,
			            s.drawCandidates, s.bare, s.bareTriangles, s.trees, s.protectedShapes,
			            static_cast<unsigned>(saved > 0), saved);
		}
		if (std::fflush(stdout)) return 3;
	}
}
