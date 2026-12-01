#include "DrawInstancingOnePass.h"

#include <cstring>

#include "DrawInstancingLogic.h"
#include "engine/render/Lighting30SpecularLogic.h"

namespace obng::plugin::draw_instancing {

namespace {

std::uint32_t Dword(std::uint32_t address) { return *reinterpret_cast<const volatile std::uint32_t*>(static_cast<std::uintptr_t>(address)); }
float Float(std::uint32_t address) { return *reinterpret_cast<const volatile float*>(static_cast<std::uintptr_t>(address)); }

constexpr std::uint32_t kTextureArrays[] = {0xBC, 0xC0, 0xC4};
constexpr std::uint32_t kBound = 0x20;  // NiAVObject: the world bound's centre and radius (Lighting30Specular.cpp)

}  // namespace

std::uint32_t PropertyTextures(std::uint32_t shaderProperty, std::uint32_t vtable) {
	if (vtable != kPPLightingPropertyVtable && vtable != kLighting30PropertyVtable) {
		return 0;
	}
	std::uint32_t words[3] = {};
	for (int i = 0; i < 3; ++i) {
		const std::uint32_t array = Dword(shaderProperty + kTextureArrays[i]);
		words[i] = array != 0 ? Dword(array) : 0;
	}
	return HashWords(words, 3) | 1u;
}

std::uint32_t SpecularFadeWord(std::uint32_t geometry, std::uint32_t pass) {
	namespace spec = obng::engine::render::lighting30_specular;
	if (!spec::FadesPass(pass)) {
		return 0;
	}
	const float camera[3] = {Float(spec::kCamera), Float(spec::kCamera + 4), Float(spec::kCamera + 8)};
	const float center[3] = {Float(geometry + kBound), Float(geometry + kBound + 4), Float(geometry + kBound + 8)};
	const float fade = spec::Fade(spec::DistanceToBound(camera, center, Float(geometry + kBound + spec::kBoundRadius)), Float(spec::kFadeNear),
	                              Float(spec::kFadeFar));
	std::uint32_t bits = 0;
	std::memcpy(&bits, &fade, sizeof(bits));
	return bits | 0x80000000u;
}

}  // namespace obng::plugin::draw_instancing
