#pragma once

#include <windows.h>
#include <d3d9.h>
#include "GrassTrim.h"
#include "engine/render/GrassCompactCacheLogic.h"

namespace obng::plugin::grass_compact {
using Draw = engine::render::draw_shape_direct::DrawIndexedCall;
namespace gt = engine::render::grass_trim;
extern bool enabled;
void Install(const char* iniPath, LogFn log);
void Summary();
using Decision = engine::render::grass_compact::Decision;
const Decision* Prepare(gt::Word triangles, gt::Shape mesh, const gt::Register* constants);
// Return true only if this call consumed the draw.
bool Submit(IDirect3DDevice9* device, const Draw& draw, gt::Shape shape, const gt::Register* constants,
            const Decision& decision);
}  // namespace obng::plugin::grass_compact
