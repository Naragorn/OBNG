#pragma once

#include "DdsFiles.h"
#include "ShadowTimeInfo.h"

#include <memory>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <set>

namespace obng::plugin {

// Only the worker touches the disk. Published tails are immutable for the
// session so the game can release the lock before assembling a texture.
class DdsCache {
public:
	DdsCache(mips::Path cache, mips::Path tool, LogFn log) : cache_(std::move(cache)), tool_(std::move(tool)), log_(log) {}
	void Scan(const mips::Path& textures);
	void ProcessRequests();
	mips::Bytes Prepared(mips::View source);
	unsigned Built() const { return built_; }

private:
	using Key = mips::Digest;
	using Bytes = mips::Bytes;
	using Path = mips::Path;

	void WarmStream();
	void Add(Key key, Bytes data, bool stream);
	void AddPacked(const Key& key, mips::View data, bool stream);
	void Flush();
	void MakeReady(const Key& key, Bytes tail);
	void ScanFolder(const Path& textures);
	Path Object(const Key& key, bool stream) const;

	const Path cache_, tool_;
	const LogFn log_;
	std::mutex mutex_;
	std::condition_variable pending_;
	std::map<Key, Bytes> ready_;
	std::deque<std::pair<Key, Bytes>> queue_;
	std::set<Key> requested_;
	std::size_t queued_ = 0;

	// Worker only.
	std::set<Key> examined_;
	std::unique_ptr<mips::Batch> batch_;
	std::vector<std::pair<Key, bool>> staged_;
	std::size_t stagedBytes_ = 0, resident_ = 0;
	unsigned built_ = 0, reused_ = 0, failed_ = 0, skipped_ = 0, files_ = 0;
	bool converterFailed_ = false;
};

}  // namespace obng::plugin
