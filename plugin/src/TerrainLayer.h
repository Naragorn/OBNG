#pragma once
#include "ShadowTimeInfo.h"
#include "engine/render/NiDX9Renderer_DrawTriStripsDirectLogic.h"

namespace obng::plugin::terrain_layer {
using Draw = engine::render::draw_tri_strips_direct::DrawIndexedCall;
extern bool enabled;
void Install(const char* iniPath, LogFn log);
void Summary();
bool Submit(const Draw& draw, UInt32 data);
}  // namespace obng::plugin::terrain_layer
