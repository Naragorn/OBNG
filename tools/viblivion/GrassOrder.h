#pragma once
#include "GrassOpaque.h"
#include <algorithm>
#include <cstring>

// Class B. A lane can pass an earlier group only when the two projected
// depth intervals are strictly separated and surviving alpha is one.
// Require the full GrassOpaque gate first. This unit never moves c20..c22.
namespace grassorder {
bool enabled();
inline thread_local std::uint64_t stamp{};
using grassopaque::Register;
using grassopaque::Word;
using grassopaque::trim::kCapacity;

struct Extent {
    float xy{},z{};
    explicit operator bool() const { return xy>0 && z>0; }
};

// Called on complete uploads only. ExtentOf already checked finite vertex
// positions, wind alpha and selectors. Require all other bytes to repeat.
inline Extent extent(const std::uint8_t* data, Word stride, Word vertices) {
    const auto step=grassopaque::trim::Layout(vertices).vertices;
    if (!step || !data || stride!=52) return {};
    Extent result{};
    for (Word i=0;i<step;++i) {
        float v[3];
        std::memcpy(v,data+i*stride,sizeof v);
        const float xy=std::sqrt(v[0]*v[0]+v[1]*v[1]);
        if (!(xy<=256 && std::abs(v[2])<=512)) return {};
        result.xy=std::max(result.xy,xy);
        result.z=std::max(result.z,std::abs(v[2]));
    }
    for (Word i=step;i<vertices;++i)
        if (std::memcmp(data+i*stride,data+(i-step)*stride,48)) return {};
    return result;
}

struct View {
    const Register* w{};
    float separation{}, wind{}, length{};
};

// The two device rows obey Z = a*W - b + residual. Bound residual
// coefficients over the accepted world box plus both four-term dot
// products. A margin remains for fixed-point depth and interpolation.
inline View view(const Register* c) {
    if (!c || !grassopaque::perspective(c)) return {};
    const auto& z=c[11];
    const auto& w=c[12];
    unsigned j=std::abs(w[0])>std::abs(w[1]) ? 0u : 1u;
    if (std::abs(w[2])>std::abs(w[j])) j=2;
    const double a=double(z[j])/w[j], b=a*w[3]-z[3];
    double residual=1.0;
    for (Word i=0;i<3;++i) residual+=std::abs(double(z[i])-a*w[i])*264000;
    const auto length=std::sqrt(w[0]*w[0]+w[1]*w[1]+w[2]*w[2]);
    if (!(b>=8 && b<=12 && residual<=1.5 && length<=1.01f)) return {};
    const float wind=std::abs(c[4][2]*(w[0]*c[4][0]+w[1]*c[4][1]));
    return {c+12,float(0.98*(b-residual)/(b+residual)),wind*1.1f+2.0f,length};
}

struct Interval { float low,high; };

// Fractional placement encodes the up vector. The horizontal rotation
// uses a normalized axis and its cross product with up. Bound with the
// larger length, including wind, position scale and arithmetic margins.
inline Interval interval(const View& v, Extent mesh, const Register& p) {
    const auto& w=*v.w;
    float up2=0,vertical=0,center=w[3];
    for (Word j=0;j<3;++j) {
        const float t=2*(p[j]-std::floor(p[j]))-1;
        up2+=t*t;
        vertical+=t*w[j];
        center+=p[j]*w[j];
    }
    const float scale=1.001f+0.01f*p[3];
    const float side=std::max(1.0f,std::sqrt(up2))*mesh.xy*v.length;
    const float reach=scale*1.05f*(side+std::abs(vertical)*mesh.z)+v.wind;
    return {center-reach,center+reach};
}

struct Plan {
    std::uint8_t index[kCapacity];
    Word begin,end;
    bool changed() const { return begin<end; }
};
static_assert(kCapacity<=256);

// Bounded adjacent swaps. A touching, uncertain or overlapping predecessor
// stays ahead. No general sort comparator on partially ordered intervals.
inline bool select(Plan& out, const Register* c, Word groups, Extent mesh) {
    out.begin=kCapacity;
    out.end=0;
    if (!mesh || groups<5 || groups>kCapacity) return false;
    const auto projection=view(c);
    if (!projection.w) return false;
    Interval range[kCapacity];
    for (Word i=3;i<groups;++i) {
        const auto& p=c[20+i];
        const auto bounds=interval(projection,mesh,p);
        range[i]=bounds;
        Word pos=i;
        if (bounds.high>0 && bounds.high<2400) {
            const float limit=bounds.high/projection.separation;
            while (pos>3 && i-pos<16 && range[out.index[pos-1]].low>limit) {
                out.index[pos]=out.index[pos-1];
                --pos;
            }
        }
        out.index[pos]=static_cast<std::uint8_t>(i);
        if (pos!=i) {
            out.begin=std::min(out.begin,pos);
            out.end=i+1;
        }
    }
    return out.changed();
}
} // namespace grassorder
