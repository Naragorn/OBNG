#pragma once
#include "engine/io/NifAssets.h"

#include <string>
#include <cstring>

namespace {
using namespace obng::engine::nif;

struct Fixture {
	Bytes bytes;
	void u8(unsigned x) { bytes.push_back(static_cast<unsigned char>(x)); }
	void u16(unsigned x) { u8(x); u8(x >> 8); }
	void u32(unsigned x) { u16(x); u16(x >> 16); }
	void text(std::string s) { u32(static_cast<unsigned>(s.size())); bytes.insert(bytes.end(), s.begin(), s.end()); }
	void net(std::string s) { text(s); u32(0); u32(~0u); }
	void av(std::string s, bool property, unsigned tangent = 0) {
		text(s); u32(tangent != 0); if (tangent) u32(tangent == 2 ? 7 : 6);
		u32(None); u16(14);
		for (int i = 0; i < 13; ++i) u32(i == 3 || i == 7 || i == 11 || i == 12 ? 0x3f800000 : 0);
		u32(property); if (property) u32(5);
		u32(~0u);
	}
	void shape(unsigned data, bool skinned, unsigned tangent = 0) {
		av("Stone", true, tangent);
		u32(data); u32(skinned ? 0 : ~0u); u8(0);
	}
	void mesh(bool seam, bool broken, bool strip = false) {
		u32(0); u16(4); u8(0); u8(0); u8(1);
		for (int i = 0; i < 4; ++i) {
			u32(i == 1 ? 0x3f800000 : 0); u32(i == 2 ? 0x3f800000 : 0); u32(0);
		}
		u16(1); u8(0);
		u32(0); u32(0); u32(0); u32(0x40000000);
		u8(0);
		for (int i = 0; i < 4; ++i) { u32(i == 3 && seam ? 0x3f800000 : 0); u32(0); }
		u16(0x4000); u32(~0u); u16(2);
		if (strip) {
			u16(1); u16(4); u8(1);
			for (unsigned i : {0u, 1u, 2u, 3u}) u16(i);
			return;
		}
		u32(6); u8(1);
		for (unsigned i : {0u, 1u, 2u, 2u, 1u, broken ? 4u : 3u}) u16(i);
		u16(0);
	}
};

Bytes Scene(bool seam = false, bool broken = false, bool skinned = false, unsigned tangent = 0, bool strip = false) {
	Fixture f;
	std::string signature = "Gamebryo File Format, Version 20.0.0.5\n";
	f.bytes.assign(signature.begin(), signature.end());
	f.u32(0x14000005); f.u8(1); f.u32(11); f.u32(tangent == 4 ? 8 : tangent ? 7 : 6); f.u32(11);
	for (int i = 0; i < 3; ++i) { f.u8(1); f.u8(0); }
	f.u16(tangent ? 5 : 4);
	for (auto type : {"NiNode", strip ? "NiTriStrips" : "NiTriShape", strip ? "NiTriStripsData" : "NiTriShapeData", "NiMaterialProperty"}) f.text(type);
	if (tangent) f.text("NiBinaryExtraData");
	for (unsigned i : {0, 1, 2, 1, 2, 3}) f.u16(i);
	if (tangent) f.u16(4);
	if (tangent == 4) f.u16(4);
	f.u32(0); f.av("Root", false); f.u32(2); f.u32(1); f.u32(3); f.u32(0);
	f.shape(2, skinned, tangent != 0); f.mesh(seam, broken, strip);
	f.shape(4, false, tangent == 4 ? 2 : tangent == 3); f.mesh(false, false, strip);
	f.net("Stone"); for (int i = 0; i < 14; ++i) f.u32(0x3f800000);
	for (int k = 0; k < (tangent == 4 ? 2 : tangent ? 1 : 0); ++k) {
		f.text(std::string(Tangent)); f.u32(96);
		for (unsigned i = 0; i < 24; ++i) f.u32(i == 21 && tangent == 2 ? 0x3f800000 : k);
	}
	f.u32(1); f.u32(0);
	return f.bytes;
}
}  // namespace
