#pragma once

#include "ShadowTimeInfo.h"
#include "engine/render/NiDX9Renderer_DrawShapeDirectLogic.h"

namespace obng::plugin::grass_trim {
extern bool enabled;
void Install(const char* iniPath, LogFn log);
void Summary();
void Adjust(engine::render::draw_shape_direct::DrawIndexedCall& draw, UInt32 data);
}  // namespace obng::plugin::grass_trim
