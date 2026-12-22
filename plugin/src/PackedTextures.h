#pragma once

#include "DdsFiles.h"
#include "ShadowTimeInfo.h"
#include "engine/io/DdsCompress.h"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>

namespace obng::plugin {

// [Route] CompressTextures: large uncompressed textures from a cache of DXT copies, each made once by texconv on a
// thread of its own and kept only when it is close to the original (engine/io/DdsCompress.h). A texture is seen when
// the game loads it; from the next load on its copy is used. The copies stay on the disk, not in memory.
class PackedTextures {
public:
	PackedTextures(mips::Path cache, mips::Path tool, LogFn log) : cache_(std::move(cache)), tool_(std::move(tool)), log_(log) {}
	void Work();                                 // the thread's whole life
	mips::Bytes Prepared(mips::View source);     // empty: the original
	void Refuse(mips::View source);              // Direct3D did not take the copy

private:
	using Key = engine::dds::Key;
	using Bytes = mips::Bytes;

	bool ReadIndex();
	void Make(const Key& key, const Bytes& source);
	mips::Path File(const Key& key, const wchar_t* kind) const;

	const mips::Path cache_, tool_;
	const LogFn log_;
	std::mutex mutex_;
	std::condition_variable pending_;
	std::set<Key> ready_, known_;  // known: ready, refused or waiting
	std::deque<std::pair<Key, Bytes>> queue_;
	std::size_t queued_ = 0;
	bool open_ = false;
};

}  // namespace obng::plugin
