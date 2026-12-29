#pragma once

#include <cstring>

#include "GrassTrimLogic.h"

#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <emmintrin.h>
#endif

namespace obng::engine::render::grass_compact {
namespace gt = grass_trim;
using gt::Word;
using gt::Register;
static_assert(sizeof(Register) == 16);

// A selector can change only if every other shader input and every
// triangle corner is identical relative to the beginning of each group.
inline bool Repeated(const void* data, Word stride, Word bytes) {
    if (!data || (stride != 30 && stride != 40) || (bytes != 8 && bytes != 12 && bytes != 16)) return false;
    const auto step = stride * bytes;
    const auto* start = static_cast<const unsigned char*>(data);
    return !std::memcmp(start, start + step, step * (gt::kCapacity - 1));
}

// Requires the per-group range check in IndependentIndices.
inline bool SameIndices(const std::uint16_t* indices, gt::Shape shape) {
    if (!indices || !((shape.vertices == 30 && shape.triangles == 10) ||
                      (shape.vertices == 40 && shape.triangles == 20)))
        return false;
    const Word step = shape.triangles * 3;
    for (Word i = step; i < gt::kCapacity * step; ++i)
        if (indices[i] != indices[i - step] + shape.vertices) return false;
    return true;
}

// The shader's c2.xyz is (1,1,1) under Project's gate. GRASS2030
// words 303..319 use (1 + 0.01 * position.w), before rotation. Keep
// 0.001 additional scale plus Project's existing rounding and wind margins.
inline bool Hidden(const gt::Projection& v, const Register& p) {
    if (!(std::abs(p[0]) <= 1e6f && std::abs(p[1]) <= 1e6f &&
          std::abs(p[2]) <= 1e6f && std::abs(p[3]) <= 100)) return false;
    return v.Outside(p, v.extent * (1.001f + 0.01f * p[3]) + v.wind);
}

// Four independent selectors. Mask off invalid lanes even when another
// plane or the far fade would reject a malformed position.
inline Word HiddenFour(const gt::Projection& v, const Register* p) {
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
    auto splat = [](float x) { return _mm_set1_ps(x); };
    auto positive = [](__m128 x) { return _mm_andnot_ps(_mm_set1_ps(-0.0f), x); };
    auto x = _mm_loadu_ps(p[0]), y = _mm_loadu_ps(p[1]), z = _mm_loadu_ps(p[2]), s = _mm_loadu_ps(p[3]);
    _MM_TRANSPOSE4_PS(x, y, z, s);
    const auto valid = _mm_and_ps(
        _mm_and_ps(_mm_cmple_ps(positive(x), splat(1e6f)), _mm_cmple_ps(positive(y), splat(1e6f))),
        _mm_and_ps(_mm_cmple_ps(positive(z), splat(1e6f)), _mm_cmple_ps(positive(s), splat(100))));
    const auto scale = _mm_add_ps(splat(1.001f), _mm_mul_ps(s, splat(0.01f)));
    const auto radius = _mm_add_ps(_mm_mul_ps(scale, splat(v.extent)), splat(v.wind));
    __m128 centerXY[2], errorXY[2], w = _mm_setzero_ps(), lower = w;
    for (Word i = 0; i < 4; ++i) {
        const auto& r = v.rows[i];
        const auto xy = _mm_add_ps(_mm_mul_ps(x, splat(r[0])), _mm_mul_ps(y, splat(r[1])));
        const auto center = _mm_add_ps(_mm_add_ps(xy, _mm_mul_ps(z, splat(r[2]))), splat(r[3]));
        const auto error = _mm_add_ps(_mm_mul_ps(radius, splat(v.span[i])), splat(v.margin));
        if (i < 2) {
            centerXY[i] = positive(center);
            errorXY[i] = error;
        }
        const auto m = _mm_max_ps(_mm_sub_ps(positive(center), error), _mm_setzero_ps());
        lower = _mm_add_ps(lower, _mm_mul_ps(m, m));
        if (i == 3) w = _mm_add_ps(center, error);
    }
    const auto edge = _mm_or_ps(_mm_cmpgt_ps(centerXY[0], _mm_add_ps(w, errorXY[0])),
                                _mm_cmpgt_ps(centerXY[1], _mm_add_ps(w, errorXY[1])));
    const auto outside = _mm_or_ps(_mm_cmpgt_ps(lower, splat(v.farSquared)), _mm_cmplt_ps(w, _mm_setzero_ps()));
    const auto hidden = _mm_or_ps(edge, outside);
    return static_cast<Word>(_mm_movemask_ps(_mm_and_ps(hidden, valid)));
#else
    Word mask = 0;
    for (Word j = 0; j < 4; ++j) mask |= Word(Hidden(v, p[j])) << j;
    return mask;
#endif
}

// Enclose every translation in the same 16-unit clip-space cell.
// Only the interior rejection uses this wider bound. Keep the original
// projection for both endpoint trimming and the vertex shader.
inline gt::Projection Bounded(gt::Projection view, Register (&rows)[4]) {
    if (!view.rows) return {};
    std::memcpy(rows, view.rows, sizeof(rows));
    for (auto& row : rows)
        row[3] = 16.0f * std::floor(row[3] * 0.0625f + 0.5f);
    view.rows = rows;
    view.margin += 12; // half a cell plus rounding at the accepted coordinate limits
    return view;
}

struct Change {
    Word first;     // first overwritten selector, relative to c20
    Word shifted;   // number of registers to upload and restore
    Word removed;   // groups, including any removed tail
};

// Pack only the changed suffix. Never move a selector into or out of
// the shader-local c22 DEF, even if the driver exposes a different value.
// An empty or unchanged span requires no constants to be written.
template<class Mask>
inline Change Pack(Word begin, Word end, const Register* source, Register* packed, Mask mask) {
    if (!source || !packed || end > gt::kCapacity || begin >= end || end <= 3) return {};
    Word first = end, next = end;
    Word i = begin < 3 ? 3 : begin;
    while (i < end) {
        const Word lanes = end - i < 4 ? end - i : 4;
        const Word bits = mask(i, lanes);
        if (!bits && next == end) { i += lanes; continue; }
        for (Word j = 0; j < lanes; ++j, ++i) {
            if (bits & (1u << j)) {
                if (next == end) first = next = i;
            } else if (next < end) {
                std::memcpy(packed[next++], source[i], sizeof(Register));
            }
        }
    }
    return {first, next - first, end - next};
}

inline Change Plan(gt::Range kept, gt::Shape shape, const Register* c, Register* packed,
                   const gt::Projection& view) {
    const auto step = shape.triangles;
    if ((step != 10 && step != 20) || !kept.count || kept.start % (step * 3) || kept.count % step) return {};
    const auto begin = kept.start / (step * 3);
    const auto end = begin + kept.count / step;
    if (begin >= gt::kCapacity || end > gt::kCapacity) return {};
    if (!c || !view.rows) return {};
    return Pack(begin, end, c + 20, packed, [&](Word i, Word lanes) {
        if (lanes == 4) return HiddenFour(view, c + 20 + i);
        Word bits = 0;
        for (Word j = 0; j < lanes; ++j) bits |= Word(Hidden(view, c[20+i+j])) << j;
        return bits;
    });
}

inline Change Plan(gt::Range kept, gt::Shape shape, const Register* c, Register* packed) {
    Register rows[4];
    return Plan(kept, shape, c, packed, Bounded(gt::Project(c, shape.extent), rows));
}
}  // namespace obng::engine::render::grass_compact
