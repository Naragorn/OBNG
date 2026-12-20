#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <string_view>
#include <unordered_map>

namespace obng::engine::shapes {
using Digest = std::array<std::uint8_t, 32>;
using Text = std::string_view;
constexpr unsigned MaxBytes = 8 * 1024 * 1024;
constexpr unsigned MaxIndex = 512 * 1024;

// This is only a prefilter. The stream still has to match the digest.
class Index {
public:
	bool Parse(Text data) {
		values_.clear();
		if (data.empty() || data.size() > MaxIndex) return false;
		while (!data.empty()) {
			auto end = data.find('\n');
			Text line = data.substr(0, end);
			if (line.ends_with('\r')) line.remove_suffix(1);
			if (!Add(line)) {
				values_.clear();
				return false;
			}
			if (end == Text::npos) break;
			data.remove_prefix(end + 1);
		}
		return true;
	}

	const Digest* Find(std::uint32_t offset, std::uint32_t size) const {
		auto it = values_.find(Key(offset, size));
		return it == values_.end() ? nullptr : &it->second;
	}

	std::size_t Size() const { return values_.size(); }

private:
	static std::uint64_t Key(std::uint32_t offset, std::uint32_t size) {
		return (static_cast<std::uint64_t>(offset) << 32) | size;
	}

	static bool Number(Text& line, std::uint32_t& value) {
		const auto end = line.data() + line.size();
		const auto [next, ec] = std::from_chars(line.data(), end, value);
		if (ec != std::errc{} || !value || next == end || *next != ' ') return false;
		line.remove_prefix(static_cast<std::size_t>(next - line.data()) + 1);
		return true;
	}

	bool Add(Text line) {
		std::uint32_t offset = 0, size = 0;
		Digest hash;
		if (!Number(line, offset) || !Number(line, size) || line.size() != 64 ||
		    size > MaxBytes || offset > 0xffffffffu - size) return false;
		for (auto& b : hash) {
			auto end = line.data() + 2;
			const auto [next, ec] = std::from_chars(line.data(), end, b, 16);
			if (ec != std::errc{} || next != end) return false;
			line.remove_prefix(2);
		}
		return values_.emplace(Key(offset, size), hash).second;
	}
	std::unordered_map<std::uint64_t, Digest> values_;
};

}  // namespace obng::engine::shapes
