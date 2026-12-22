#include "DdsFiles.h"
#include "engine/io/DdsCompress.h"

#include <windows.h>
#include <bcrypt.h>
#include <atomic>
#include <cwchar>

namespace obng::plugin::mips {

namespace {
namespace fs = std::filesystem;

// Microsoft DirectXTex dec2026 x64 release. Never search PATH or execute a mod-supplied command line.
constexpr char kToolHash[] = "0b45ededa2cd2ef99e90bdbbc4c201ed96e1cf6497ce188c8a6aedca91f7fa3c";
constexpr unsigned kToolBytes = 969536;

class File {
public:
	explicit File(const Path& path) : handle(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
	                                                   OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr)) {}
	File(const File&) = delete;
	File& operator=(const File&) = delete;
	~File() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }

	unsigned Length() const {
		LARGE_INTEGER size{};
		if (handle == INVALID_HANDLE_VALUE || !GetFileSizeEx(handle, &size) || size.QuadPart > 32 * 1024 * 1024) return 0;
		return size.LowPart;
	}

	bool Read(std::uint8_t* out, unsigned count) const {
		DWORD got = 0;
		return ReadFile(handle, out, count, &got, nullptr) && got == count;
	}

private:
	HANDLE handle;
};

bool WriteNew(const Path& path, View first, View second = {}) {
	HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return false;
	DWORD done = 0;
	auto write = [&](View data) {
		return data.empty() || (WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &done, nullptr) && done == data.size());
	};
	const bool ok = write(first) && write(second);
	return CloseHandle(file) && ok;
}

BCRYPT_ALG_HANDLE Provider() {
	BCRYPT_ALG_HANDLE provider = nullptr;
	if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return nullptr;
	return provider;  // Process lifetime, shared by worker and texture creation threads.
}

bool Verified(const File& file, unsigned length, const char* expected) {
	if (!length || file.Length() != length) return false;
	Bytes bytes(length);
	if (!file.Read(bytes.data(), length)) return false;
	const auto hash = Hash(bytes);
	return hash && Hex(*hash) == expected;
}
}  // namespace

bool MatchesFile(const Path& file, unsigned length, const char* sha256) {
	return Verified(File(file), length, sha256);
}

std::optional<Digest> Hash(View first, View second) {
	static const auto provider = Provider();
	BCRYPT_HASH_HANDLE hash = nullptr;
	if (!provider || BCryptCreateHash(provider, &hash, nullptr, 0, nullptr, 0, 0) < 0) return {};
	auto add = [&](View bytes) {
		return bytes.empty() || BCryptHashData(hash, const_cast<PUCHAR>(bytes.data()), static_cast<ULONG>(bytes.size()), 0) >= 0;
	};
	Digest out{};
	const bool ok = add(first) && add(second) && BCryptFinishHash(hash, out.data(), static_cast<ULONG>(out.size()), 0) >= 0;
	BCryptDestroyHash(hash);
	if (!ok) return {};
	return out;
}

std::string Hex(const Digest& digest) {
	constexpr char digits[] = "0123456789abcdef";
	std::string name;
	name.reserve(64);
	for (auto byte : digest) {
		name.push_back(digits[byte >> 4]);
		name.push_back(digits[byte & 15]);
	}
	return name;
}

Bytes ReadSource(const Path& path) {
	File file(path);
	const unsigned length = file.Length();
	std::array<std::uint8_t, kHeader> header{};
	if (length < kHeader || !file.Read(header.data(), kHeader) || !Candidate(header, length).levels) return {};
	Bytes bytes(length);
	std::copy(header.begin(), header.end(), bytes.begin());
	if (!file.Read(bytes.data() + kHeader, length - kHeader)) return {};
	return bytes;
}

Bytes ReadTail(const Path& path, const Digest& key, unsigned size) {
	File file(path);
	Digest checksum{};
	const unsigned length = file.Length();
	if (length <= checksum.size() || length - checksum.size() > kMaxSource / 2 ||
	    (size && length != size + checksum.size()) || !file.Read(checksum.data(), static_cast<unsigned>(checksum.size()))) return {};
	Bytes tail(length - checksum.size());
	if (!file.Read(tail.data(), static_cast<unsigned>(tail.size())) || Hash(key, tail) != checksum) return {};
	return tail;
}

bool Publish(const Path& path, const Path& scratch, const Digest& key, View tail) {
	const auto check = Hash(key, tail);
	const Path temp = scratch / (Hex(key) + ".part");
	if (tail.empty() || !check || !WriteNew(temp, *check, tail)) return false;
	return MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}

Bytes ReadPacked(const Path& path) {
	File file(path);
	engine::dds::Key check{};
	const unsigned length = file.Length();
	if (length <= sizeof(check) + kHeader || !file.Read(reinterpret_cast<std::uint8_t*>(check.data()), sizeof(check))) return {};
	Bytes packed(length - sizeof(check));
	if (!file.Read(packed.data(), static_cast<unsigned>(packed.size())) || engine::dds::KeyOf(packed) != check) return {};
	return packed;
}

bool PublishPacked(const Path& path, const Path& scratch, View packed) {
	const auto check = engine::dds::KeyOf(packed);
	const Path temp = scratch / "packed.part";
	return WriteNew(temp, View(reinterpret_cast<const std::uint8_t*>(check.data()), sizeof(check)), packed) &&
	       MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}

Batch::Batch(const Path& cache, const Path& tool) : tool_(tool) {
	static std::atomic<unsigned> serial{0};
	const auto name = "work-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()) +
	                  "-" + std::to_string(serial.fetch_add(1));
	const auto temp = cache / name;
	std::error_code ec;
	if (!fs::create_directory(temp, ec)) return;
	if (fs::create_directory(temp / "out", ec)) folder_ = temp;
	else fs::remove(temp, ec);
}

Batch::~Batch() {
	std::error_code ec;
	if (!folder_.empty()) fs::remove_all(folder_, ec);
}

bool Batch::Stage(const Digest& key, View bytes) const {
	return !folder_.empty() && WriteNew(folder_ / (Hex(key) + ".dds"), bytes);
}

bool Batch::Run(const wchar_t* format) const {
	if (folder_.empty() || !tool_.is_absolute()) return false;
	File pinned(tool_);
	if (!Verified(pinned, kToolBytes, kToolHash)) return false;
	// Only controlled filenames in a fresh directory. The converter never sees Data or a source path.
	wchar_t args[128];
	std::swprintf(args, std::size(args), L"texconv.exe -nologo -dx9 -sepalpha -m 0 --single-proc -nogpu %ls%ls -o out *.dds", format ? L"-f " : L"", format ? format : L"");
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process{};
	if (!CreateProcessW(tool_.c_str(), args, nullptr, nullptr, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS,
	                    nullptr, folder_.c_str(), &startup, &process)) return false;
	CloseHandle(process.hThread);
	const DWORD waited = WaitForSingleObject(process.hProcess, 120000);
	if (waited == WAIT_TIMEOUT) {
		TerminateProcess(process.hProcess, ERROR_TIMEOUT);
		WaitForSingleObject(process.hProcess, 1000);
	}
	DWORD status = 0;
	// This release also exits with 1 for individual rejected inputs. Result
	// checks every output separately. Startup errors and timeouts stop the worker's conversions.
	const bool ok = waited == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &status) && status <= 1;
	CloseHandle(process.hProcess);
	return ok;
}

Bytes Batch::Result(const Digest& key) const {
	const auto name = Hex(key) + ".dds";
	const auto source = ReadSource(folder_ / name);
	if (source.empty() || Hash(source) != key) return {};
	File file(folder_ / "out" / name);
	const auto size = file.Length();
	if (size != source.size() + Candidate(source, source.size()).tail) return {};
	Bytes bytes(size);
	if (!file.Read(bytes.data(), size)) return {};
	return ExtractTail(source, bytes);
}

Bytes Batch::Raw(const Digest& key) const {
	File file(folder_ / "out" / (Hex(key) + ".dds"));
	Bytes bytes(file.Length());
	if (bytes.empty() || !file.Read(bytes.data(), static_cast<unsigned>(bytes.size()))) return {};
	return bytes;
}

}  // namespace obng::plugin::mips
