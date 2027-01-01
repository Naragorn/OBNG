"""Install the private guarded shadow lookup trials."""
from bench_plan import HERE
from guarded_overlay import replace


def install(files):
    for name in ('GrassGradient.h','GradientProof.inc','ShadowMask.h','ShadowMask.inc'):
        files[name]=(HERE/name).read_text()
    files['VegetationFlags.h'] += '#include "ShadowMask.h"\nnamespace grassgrad { unsigned mode(); }\n'
    files['VegetationConfig.inc'] += '''
namespace grassgrad {
static SettingT<INISettingCollection> rate("iBenchGrassGradients:Display", 0);
unsigned mode() {
    const auto value=rate.uValue.i;
    return value>=1 && value<=3 ? unsigned(value) : 0;
}
}
'''
    bind=files['VegetationBind.inc']
    site='static VkShaderModule selectVegetation('
    bind=replace(bind,site,'#include "ShadowMask.inc"\n'+site)
    site='    return original ? shader.benchOriginal : shader.module;'
    bind=replace(bind,site,'''    if (!original && ::grassgrad::mode()==3 && !canSampleMask(shader)) return shader.benchOriginal;
'''+site)
    files['VegetationBind.inc']=replace(bind,'|| ::vegetation::maskCoverage()',
                                          '|| ::vegetation::maskCoverage() || ::grassgrad::mode()')
    build=files['VegetationCompile.inc']
    site='    const bool masked = kind != Kind::Other && maskCoverage();'
    build=replace(build,site,site+'''
    const auto gradient=kind==Kind::Grass && glsl.size()==3128 && m.bench==::benchgeo::Shader::GrassPS &&
                        (proof() || ::grassgrad::mode()>=2) ? ::grassgrad::mode() : 0u;''')
    build=replace(build,'    if (masked || dual || grouped','    if (gradient || masked || dual || grouped')
    build=replace(build,'const char* label = masked ?', '''const char* label = gradient ? (gradient==1 ? "Fine" : gradient==2 ? "Coarse" : "Canopy")
                                     : masked ?''')
    build=replace(build,'const auto candidate = masked ?', '''const auto candidate = gradient==3 ? ::shadowlod::build(glsl)
                             : gradient ? ::grassgrad::build(glsl,gradient)
                             : masked ?''')
    files['VegetationCompile.inc']=replace(build,'if (proof() || phase() || dual || masked)',
                                                'if (proof() || phase() || dual || masked || gradient)')
    sample=files['AlphaProof.inc']
    site='static bool sampleAlpha('
    sample=replace(sample,site,'#include "GradientProof.inc"\n'+site)
    site='    if (key < 2) return false;'
    files['AlphaProof.inc']=replace(sample,site,site+'''
    if (::grassgrad::mode()) return ::vegetation::proof() && sampleGradient(d,tag);''')
    files['GradientBindings.inc']=(HERE/'GradientBindings.inc').read_text()
    site='static inline bool recordDraw('
    files['ShadowReceipts.inc']=(HERE/'ShadowReceipts.inc').read_text()
    body=replace(files['ShaderPairs.inc'],site,'#include "ShadowReceipts.inc"\n#include "GradientBindings.inc"\n'+site)
    site='    d.m_kProf.verts += count;'
    files['ShaderPairs.inc']=replace(body,site,site+'''
    if (shader.benchOriginal && !::vegetation::proof() && ::grassgrad::mode()) {
        static ShadowReceipts receipts;
        receipts.mark(d,shader,key);
    }
    if (shader.bench==::benchgeo::Shader::GrassPS && ::vegetation::proof() && ::grassgrad::mode()) {
        static GradientBindings bindings;
        bindings.append(d,count);
        if (shader.benchOriginal && ::grassgrad::mode()==3) {
            if (key.ps!=(::benchalpha::generic() ? shader.benchOriginal : shader.module)) std::abort();
            ++bindings.routed[::benchalpha::generic() ? 0 : 1];
        }
    }''')
