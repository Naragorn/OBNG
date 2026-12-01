#pragma once
// [Route] DrawInstancing's key words for the one pass (Lighting30Shader), read from the game: the shader
// property's maps and the specular fade. Render thread, inside DrawInstancing.cpp's SEH-guarded key read.
#include <cstdint>

namespace obng::plugin::draw_instancing {

constexpr std::uint32_t kPPLightingPropertyVtable = 0x00A91384;  // BSShaderPPLightingProperty
constexpr std::uint32_t kLighting30PropertyVtable = 0x00A9576C;  // Lighting30ShaderProperty (derived from it)

// The first texture of each of a PP lighting property's three arrays (diffuse +0xBC, normal +0xC0, third +0xC4:
// tes4decomp BSShaderProperty.h; the census read +0xBC, knowledge/culling-and-draw-setup.md) - the one pass binds
// its maps from there (0x007FF4A0) - hashed, never 0; 0 for another property class.
std::uint32_t PropertyTextures(std::uint32_t shaderProperty, std::uint32_t vtable);

// The one pass's specular fade for the geometry as [Probe] Lighting30SpecularFade writes it into ToggleADTS.w at
// the setup (its own logic: the camera's distance to the world bound against fSpecularLOD1 / 2), as the float's
// bits with the top bit set; 0 for a pass it does not fade. The camera is the setup's: the same within a pass list.
std::uint32_t SpecularFadeWord(std::uint32_t geometry, std::uint32_t pass);

}  // namespace obng::plugin::draw_instancing
