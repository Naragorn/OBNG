#pragma once

#include "engine/io/DdsMipmaps.h"

#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace obng::plugin::mips {

using namespace obng::engine::dds;
using Digest = std::array<std::uint8_t, 32>;
using Path = std::filesystem::path;

// SHA-256 via Windows CNG. The directory version also fixes the converter and flags.
std::optional<Digest> Hash(View first, View second = {});
std::string Hex(const Digest& digest);
bool MatchesFile(const Path& file, unsigned length, const char* sha256);
Bytes ReadSource(const Path& file);
Bytes ReadTail(const Path& file, const Digest& key, unsigned size);
bool Publish(const Path& file, const Path& scratch, const Digest& key, View tail);
// A whole texture under a quick check sum, and one written the same way; an empty one is a mark only.
Bytes ReadPacked(const Path& file);
bool PublishPacked(const Path& file, const Path& scratch, View packed);

class Batch {
public:
	Batch(const Path& cache, const Path& tool);
	Batch(const Batch&) = delete;
	Batch& operator=(const Batch&) = delete;
	~Batch();

	bool Stage(const Digest& key, View bytes) const;
	bool Run(const wchar_t* format = nullptr) const;  // null: the mipmaps only, the format kept
	Bytes Result(const Digest& key) const;
	Bytes Raw(const Digest& key) const;  // the converter's file as it is, unchecked
	const Path& Folder() const { return folder_; }

private:
	Path folder_, tool_;
};

}  // namespace obng::plugin::mips
