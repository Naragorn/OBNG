// src/engine/io/DdsCompress.h: which textures may be compressed, and which results are turned down.
#include "engine/io/DdsCompress.h"

#include <cstdio>

using namespace obng::engine::dds;

namespace {
int g_failed = 0;
#define CHECK(x) \
	do { \
		if (!(x)) std::printf("FAILED line %d: %s\n", __LINE__, #x), ++g_failed; \
	} while (0)

Bytes Texture(unsigned w, unsigned h, unsigned bits, bool alpha, unsigned levels) {
	Bytes t(kHeader + ChainSize(bits / 8, w, h, levels), 255);
	std::memset(t.data(), 0, kHeader);
	Store(t, 0, 0x20534444), Store(t, 4, 124), Store(t, 8, 0x1007 | (levels > 1 ? 0x20000 : 0)), Store(t, 12, h), Store(t, 16, w), Store(t, 28, levels);
	Store(t, 76, 32), Store(t, 80, alpha ? 0x41 : 0x40), Store(t, 88, bits), Store(t, 92, 0xff0000), Store(t, 96, 0xff00), Store(t, 100, 0xff);
	if (alpha) Store(t, 104, 0xff000000U);
	Store(t, 108, 0x1000);
	return t;
}

Bytes Packed(const Plain& p) {
	const unsigned levels = Levels(p.width, p.height);
	Bytes t(kHeader + ChainSize(p.alpha ? 16 : 8, p.width, p.height, levels));
	Store(t, 0, 0x20534444), Store(t, 4, 124), Store(t, 8, 0xA1007), Store(t, 12, p.height), Store(t, 16, p.width), Store(t, 28, levels);
	Store(t, 76, 32), Store(t, 80, 4), Store(t, 84, p.alpha ? kDxt5 : kDxt1), Store(t, 108, 0x401008);
	return t;
}

void WhichOnes() {
	CHECK(PlainOf(Texture(256, 256, 32, true, 1)).bytes == 4);
	CHECK(PlainOf(Texture(512, 256, 32, false, 10)).levels == 10);
	CHECK(PlainOf(Texture(256, 256, 24, false, 9)).bytes == 3);
	CHECK(!PlainOf(Texture(128, 256, 32, true, 1)).bytes);
	CHECK(!PlainOf(Texture(256, 256, 32, true, 5)).bytes);
	auto t = Texture(256, 256, 32, true, 1);
	CHECK(!PlainOf(t).alpha);
	t[kHeader + 4 * 777 + 3] = 254;
	CHECK(PlainOf(t).alpha);
	auto longer = t;
	longer.push_back(0);
	CHECK(!PlainOf(longer).bytes);
	for (const unsigned at : {80U, 84U, 88U, 92U, 96U, 100U, 104U, 112U, 24U}) {
		auto other = t;
		Store(other, at, 7);
		CHECK(!PlainOf(other).bytes);
	}
	CHECK(!PlainOf(View(t).first(100)).bytes);
	CHECK(!PlainOf({}).bytes);
	CHECK(!PlainOf(Packed({256, 256, 1, 4, 2, 1, 0, false})).bytes);
}

void Keys() {
	auto t = Texture(256, 256, 32, true, 1);
	const auto k = KeyOf(t);
	CHECK(k == KeyOf(t));
	for (const std::size_t at : {std::size_t{0}, std::size_t{200}, t.size() - 1}) {
		auto other = t;
		other[at] ^= 1;
		const auto o = KeyOf(other);
		CHECK(o[0] != k[0] && o[1] != k[1]);
	}
	std::swap_ranges(t.begin() + 128, t.begin() + 136, t.begin() + 8000);
	t[8000] = 3;
	auto swapped = t;
	std::swap_ranges(swapped.begin() + 128, swapped.begin() + 136, swapped.begin() + 8000);
	CHECK(KeyOf(swapped) != KeyOf(t));
	CHECK(KeyOf(View(t).first(300)) != KeyOf(View(t).first(301)));
}

// Every pixel one colour: r 255 g 0 b 0 is exact in DXT.
void Fill(Bytes& t, unsigned bytes, unsigned r, unsigned g, unsigned b, unsigned a) {
	for (std::size_t i = kHeader; i + bytes <= t.size(); i += bytes) {
		t[i] = static_cast<std::uint8_t>(b), t[i + 1] = static_cast<std::uint8_t>(g), t[i + 2] = static_cast<std::uint8_t>(r);
		if (bytes == 4) t[i + 3] = static_cast<std::uint8_t>(a);
	}
}

void CloseEnough() {
	auto opaque = Texture(256, 256, 32, true, 1);
	Fill(opaque, 4, 255, 0, 0, 255);
	auto p = PlainOf(opaque);
	auto dxt1 = Packed(p);
	for (std::size_t i = kHeader; i < dxt1.size(); i += 8) dxt1[i + 1] = 0xF8;
	CHECK(LossOf(opaque, p, dxt1).colour == 99.0);
	CHECK(Close(opaque, p, dxt1));
	// red and blue the wrong way round
	auto wrong = dxt1;
	for (std::size_t i = kHeader; i < wrong.size(); i += 8) wrong[i] = 0x1F, wrong[i + 1] = 0;
	CHECK(!Close(opaque, p, wrong));
	// 4 of 255 everywhere is 36.1 dB in all channels, 5 is 34.2
	Fill(opaque, 4, 251, 4, 4, 255);
	CHECK(Close(opaque, p, dxt1));
	Fill(opaque, 4, 250, 5, 5, 255);
	CHECK(!Close(opaque, p, dxt1));

	auto clear = Texture(256, 256, 32, true, 1);
	Fill(clear, 4, 255, 0, 0, 128);
	p = PlainOf(clear);
	CHECK(p.alpha);
	CHECK(!Close(clear, p, dxt1));
	auto dxt5 = Packed(p);
	for (std::size_t i = kHeader; i < dxt5.size(); i += 16) dxt5[i] = 128, dxt5[i + 9] = 0xF8;
	CHECK(Close(clear, p, dxt5));
	for (std::size_t i = kHeader; i < dxt5.size(); i += 16) dxt5[i] = 120;
	CHECK(!Close(clear, p, dxt5));
	// what cannot be seen does not count
	Fill(clear, 4, 0, 255, 255, 0);
	for (std::size_t i = kHeader; i < dxt5.size(); i += 16) dxt5[i] = 0;
	CHECK(Close(clear, p, dxt5));
	for (const unsigned at : {0U, 12U, 16U, 28U, 80U, 84U, 112U}) {
		auto broken = dxt5;
		Store(broken, at, 7);
		CHECK(!Close(clear, p, broken));
	}
	dxt5.pop_back();
	CHECK(!Close(clear, p, dxt5));
	CHECK(!Close(clear, p, {}));
}

void Blocks() {
	const std::uint8_t half[8]{0x00, 0x00, 0xFF, 0xFF, 0xE4, 0, 0, 0};  // first end the smaller: three colours and clear
	std::uint8_t out[16][4];
	ReadColours(half, false, out);
	CHECK(out[1][0] == 255 && out[2][0] == 127 && out[3][3] == 0 && out[0][3] == 255);
	ReadColours(half, true, out);
	CHECK(out[2][0] == 85 && out[3][0] == 170 && out[3][3] == 255);
	const std::uint8_t alpha[8]{255, 0, 0x88, 0xC6, 0xFA, 0, 0, 0};  // the places 0 to 7 in turn
	ReadAlpha(alpha, out);
	CHECK(out[0][3] == 255 && out[1][3] == 0 && out[2][3] == 218 && out[7][3] == 36);
	const std::uint8_t six[8]{0, 255, 0x88, 0xC6, 0xFA, 0, 0, 0};
	ReadAlpha(six, out);
	CHECK(out[2][3] == 51 && out[5][3] == 204 && out[6][3] == 0 && out[7][3] == 255);
}
}  // namespace

int main() {
	WhichOnes();
	Keys();
	CloseEnough();
	Blocks();
	std::printf(g_failed ? "DdsCompressTest: %d failed\n" : "DdsCompressTest: passed\n", g_failed);
	return g_failed != 0;
}
