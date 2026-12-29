#pragma once

#include <windows.h>
#include <d3d9.h>

#include "GrassTrim.h"

namespace obng::plugin::grass_alpha {

using Draw = engine::render::draw_shape_direct::DrawIndexedCall;
void Install(const char* iniPath, LogFn log);
void Summary();
// Only after GrassTrim has verified the geometry, program pair, alpha
// test and clipping state. Does not change the engine's draw record.
bool Submit(IDirect3DDevice9* device, IDirect3DVertexBuffer9* stream, const Draw& draw);

}  // namespace obng::plugin::grass_alpha
