"""Opt-in grass blend test in the private Vulkan tree, after the vegetation probes."""
from bench_frames import require
from bench_plan import HERE, PROJECT
from guarded_overlay import replace


SITES = {
    'GeometryConfig.inc': [
        ('bool useGrass() { return blades.uValue.b; }',
         'bool useGrass() { return blades.uValue.b || ::grassopaque::enabled(); }'),
        ('namespace benchgeo {', 'namespace grassopaque { bool enabled(); }\nnamespace benchgeo {')],
    'GeometryBuffers.h': [
        ('#include "GrassTrimLogic.h"', '#include "GrassTrimLogic.h"\n#include "GrassOpaque.h"\n#include "ShaderPairLogic.h"'),
        *[('hash == '+h+')', 'hash == '+h+' && ::grassopaque::program(bytes,size))')
          for h in ('0xf0aa0186','0x63fe1fdc')]],
    'GeometryFront.inc': [
        ('#include "FragmentFront.inc"', '#include "FragmentFront.inc"\n#include "OpaqueFront.inc"'),
        # Uploading buffer proofs alone must not enable the compaction trial.
        ('|| !useGrass()', '|| !useGrass() || ::grassopaque::enabled()'),
        ('    auto result = filter(',
         '    if (::grassopaque::enabled() && tryOpaque(d,type,base,minimum,vertices,start,count)) return;\n'
         '    auto result = filter(')]
}


ORDER = [
    ('#include "GrassOpaque.h"', '#include "GrassOpaque.h"\n#include "GrassOrder.h"\n#include "GrassCompactLogic.h"'),
    ('    float radius{};', '    ::grassorder::Extent silhouette{};\n    float radius{};'),
    ('        radius = 0;', '        radius = 0;\n        silhouette={};'),
    ('            radius = extent(src, size / kGrassStride);',
     '            radius = extent(src, size / kGrassStride);\n'
     '            if (radius && ::grassorder::enabled()) silhouette=::grassorder::extent(src,kGrassStride,size/kGrassStride);'),
    ('            if (grass::IndependentIndices(indices, grass::Layout(vertices))) groups = vertices;',
     '            const auto shape=grass::Layout(vertices);\n'
     '            if (grass::IndependentIndices(indices,shape) && (!::grassorder::enabled() ||\n'
     '                ::obng::engine::render::grass_compact::SameIndices(indices,shape))) groups=vertices;')]


def toggle(text, name, enabled):
    edits = ORDER if name=='GeometryBuffers.h' else ()
    if name=='GeometryFront.inc' and '&& replayDepth(' in text:
        edits = [('&& replayDepth(', '&& !::grassorder::enabled() && replayDepth(')]
    if 'grassorder::' in text or '"GrassOrder.h"' in text:
        for original,edited in edits:
            text=replace(text,edited,original)
        require('grassorder' not in text,'stale order adapter')
    changes = SITES[name]
    if 'grassopaque::' in text or '"GrassOpaque.h"' in text:
        for original, edited in changes:
            text = replace(text, edited, original)
        require('grassopaque' not in text, 'stale opaque adapter '+name)
    if enabled:
        for original, edited in (*changes,*edits):
            text = replace(text, original, edited)
    return text


def install(files, vk, enabled):
    for name in SITES:
        current = files[name] if name in files else (vk/name).read_text()
        files[name] = toggle(current, name, enabled)
    if not enabled:
        return
    files['GrassCompactLogic.h']=(PROJECT/'src/engine/render/GrassCompactLogic.h').read_text()
    for name in ('GrassOpaque.h','OpaqueFront.inc','OpaqueTrace.inc','GrassOrder.h','OrderSubmit.inc'):
        files[name] = (HERE/name).read_text()
    files['VegetationConfig.inc'] += '''
namespace grassorder {
static SettingT<INISettingCollection> order("bBenchOrderGrass:Display", false);
bool enabled() { return order.uValue.b; }
}
namespace grassopaque {
static SettingT<INISettingCollection> opaque("bBenchOpaqueGrass:Display", false);
static SettingT<INISettingCollection> compare("bBenchOpaqueProof:Display", false);
bool enabled() { return opaque.uValue.b != ::grassorder::enabled(); }
bool proof() { return compare.uValue.b; }
}
'''
    body = files['ShaderPairs.inc']
    site = '    d.m_kProf.verts += count;'
    body = replace(body, 'static inline bool recordDraw(', '#include "OpaqueTrace.inc"\nstatic inline bool recordDraw(')
    files['ShaderPairs.inc'] = replace(body,site,site+'''
    if ((d.m_bProfGpu && ::vegetation::phase() && ::grassopaque::enabled()) || ::grassopaque::proof())
        checkOpaque(d,shader,key,count,indexed);''')
