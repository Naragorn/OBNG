"""Compose the depth-only trial with the existing isolated opaque replay."""
from guarded_overlay import replace

SOURCES = {'OpaqueFront.inc':'fe437b31777a6','OpaqueTrace.inc':'cfc203c1d5bf9'}


def edit(name,source):
    if name=='OpaqueTrace.inc':
        source = replace(source,'ordered ? mode==1 : bool(key.blendEnable)',
                         '(ordered || ::grassdepth::enabled()) ? mode==1 : bool(key.blendEnable)')
        return replace(source,'::grassorder::enabled() || mode==1','::grassorder::enabled() || mode==1 || mode==5')
    if name!='OpaqueFront.inc':
        raise ValueError(name)
    # The estimate selects a rendering method only. A miss takes the original draw.
    source = replace(source,'return ::grassopaque::allowed(s) &&',
                     'return (!::grassdepth::nearOnly() || ::grasstile::nearby(a.vsF,3*count)) &&\n'
                     '           ::grassopaque::allowed(s) &&')
    source = replace(source,'    static uint64_t nextFrame{};',
                     '    if (::grassdepth::nearOnly()) return sampleNear(d,vertices,count,plan);\n'
                     '    static uint64_t nextFrame{};')
    source = replace(source,'static bool sampleOpaque(', '#include "GrassDepthProof.inc"\n\nstatic bool sampleOpaque(')
    source = replace(source,'        const bool valid=::grassopaque::allowed',
                     '        const bool seed=::grassdepth::enabled();\n        const bool valid=::grassopaque::allowed')
    source = replace(source,'if (phase || ::grassopaque::proof())','if (seed || phase || ::grassopaque::proof())',3)
    source = replace(source,'(ref ? 1u : 3u)','(ref ? 1u : seed ? 5u : 3u)')
    source = replace(source,'if (!ref && valid) d->W_SetRenderState','if (!ref && valid && !seed) d->W_SetRenderState')
    source = replace(source,'            d->W_SetRenderState(blend,1);','            if (!seed) d->W_SetRenderState(blend,1);')
    return replace(source,'            if (!valid || FAILED(hr) || !::grassopaque::recorded) std::abort();',
                   '            if ((phase || ::grassopaque::proof()) && (!valid || FAILED(hr) || !::grassopaque::recorded)) std::abort();')


def hook(source):
    site = '    if (recordDraw(*this, *s_kDraw.ps, k, bIndexed, uiVertexCount, uiFirst, iBaseVertex)) return;'
    return replace(source,site,'    const bool emitted = ::grassopaque::workerMode==5 &&\n'
                   '        depthtrial::seed(*this,*s_kDraw.ps,k,bIndexed,uiVertexCount,uiFirst,iBaseVertex);\n'
                   +site+'\n    if (emitted) return;')
