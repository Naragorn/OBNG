#include "DdsCache.h"

#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cwchar>

namespace obng::plugin {

namespace {
namespace fs = std::filesystem;
using namespace mips;
constexpr std::size_t kMiB = 1024 * 1024;
constexpr std::size_t kResident = 64 * kMiB;
constexpr std::size_t kQueue = 16 * kMiB + kHeader;
constexpr std::size_t kBatch = 32 * kMiB;

bool ParseKey(const std::wstring& stem, Digest& result) {
	if (stem.size() != 64) return false;
	const wchar_t digits[] = L"0123456789abcdef";
	for (unsigned i = 0; i < result.size(); ++i) {
		const auto hi = std::wcschr(digits, stem[2 * i]);
		const auto lo = std::wcschr(digits, stem[2 * i + 1]);
		if (!hi || !lo) return false;
		result[i] = static_cast<std::uint8_t>((hi - digits) * 16 + (lo - digits));
	}
	return true;
}
}  // namespace

mips::Bytes DdsCache::Prepared(mips::View source) {
	if (!Candidate(source, source.size()).levels) return {};
	const auto key = Hash(source);
	if (!key) return {};
	const Bytes* tail = nullptr;
	{
		std::lock_guard lock(mutex_);
		const auto it = ready_.find(*key);
		if (it != ready_.end()) tail = &it->second;
		else {
			if (source.size() > kQueue - queued_ || requested_.size() >= 4096 || !requested_.insert(*key).second) return {};
			queued_ += source.size();
		}
	}
	if (tail) return AppendMipmaps(source, *tail);
	// Reserve a slot under the lock, copy large sources outside it.
	try {
		Bytes bytes(source.begin(), source.end());
		std::lock_guard lock(mutex_);
		queue_.emplace_back(*key, std::move(bytes));
	} catch (...) {
		std::lock_guard lock(mutex_);
		queued_ -= source.size();
		requested_.erase(*key);
		throw;
	}
	pending_.notify_one();
	return {};
}

DdsCache::Path DdsCache::Object(const Key& key, bool stream) const {
	return (stream ? cache_ / "stream" : cache_) / (Hex(key) + ".mips");
}

void DdsCache::MakeReady(const Key& key, Bytes tail) {
	if (tail.empty() || tail.size() > kResident - resident_) {
		++skipped_;
		return;
	}
	const auto size = tail.size();
	std::lock_guard lock(mutex_);
	if (ready_.try_emplace(key, std::move(tail)).second) resident_ += size;
}

void DdsCache::Flush() {
	if (staged_.empty()) return;
	if (!batch_->Run()) {
		log_("AssetOptimizer: failed to verify or run x64 texconv, retaining original textures. Check OBNG-texconv.exe and the x64 VC runtime");
		converterFailed_ = true;
		failed_ += static_cast<unsigned>(staged_.size());
	} else {
		for (const auto& [key, stream] : staged_) {
			auto tail = batch_->Result(key);
			if (tail.empty() || !Publish(Object(key, stream), batch_->Folder(), key, tail)) {
				++failed_;
				continue;
			}
			++built_;
			MakeReady(key, std::move(tail));
		}
	}
	staged_.clear();
	stagedBytes_ = 0;
	batch_.reset();
}

// Made here, without texconv. Kept on disk too, so that an archive's texture
// has its mipmaps at its first load of the next session (WarmStream).
void DdsCache::AddPacked(const Key& key, mips::View data, bool stream) {
	auto tail = BoxTail(data);
	const Batch scratch(cache_, tool_);
	if (tail.empty() || scratch.Folder().empty() || !Publish(Object(key, stream), scratch.Folder(), key, tail)) {
		++failed_;
		return;
	}
	++built_;
	MakeReady(key, std::move(tail));
}

void DdsCache::Add(Key key, Bytes data, bool stream) {
	if (!examined_.insert(key).second) return;
	const auto size = Candidate(data, data.size()).tail;
	auto previous = ReadTail(Object(key, stream), key, size);
	if (previous.empty()) previous = ReadTail(Object(key, !stream), key, size);
	if (!previous.empty()) {
		++reused_;
		MakeReady(key, std::move(previous));
		return;
	}
	if (PackedSize(data)) {
		AddPacked(key, data, stream);
		return;
	}
	if (staged_.size() >= 32 || stagedBytes_ + data.size() > kBatch) Flush();
	if (converterFailed_ || size > kResident - resident_) {
		++skipped_;
		return;
	}
	if (!batch_) batch_ = std::make_unique<Batch>(cache_, tool_);
	if (!batch_->Stage(key, data)) {
		++failed_;
		return;
	}
	staged_.emplace_back(key, stream);
	stagedBytes_ += data.size();
}

// The D3DX call sees the actual winner, including archive and virtual files.
// Only that small set needs prewarming without a loose filename.
void DdsCache::WarmStream() {
	std::error_code ec;
	fs::directory_iterator it(cache_ / "stream", ec);
	while (!ec && it != fs::directory_iterator{} && resident_ < kResident) {
		const auto& path = it->path();
		Key key{};
		if (path.extension() == ".mips" && ParseKey(path.stem().wstring(), key) && !examined_.contains(key)) {
			auto tail = ReadTail(path, key, 0);
			if (!tail.empty()) {
				MakeReady(key, std::move(tail));
				examined_.insert(key);
			}
		}
		it.increment(ec);
	}
}

void DdsCache::ScanFolder(const Path& textures) {
	std::error_code ec;
	fs::recursive_directory_iterator it(textures, fs::directory_options::skip_permission_denied, ec);
	while (!ec && it != fs::recursive_directory_iterator{}) {
		const auto& path = it->path();
		if (it.depth() >= 64) it.disable_recursion_pending();
		if (_wcsicmp(path.extension().c_str(), L".dds") == 0) {
			++files_;
			auto bytes = ReadSource(path);
			if (!bytes.empty()) {
				const auto key = Hash(bytes);
				if (key) Add(*key, std::move(bytes), false);
				else ++failed_;
			}
		}
		it.increment(ec);
	}
	if (ec) log_("AssetOptimizer: texture enumeration stopped with error %d, original textures remain available", ec.value());
}

void DdsCache::Scan(const Path& textures) {
	std::error_code ec;
	fs::create_directories(cache_ / "stream", ec);
	if (ec) {
		log_("AssetOptimizer: cannot create the private cache, error %d", ec.value());
		converterFailed_ = true;
		return;
	}
	ScanFolder(textures);
	Flush();
	const auto loose = examined_.size();
	WarmStream();
	log_("AssetOptimizer: startup checked %u DDS files, %zu unique eligible, built %u, reused %u, failed %u, skipped %u, "
	     "%zu additional stream entries, %zu bytes of mipmaps",
	     files_, loose, built_, reused_, failed_, skipped_, examined_.size() - loose, resident_);
}

void DdsCache::ProcessRequests() {
	for (;;) {
		std::deque<std::pair<Key, Bytes>> jobs;
		{
			std::unique_lock lock(mutex_);
			pending_.wait(lock, [&] { return !queue_.empty(); });
			pending_.wait_for(lock, std::chrono::milliseconds(200), [&] { return queue_.size() >= 32 || queued_ >= kQueue; });
			jobs.swap(queue_);
			for (const auto& job : jobs) queued_ -= job.second.size();
		}
		const auto previous = built_;
		for (auto& [key, bytes] : jobs) Add(key, std::move(bytes), true);
		Flush();
		if (built_ > previous) log_("AssetOptimizer: built %u additional texture tails from resolved game data", built_ - previous);
	}
}

}  // namespace obng::plugin
