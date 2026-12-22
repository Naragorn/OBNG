#include "Check.h"
#include "engine/io/DdsMipmaps.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

using namespace obng::engine::dds;

namespace {
Bytes Source(std::uint32_t format = kDxt1, unsigned width = 64, unsigned height = 64) {
	Bytes bytes(kHeader + width * height / (format == kDxt1 ? 2 : 1), 0);
	Store(bytes, 0, 0x20534444);
	Store(bytes, 4, 124);
	Store(bytes, 8, 0x81007);
	Store(bytes, 12, height);
	Store(bytes, 16, width);
	Store(bytes, 20, static_cast<unsigned>(bytes.size()) - kHeader);
	Store(bytes, 28, 1);
	Store(bytes, 76, 32);
	Store(bytes, 80, 4);
	Store(bytes, 84, format);
	Store(bytes, 108, 0x1000);
	return bytes;
}

void Layouts() {
	auto source = Source();
	auto layout = Candidate(source, source.size());
	Check(layout.levels == 7 && layout.tail == 696, "64 square BC1 including three one-block levels");
	source = Source(kDxt3, 128, 64);
	layout = Candidate(source, source.size());
	Check(layout.levels == 8 && layout.tail == 2768, "non-square BC2 ends in three single-block levels");
	Store(source, 20, 0);
	Check(Candidate(source, source.size()).levels == 8 && !Candidate(source, source.size() - 1).levels,
	      "legacy BC2 with an unset linear size still requires every block");
	source = Source(kDxt5);
	Check(Candidate(source, source.size()).tail == 1392, "BC3 chain");
	Store(source, 80, 0x41);
	Store(source, 84, 0);
	Store(source, 88, 32);
	Store(source, 92, 0xff0000);
	Store(source, 96, 0xff00);
	Store(source, 100, 0xff);
	Store(source, 104, 0xff000000);
	Store(source, 8, 0x100f);
	Store(source, 20, 256);
	source.resize(kHeader + 64 * 64 * 4);
	Check(Candidate(source, source.size()).tail == 5460, "BGRA chain");
	Store(source, 96, 0xff);
	Check(!Candidate(source, source.size()).levels, "unknown channel layout");
}

Bytes Packed(unsigned flags, unsigned bits, std::array<unsigned, 4> masks, unsigned width = 64, unsigned height = 64) {
	auto bytes = Source();
	bytes.assign(bytes.begin(), bytes.begin() + kHeader);
	bytes.resize(kHeader + width * height * bits / 8);
	Store(bytes, 8, 0x100f);
	Store(bytes, 12, height);
	Store(bytes, 16, width);
	Store(bytes, 20, width * bits / 8);
	Store(bytes, 80, flags);
	Store(bytes, 84, 0);
	Store(bytes, 88, bits);
	for (unsigned i = 0; i < 4; ++i) Store(bytes, 92 + 4 * i, masks[i]);
	return bytes;
}

void PackedFormats() {
	auto rgb = Packed(0x40, 24, {0xff0000, 0xff00, 0xff, 0}, 128, 64);
	Check(Candidate(rgb, rgb.size()).tail == (64 * 32 + 32 * 16 + 16 * 8 + 8 * 4 + 4 * 2 + 2 + 1) * 3, "24-bit chain");
	for (unsigned i = kHeader; i < rgb.size(); ++i) rgb[i] = static_cast<std::uint8_t>(10 + (i - kHeader) % 3);
	rgb[kHeader] = 14;  // Blue of the first pixel: (14 + 10 + 10 + 10 + 2) / 4 = 11.
	auto tail = BoxTail(rgb);
	Check(tail.size() == Candidate(rgb, rgb.size()).tail && tail[0] == 11 && tail[1] == 11 && tail[2] == 12, "24-bit mean");
	Check(tail[3] == 10 && tail[tail.size() - 3] == 10 && tail.back() == 12, "24-bit last level");
	Store(rgb, 20, 128 * 4);
	Check(!Candidate(rgb, rgb.size()).levels, "24-bit with padded rows");

	auto alpha = Packed(0x41, 16, {0x7c00, 0x3e0, 0x1f, 0x8000});
	for (unsigned i = kHeader; i < alpha.size(); i += 2) {
		const unsigned value = 0x8000 | 31U << 10 | 5U << 5;  // A full red must not carry into alpha.
		std::memcpy(alpha.data() + i, &value, 2);
	}
	tail = BoxTail(alpha);
	bool same = !tail.empty();
	for (unsigned i = 0; i < tail.size(); i += 2) same &= std::memcmp(tail.data() + i, alpha.data() + kHeader, 2) == 0;
	Check(same, "one colour stays itself in every level");
	Check(Candidate(AppendMipmaps(alpha, tail), alpha.size() + tail.size()).levels == 0, "finished chain is left alone");
	Check(BoxTail(Packed(0x40, 16, {0xf800, 0x7e0, 0x1f, 0})).size() == 2730, "565");
	Check(BoxTail(Packed(0x41, 16, {0xf00, 0xf0, 0xf, 0xf000})).size() == 2730, "4444");
	Check(BoxTail(Packed(0x40, 16, {0x1f, 0x7e0, 0xf800, 0})).empty() && BoxTail(Source()).empty(), "other formats");
}

void Refuse() {
	for (auto [offset, value] : std::vector<std::pair<unsigned, unsigned>>{
	         {0, 0}, {4, 0}, {8, 0}, {12, 0}, {16, 63}, {16, 65536}, {20, 17}, {24, 3}, {28, 2},
	         {76, 0}, {80, 0}, {84, 0x30315844}, {108, 0}, {112, 512}, {112, 0x200000}}) {
		auto bytes = Source();
		Store(bytes, offset, value);
		Check(!Candidate(bytes, bytes.size()).levels, "reject malformed, unsupported and already mipmapped inputs");
	}
	auto bytes = Source();
	Check(!Candidate(View(bytes).first(127), bytes.size()).levels, "short header");
	Check(!Candidate(bytes, bytes.size() - 1).levels && !Candidate(bytes, bytes.size() + 1).levels, "exact payload required");
	Check(!Candidate(Source(kDxt1, 32, 64), 1152).levels, "skip tiny texture");
	Store(bytes, 28, 0);
	Check(Candidate(bytes, bytes.size()).levels == 7, "zero also means a single source level");
}

void Merge() {
	auto original = Source();
	original.back() = 0x77;
	auto copy = original;
	auto layout = Candidate(original, original.size());
	Bytes tail(layout.tail, 0x5c);
	auto made = AppendMipmaps(original, tail);
	Check(made.size() == original.size() + tail.size(), "complete chain");
	Check(original == copy && std::equal(original.begin() + kHeader, original.end(), made.begin() + kHeader),
	      "source and full resolution level stay byte identical");
	Check(Load(made, 28) == 7 && (Load(made, 8) & 0x20000) && (Load(made, 108) & 0x401008) == 0x401008, "legacy flags");
	Check(!Candidate(made, made.size()).levels, "no second conversion");
	made[kHeader] = 123;
	Store(made, 24, 1);  // texconv uses depth one for a 2D image, without DDSD_DEPTH.
	Check(ExtractTail(original, made) == tail, "converter's top level is discarded");
	Store(made, 84, kDxt5);
	Check(ExtractTail(original, made).empty(), "reject changed encoding");
	Store(made, 84, kDxt1);
	Store(made, 28, 6);
	Check(ExtractTail(original, made).empty(), "reject incomplete chain");
	tail.pop_back();
	Check(AppendMipmaps(original, tail).empty(), "reject truncated cache object");
}

void Fallback() {
	int calls = 0;
	auto failed = [&](View data) { ++calls; return data.size() == 1 ? 0 : -1; };
	Bytes source(1), ready(2);
	Check(Upload(source, ready, failed) == 0 && calls == 2, "failed cached upload retries the exact source once");
	calls = 0;
	Check(Upload(source, {}, failed) == 0 && calls == 1, "cache miss sends the source once");
	calls = 0;
	Check(Upload(source, ready, [&](View data) { ++calls; return int(data.size()); }) == 2 && calls == 1, "hit bypasses original");
}
}  // namespace

int main() {
	Layouts();
	PackedFormats();
	Refuse();
	Merge();
	Fallback();
	return Failures();
}
