#include "PackedTextures.h"

#include <windows.h>
#include <cwchar>

namespace obng::plugin {
namespace {
namespace fs = std::filesystem;
using namespace mips;
using engine::dds::Key;

constexpr std::size_t kQueue = engine::dds::kMostPacked;  // one of the largest, or several smaller ones

Digest DigestOf(const Key& key) {
	Digest d{};
	std::memcpy(d.data(), key.data(), sizeof(key));
	return d;
}

bool Parse(const std::wstring& stem, Key& key) {
	unsigned long long a = 0, b = 0;
	if (stem.size() != 32 || std::swscanf(stem.c_str(), L"%16llx%16llx", &a, &b) != 2) return false;
	key = {a, b};
	return true;
}
}  // namespace

Path PackedTextures::File(const Key& key, const wchar_t* kind) const {
	wchar_t name[48];
	std::swprintf(name, std::size(name), L"%016llx%016llx%ls", static_cast<unsigned long long>(key[0]), static_cast<unsigned long long>(key[1]), kind);
	return cache_ / name;
}

bool PackedTextures::ReadIndex() {
	std::error_code ec;
	fs::create_directories(cache_, ec);
	std::set<Key> ready, known;
	fs::directory_iterator it(cache_, ec);
	while (!ec && it != fs::directory_iterator{}) {
		const auto& path = it->path();
		Key key{};
		const auto kind = path.extension();
		if ((kind == ".dxt" || kind == ".keep") && Parse(path.stem().wstring(), key)) {
			known.insert(key);
			if (kind == ".dxt") ready.insert(key);
		}
		it.increment(ec);
	}
	if (ec) return false;
	const auto copies = ready.size(), kept = known.size() - ready.size();
	{
		std::lock_guard lock(mutex_);
		ready_ = std::move(ready), known_ = std::move(known), open_ = true;
	}
	log_("CompressTextures: on, %zu copies ready, %zu textures keep their original", copies, kept);
	return true;
}

Bytes PackedTextures::Prepared(View source) {
	if (source.size() < kHeader + 256 * 256 * 3 || !engine::dds::PlainOf(source).bytes) return {};
	const auto key = engine::dds::KeyOf(source);
	{
		std::lock_guard lock(mutex_);
		if (!open_) return {};
		if (!ready_.contains(key)) {
			if (known_.contains(key) || queued_ + source.size() > kQueue) return {};
			known_.insert(key);
			queued_ += source.size();
			try {
				queue_.emplace_back(key, Bytes(source.begin(), source.end()));
			} catch (...) {
				queued_ -= source.size();
				known_.erase(key);
				return {};
			}
			pending_.notify_one();
			return {};
		}
	}
	return ReadPacked(File(key, L".dxt"));
}

void PackedTextures::Refuse(View source) {
	const auto key = engine::dds::KeyOf(source);
	std::lock_guard lock(mutex_);
	ready_.erase(key);
}

void PackedTextures::Make(const Key& key, const Bytes& source) {
	const auto plain = engine::dds::PlainOf(source);
	const auto digest = DigestOf(key);
	const Batch batch(cache_, tool_);
	if (!plain.bytes || batch.Folder().empty() || !batch.Stage(digest, source) || !batch.Run(plain.alpha ? L"BC3_UNORM" : L"BC1_UNORM")) {
		log_("CompressTextures: the converter did not run, %ux%u keeps its original for now", plain.width, plain.height);
		return;
	}
	const auto packed = batch.Raw(digest);
	const bool sound = engine::dds::Sound(plain, packed);
	const auto loss = sound ? engine::dds::LossOf(source, plain, packed) : engine::dds::Loss{};
	const bool close = sound && engine::dds::Small(loss);
	if (!PublishPacked(File(key, close ? L".dxt" : L".keep"), batch.Folder(), close ? View(packed) : View{})) return;
	log_("CompressTextures: %ux%u, %.1f to %.1f MB, colour %.1f dB, alpha %.1f dB: %s", plain.width, plain.height,
	     static_cast<double>(source.size()) / 1e6, static_cast<double>(packed.size()) / 1e6, loss.colour, loss.alpha, close ? "used from its next load on" : "keeps its original");
	if (!close) return;
	std::lock_guard lock(mutex_);
	ready_.insert(key);
}

void PackedTextures::Work() {
	if (!ReadIndex()) {
		log_("CompressTextures: no private cache, using originals");
		return;
	}
	for (;;) {
		std::pair<Key, Bytes> job;
		{
			std::unique_lock lock(mutex_);
			pending_.wait(lock, [&] { return !queue_.empty(); });
			job = std::move(queue_.front());
			queue_.pop_front();
		}
		Make(job.first, job.second);
		std::lock_guard lock(mutex_);
		queued_ -= job.second.size();
	}
}

}  // namespace obng::plugin
