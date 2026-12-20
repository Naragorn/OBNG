// An isolated directory and the actual x64 converter. Build with OBNG_DDS_TESTS.
#include "DdsCache.h"
#include "Check.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>

using namespace obng::engine::dds;
using obng::plugin::DdsCache;
namespace fs = std::filesystem;
namespace {
Bytes Source(unsigned seed) {
	Bytes bytes(kHeader + 64 * 64 * 4);
	Store(bytes, 0, 0x20534444);
	Store(bytes, 4, 124);
	Store(bytes, 8, 0x100f);
	Store(bytes, 12, 64);
	Store(bytes, 16, 64);
	Store(bytes, 20, 256);
	Store(bytes, 28, 1);
	Store(bytes, 76, 32);
	Store(bytes, 80, 0x41);
	Store(bytes, 88, 32);
	Store(bytes, 92, 0xff0000);
	Store(bytes, 96, 0xff00);
	Store(bytes, 100, 0xff);
	Store(bytes, 104, 0xff000000);
	Store(bytes, 108, 0x1000);
	for (unsigned i = kHeader; i < bytes.size(); ++i) bytes[i] = static_cast<std::uint8_t>(seed + i * 7);
	return bytes;
}

void Save(const fs::path& path, View bytes) {
	std::ofstream out(path, std::ios::binary);
	out.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
	Check(out.good(), "test input written");
}

Bytes Read(const fs::path& path) {
	std::ifstream in(path, std::ios::binary);
	return Bytes(std::istreambuf_iterator<char>(in), {});
}

void Log(const char* fmt, ...) {
	va_list args;
	va_start(args, fmt);
	std::vprintf(fmt, args);
	va_end(args);
	std::puts("");
}

void CheckLaunches(const fs::path& root, const fs::path& tool) {
	const auto data = root / "Data" / "Textures", cache = root / "cache";
	fs::create_directories(data / "space & name");
	const auto path = data / "space & name" / "test.DDS";
	const auto first = Source(17), changed = Source(19), added = Source(27);
	Save(path, first);
	const auto stamp = fs::last_write_time(path);
	DdsCache cold(cache, tool, Log);
	cold.Scan(data);
	auto fresh = cold.Prepared(first);
	Check(cold.Built() == 1 && !fresh.empty(), "cold launch ran the converter");
	Check(Read(path) == first && fs::last_write_time(path) == stamp, "original content and timestamp preserved");
	Check(cold.Prepared(changed).empty(), "a different winning source gets no stale data");
	DdsCache warm(cache, tool, Log);
	warm.Scan(data);
	Check(warm.Built() == 0 && !fresh.empty() && warm.Prepared(first) == fresh, "warm hits are byte exact");
	Save(path, changed);
	fs::last_write_time(path, stamp);
	Save(data / "added.dds", added);
	DdsCache next(cache, tool, Log);
	next.Scan(data);
	Check(next.Built() == 2 && !next.Prepared(changed).empty() && !next.Prepared(added).empty(), "new and same-time replacement");
	Check(Read(path) == changed && Read(data / "added.dds") == added, "mod keeps its own files");
	fs::remove(path);
	for (const auto& file : fs::directory_iterator(cache)) {
		if (file.path().extension() == ".mips") {
			auto bytes = Read(file.path());
			if (!bytes.empty()) {
				bytes.back() ^= 1;
				Save(file.path(), bytes);
			}
		}
	}
	DdsCache broken(cache, root / "absent.exe", Log);
	broken.Scan(data);
	Check(broken.Prepared(added).empty() && broken.Prepared(changed).empty(), "corrupt cache, deletion and missing tool fail open");
	DdsCache repair(cache, tool, Log);
	repair.Scan(data);
	Check(repair.Built() == 1 && repair.Prepared(added) == next.Prepared(added) && !fs::exists(path), "rebuild only remaining file");
	const auto name = obng::plugin::mips::Hex(*obng::plugin::mips::Hash(added)) + ".mips";
	fs::rename(cache / name, cache / "stream" / name);
	Save(data / "same.dds", added);
	DdsCache moved(cache, tool, Log);
	moved.Scan(data);
	Check(moved.Built() == 0 && moved.Prepared(added) == next.Prepared(added), "reuse a stream entry when a mod switches to loose files");
	fs::remove(data / "same.dds");
	fs::remove(data / "added.dds");
	DdsCache stream(cache, tool, Log);
	stream.Scan(data);
	Check(stream.Prepared(added) == next.Prepared(added) && stream.Prepared(first).empty(), "stream content matched only by exact bytes");
}

void CheckBatch(const fs::path& root, const fs::path& tool) {
	using namespace obng::plugin::mips;
	const auto good = Source(35);
	const Bytes bad(kHeader, 0);
	const auto key = *Hash(good), invalid = *Hash(bad);
	Batch batch(root, tool);
	Check(batch.Stage(key, good) && batch.Stage(invalid, bad), "mixed conversion staged");
	Check(batch.Run() && !batch.Result(key).empty() && batch.Result(invalid).empty(), "a rejected image does not disable good conversions");
	Save(root / "fake.exe", Bytes(969536, 0));
	Batch untrusted(root, root / "fake.exe");
	Check(untrusted.Stage(key, good) && !untrusted.Run(), "reject an altered converter of the expected length");
}

// Optional corpus of single-level DDS inputs, small enough for the resident limit.
void CheckCorpus(const fs::path& data, const fs::path& cache, const fs::path& tool) {
	using namespace obng::plugin::mips;
	DdsCache cold(cache, tool, Log);
	cold.Scan(data);
	DdsCache warm(cache, tool, Log);
	warm.Scan(data);
	std::set<Digest> unique;
	unsigned total = 0, matched = 0;
	for (const auto& file : fs::directory_iterator(data)) {
		if (file.path().extension() != ".dds") continue;
		++total;
		const auto source = Read(file.path());
		const auto hash = Hash(source);
		if (!hash) continue;
		unique.insert(*hash);
		const auto result = cold.Prepared(source);
		if (source.size() >= kHeader && result.size() > source.size() && result == warm.Prepared(source) &&
		    !ExtractTail(source, result).empty() && std::equal(source.begin() + kHeader, source.end(), result.begin() + kHeader)) ++matched;
		else std::printf("Rejected %s\n", file.path().filename().string().c_str());
	}
	std::printf("Corpus %u of %u, %zu unique\n", matched, total, unique.size());
	Check(total && total == matched && cold.Built() == unique.size() && warm.Built() == 0, "exact level zero and warm reuse for every file");
}
}  // namespace

int main(int argc, char** argv) {
	if (argc != 2 && argc != 3) return 2;
	const auto root = fs::temp_directory_path() / ("OBNG test " + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
	if (!fs::create_directory(root)) return 3;
	CheckLaunches(root, fs::absolute(argv[1]));
	CheckBatch(root, fs::absolute(argv[1]));
	if (argc == 3) CheckCorpus(argv[2], root / "corpus", fs::absolute(argv[1]));
	fs::remove_all(root);
	return Failures();
}
