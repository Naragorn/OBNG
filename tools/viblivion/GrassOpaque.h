#pragma once
#include <cstddef>
#include "GrassTrimLogic.h"

// Class A, GRASS2030 + GRASS2004 only. Keep the shader, order, test,
// animation, indices and depth. Remove source-alpha blending only when
// every surviving fragment already has weight one. No geometry change.
namespace grassopaque {
namespace trim = obng::engine::render::grass_trim;
using trim::Register;
using trim::Word;

bool enabled();
bool proof();
inline thread_local bool recorded{};
inline thread_local unsigned workerMode{}; // bit 0 selected, bit 1 blend disabled

// A second independent digest at creation protects modified shader programs.
inline bool program(const std::uint8_t* bytes, std::size_t n) {
    if (!bytes || (n!=652 && n!=2248)) return false;
    std::uint64_t h=14695981039346656037ull;
    for (std::size_t i=0;i<n;++i) h=(h^bytes[i])*1099511628211ull;
    return h==(n==652 ? 0x8a6beb570dea7e26ull : 0x2620a346d8d5eb5cull);
}

struct State {
    Word blend, source, destination, operation, writeMask;
    Word alphaTest, compare, reference, depth, depthWrite, stencil;
    Word separateAlpha, fill, shade;
};

inline bool allowed(State s) {
    // SRCALPHA, INVSRCALPHA, ADD, RGB only, GREATER, solid Gouraud.
    return s.blend==1 && s.source==5 && s.destination==6 && s.operation==1 &&
           s.writeMask==7 && s.alphaTest==1 && s.compare==5 && s.reference==10 &&
           s.depth==1 && s.depthWrite==1 && !s.stencil && !s.separateAlpha &&
           s.fill==3 && s.shade==2;
}

// With the stock zero near start and zero width the translator multiplies
// clip length by FLT_MAX. Require a non-degenerate perspective matrix to
// stay far from zero. For Z = a*W + b allow the stored float rows to
// differ slightly. The bound covers all admitted world coordinates.
// Compute once per patch, outside the placement loop.
inline bool perspective(const Register* c) {
    const auto& z=c[11];
    const auto& w=c[12];
    unsigned axis=std::abs(w[0])>std::abs(w[1]) ? 0u : 1u;
    if (std::abs(w[2])>std::abs(w[axis])) axis=2;
    if (!(std::abs(w[axis])>=0.5f && std::abs(w[axis])<=1.01f &&
          std::abs(w[3])<=262144 && std::abs(z[3])<=262144)) return false;
    const double scale=double(z[axis])/w[axis];
    if (!(scale>=0.95 && scale<=1.05)) return false;
    double gap=std::abs(double(z[3])-scale*w[3]);
    for (unsigned j=0;j<3;++j) {
        if (!(std::abs(w[j])<=1.01f && std::abs(z[j])<=1.1f)) return false;
        gap-=std::abs(double(z[j])-scale*w[j])*264000;
    }
    // Even including roundoff of both four-term shader dots, the two
    // coordinates cannot both vanish inside the above box.
    return gap>4.0;
}

inline bool nearOrOutside(const trim::Projection& v, float limit2, const Register& p) {
    if (!(std::abs(p[0])<=262144 && std::abs(p[1])<=262144 &&
          std::abs(p[2])<=262144 && std::abs(p[3])<=100)) return false;
    const float radius=v.extent*(1+0.0101f*std::abs(p[3]))+v.wind;
    float worst2=0;
    for (Word i=0;i<4;++i) {
        const auto& r=v.rows[i];
        const float center=p[0]*r[0]+p[1]*r[1]+p[2]*r[2]+r[3];
        const float bound=std::abs(center)+radius*v.span[i]+v.margin;
        worst2+=bound*bound;
    }
    // Only the slow path needs the cull/fade-out test. An uncertain
    // intersecting group keeps blending for the entire draw.
    return worst2<limit2 || v.Outside(p,radius);
}

inline bool eligible(const Register* c, float extent, Word groups) {
    if (!groups || groups>trim::kCapacity) return false;
    const auto v=trim::Project(c,extent);
    if (!v.rows || c[5][2]<256 || std::signbit(c[5][0]) || std::signbit(c[5][1]) ||
        !perspective(c)) return false;
    const float limit=c[5][2]*0.98f-64;
    const float limit2=limit*limit;
    // A local c22 aliases selector 2 on the original Vulkan translation.
    // Check both interpretations, including the compatibility switch.
    constexpr Register literal={-0.020833334f,-0.125f,1,0.5f};
    if (groups>2 && !nearOrOutside(v,limit2,literal)) return false;
    for (Word i=0;i<groups;++i)
        if (!nearOrOutside(v,limit2,c[20+i])) return false;
    return true;
}
} // namespace grassopaque
