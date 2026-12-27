#pragma once
// What the plugin's body join (plugin/src/BodyJoin.cpp) has to remember; the join itself is
// src/engine/io/NifJoin.h. A creature's record names a folder and a list of part files. Each such
// list is one look. Its joined model lives in the game's own model map under a name no file has,
// and the game's loader makes it like any other model, after the parts it is made of.
//
// No engine types, no locks: the caller holds one.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace obng::engine::loading::bodyjoin {

using Bytes = std::vector<std::uint8_t>;
using Kept = std::shared_ptr<const Bytes>;

constexpr std::string_view Folder = "obng\\joined\\";

// The same file however it is written: small letters, backslashes, without "Data\" and "Meshes\".
inline std::string Normal(std::string_view path) {
	std::string p(path);
	for (auto& c : p) {
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
		if (c == '/') c = '\\';
	}
	for (std::string_view front : {"data\\", "meshes\\"})
		if (p.starts_with(front)) p.erase(0, front.size());
	return p;
}

inline std::string NameFor(const std::string& key) {
	std::uint64_t hash = 14695981039346656037ull;
	for (unsigned char c : key) hash = (hash ^ c) * 1099511628211ull;
	char name[48];
	std::snprintf(name, sizeof(name), "%s%016llx.nif", Folder.data(), static_cast<unsigned long long>(hash));
	return name;
}

enum class State { Wanted, Ready, Refused };

struct Look {
	std::string name;                // the joined model's, normal
	std::vector<std::string> parts;  // normal, in the record's order
	State state = State::Wanted;
	std::vector<bool> covered;       // once Ready: the parts the joined model stands for
};

struct Limits {
	std::size_t bytes = 16 * 1024 * 1024;  // part files kept for looks to come
	std::size_t looks = 256;
};

class Looks {
public:
	explicit Looks(Limits limits = {}) : limits_(limits) {}

	// The look of a record, made on the first question. Null when it cannot be joined at all.
	Look* Ask(std::string_view folder, const std::vector<std::string_view>& files) {
		if (files.size() < 2 || files.size() > 64) return nullptr;
		std::vector<std::string> parts;
		std::string key;
		for (auto file : files) {
			parts.push_back(Normal(std::string(folder) + std::string(file)));
			key += parts.back() + '|';
		}
		const auto name = NameFor(key);
		if (const auto known = looks_.find(name); known != looks_.end())
			return known->second->parts == parts ? known->second.get() : nullptr;  // two lists, one hash
		if (looks_.size() >= limits_.looks) return nullptr;
		if (std::set<std::string>(parts.begin(), parts.end()).size() != parts.size()) return nullptr;
		for (const auto& p : parts) wanted_.insert(p);
		auto look = std::make_unique<Look>();
		look->name = name;
		look->parts = std::move(parts);
		return looks_.emplace(name, std::move(look)).first->second.get();
	}

	Look* Named(std::string_view path) {
		const auto known = looks_.find(Normal(path));
		return known == looks_.end() ? nullptr : known->second.get();
	}

	bool Wants(std::string_view path) const { return wanted_.contains(Normal(path)); }

	// The newest stay. A file read again replaces what was kept of it.
	void Keep(std::string_view path, Bytes bytes) {
		if (bytes.size() > limits_.bytes) return;
		auto name = Normal(path);
		Drop(name);
		size_ += bytes.size();
		files_.push_back({name, std::make_shared<const Bytes>(std::move(bytes))});
		at_[std::move(name)] = std::prev(files_.end());
		while (size_ > limits_.bytes) Drop(std::string(files_.front().first));
	}

	// Every part's bytes, or nothing when one is missing.
	std::vector<Kept> Parts(const Look& look) const {
		std::vector<Kept> out;
		for (const auto& part : look.parts) {
			const auto file = at_.find(part);
			if (file == at_.end()) return {};
			out.push_back(file->second->second);
		}
		return out;
	}

	std::size_t KeptBytes() const { return size_; }
	std::size_t Count() const { return looks_.size(); }

private:
	void Drop(const std::string& name) {
		const auto file = at_.find(name);
		if (file == at_.end()) return;
		size_ -= file->second->second->size();
		files_.erase(file->second);
		at_.erase(file);
	}

	Limits limits_;
	std::unordered_map<std::string, std::unique_ptr<Look>> looks_;
	std::set<std::string> wanted_;
	std::list<std::pair<std::string, Kept>> files_;
	std::unordered_map<std::string, std::list<std::pair<std::string, Kept>>::iterator> at_;
	std::size_t size_ = 0;
};

enum class Hand { Original, Joined, Nothing };

// One creature being put together: the game asks for part after part, in the order of the list.
// Whether it gets the joined model is settled at its first part: one that gets ready on the loader's
// thread while parts are given out would otherwise come on top of them.
class Walk {
public:
	void Begin(const Look* look) {
		*this = {};
		look_ = look;
		ready_ = look && look->state == State::Ready;
	}

	// What the game gets for this part. Joined: fetch the model, and say so with Failed() when it is
	// not there - this creature then keeps its parts.
	Hand Next(std::string_view path) {
		const auto i = at_++;
		if (!look_ || i >= look_->parts.size() || look_->parts[i] != Normal(path)) {
			if (!given_) look_ = nullptr;
			return Hand::Original;
		}
		if (!ready_ || !look_->covered[i]) return Hand::Original;
		if (given_) return Hand::Nothing;
		given_ = true;
		return Hand::Joined;
	}
	void Failed() { given_ = ready_ = false; }

	// Behind the last part, all of them the look's, and the creature kept them: worth asking for the
	// model, the next creature of this look finds it.
	bool Without() const { return look_ && at_ == look_->parts.size() && !given_; }
	const Look* Of() const { return look_; }

private:
	const Look* look_ = nullptr;
	std::size_t at_ = 0;
	bool ready_ = false, given_ = false;
};

// Which reference holds the joined model how often. The game gives a creature's parts back by the
// names in its record, so what it holds beside them has to be given back here.
class Holders {
public:
	using Held = std::map<std::string, unsigned>;
	void Take(std::uint32_t reference, const std::string& model) { ++held_[reference][model]; }
	Held Release(std::uint32_t reference) {
		const auto it = held_.find(reference);
		if (it == held_.end()) return {};
		auto out = std::move(it->second);
		held_.erase(it);
		return out;
	}
	std::size_t Count() const { return held_.size(); }

private:
	std::unordered_map<std::uint32_t, Held> held_;
};
}  // namespace obng::engine::loading::bodyjoin
