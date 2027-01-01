"""Install the private proof-only discard/texture-gradient trials."""
from bench_plan import HERE
from guarded_overlay import replace


def install(files):
    for name in ('GrassGradient.h','GradientProof.inc'):
        files[name]=(HERE/name).read_text()
    files['VegetationFlags.h'] += '#include "GrassGradient.h"\nnamespace grassgrad { unsigned mode(); }\n'
    files['VegetationConfig.inc'] += '''
namespace grassgrad {
static SettingT<INISettingCollection> rate("iBenchGrassGradients:Display", 0);
unsigned mode() {
    const auto value=rate.uValue.i;
    return value==1 || value==2 ? unsigned(value) : 0;
}
}
'''
    bind=files['VegetationBind.inc']
    files['VegetationBind.inc']=replace(bind,'|| ::vegetation::maskCoverage()',
                                          '|| ::vegetation::maskCoverage() || ::grassgrad::mode()')
    build=files['VegetationCompile.inc']
    site='    const bool masked = kind != Kind::Other && maskCoverage();'
    build=replace(build,site,site+'''
    const auto gradient=kind==Kind::Grass && glsl.size()==3128 && m.bench==::benchgeo::Shader::GrassPS &&
                        proof() ? ::grassgrad::mode() : 0u;''')
    build=replace(build,'    if (masked || dual || grouped','    if (gradient || masked || dual || grouped')
    build=replace(build,'const char* label = masked ?', '''const char* label = gradient ? (gradient==1 ? "Fine" : "Coarse")
                                     : masked ?''')
    build=replace(build,'const auto candidate = masked ?', '''const auto candidate = gradient ? ::grassgrad::build(glsl,gradient)
                             : masked ?''')
    files['VegetationCompile.inc']=build
    sample=files['AlphaProof.inc']
    site='static bool sampleAlpha('
    sample=replace(sample,site,'#include "GradientProof.inc"\n'+site)
    site='    if (key < 2) return false;'
    files['AlphaProof.inc']=replace(sample,site,site+'''
    if (::grassgrad::mode()) return ::vegetation::proof() && sampleGradient(d,tag);''')
    files['GradientBindings.inc']=(HERE/'GradientBindings.inc').read_text()
    site='static inline bool recordDraw('
    body=replace(files['ShaderPairs.inc'],site,'#include "GradientBindings.inc"\n'+site)
    site='    d.m_kProf.verts += count;'
    files['ShaderPairs.inc']=replace(body,site,site+'''
    if (shader.bench==::benchgeo::Shader::GrassPS && ::vegetation::proof() && ::grassgrad::mode()) {
        static GradientBindings bindings;
        bindings.append(d,count);
    }''')
