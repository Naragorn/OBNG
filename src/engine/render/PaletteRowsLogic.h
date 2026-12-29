#pragma once

// The three-register palettized loop of 0x007655F0. The renderer owns the
// output. Its stamp, allocation, root transform and render state stay outside.
#include "engine/scene/SceneUpdateLogic.h"
#include <cstdint>
#include <emmintrin.h>

namespace obng::engine::render::palette {
using Handle = std::uint32_t;
using Transform = scene::scene_update::Transform;
struct Origin { float xyz[3]; };
struct Matrix { float row[3][4]; };
static_assert(sizeof(Origin) == 12 && sizeof(Matrix) == 48);

inline bool Supported(std::uint32_t registers, bool separate, std::uint16_t x87, std::uint32_t mxcsr) {
	// Masked exceptions, x87 single precision, nearest rounding, gradual
	// underflow. The scalar original owns every other FP environment.
	return registers == 3 && separate && (x87 & 0x1f3fu) == 0x003fu && (mxcsr & 0xffc0u) == 0x1f80u;
}

inline __m128 Append(const float* xyz, float w) {
	const auto zw = _mm_unpacklo_ps(_mm_load_ss(xyz+2), _mm_set_ss(w));
	return _mm_movelh_ps(_mm_unpacklo_ps(_mm_load_ss(xyz), _mm_load_ss(xyz+1)), zw);
}

inline __m128 Row(const float* world, float position, float origin, __m128 scale,
                  __m128 x, __m128 y, __m128 z) {
	// Lanes 0..2 multiply the bind rotation, lane 3 the local position.
	// 0x007100A0 and 0x007101F0 round the first two products and their
	// sum before adding the third. No fused multiply-add. The zero signs
	// leave even a negative zero in the three rotation lanes unchanged.
	const auto xy = _mm_add_ps(_mm_mul_ps(_mm_set1_ps(world[0]),x), _mm_mul_ps(_mm_set1_ps(world[1]),y));
	const auto dot = _mm_add_ps(xy, _mm_mul_ps(_mm_set1_ps(world[2]),z));
	const auto shifted = _mm_add_ps(_mm_mul_ps(dot,scale), _mm_set_ps(position,-0.f,-0.f,-0.f));
	return _mm_sub_ps(shifted, _mm_set_ps(origin,0.f,0.f,0.f));
}

inline __m128 Pack(const Transform& world, const Transform& bind, const Origin& origin, Matrix& out) {
	const auto x = Append(bind.rot, bind.pos[0]);
	const auto y = Append(bind.rot+3, bind.pos[1]);
	const auto z = Append(bind.rot+6, bind.pos[2]);
	const float combined = world.scale * bind.scale;
	const auto scale = _mm_set_ps(world.scale,combined,combined,combined);
	const auto a = Row(world.rot, world.pos[0], origin.xyz[0], scale,x,y,z);
	const auto b = Row(world.rot+3, world.pos[1], origin.xyz[1], scale,x,y,z);
	const auto c = Row(world.rot+6, world.pos[2], origin.xyz[2], scale,x,y,z);
	_mm_storeu_ps(out.row[0],a);
	_mm_storeu_ps(out.row[1],b);
	_mm_storeu_ps(out.row[2],c);
	// A non-finite element propagates to the sum. Overflow here also
	// conservatively sends the entire palette back to the original.
	return _mm_add_ps(_mm_add_ps(a,b),c);
}

enum class Result { Passed, Unsupported, Exceptional, Mismatch };

// Shadow never writes the output. On Exceptional in route mode the caller
// repeats the original loop over the same read-only sources. The port must
// reject any overlap before the first store.
template<bool Shadow, class Port>
inline Result Build(const Port& port, std::uint32_t count, const Origin& origin, std::uint16_t x87) {
	const auto old = _mm_getcsr();
	if (!Supported(port.Registers(), port.Separate(), x87, old) || !count || !port.Valid(count))
		return Result::Unsupported;
	constexpr unsigned faults = 0x1f;  // all exceptions except ordinary precision loss
	if (old & faults) _mm_setcsr(old & ~faults);
	auto sum = _mm_setzero_ps();
	bool equal = true;
	for (std::uint32_t i = 0; i != count; ++i) {
		if constexpr (Shadow) {
			Matrix copy;
			sum = _mm_add_ps(sum, Pack(port.World(i), port.Bind(i), origin, copy));
			if (std::memcmp(&copy, &port.Output(i), sizeof(Matrix)) != 0) equal = false;
		} else {
			sum = _mm_add_ps(sum, Pack(port.World(i), port.Bind(i), origin, port.Output(i)));
		}
	}
	// Integer classification cannot set invalid on a quiet NaN even if
	// the compiler schedules this check after restoring MXCSR.
	const auto exponent = _mm_set1_epi32(0x7f800000);
	const auto special = _mm_cmpeq_epi32(_mm_and_si128(_mm_castps_si128(sum),exponent),exponent);
	const auto now = _mm_getcsr();
	if (old != now) _mm_setcsr(old);
	if ((now & faults) || _mm_movemask_epi8(special) != 0) return Result::Exceptional;
	return equal ? Result::Passed : Result::Mismatch;
}
}  // namespace obng::engine::render::palette
