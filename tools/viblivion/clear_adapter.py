"""Preserve a pending clear across a disjoint sampled image transition."""
from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace

BEGIN='    auto Collect = [&](const DxsoShaderInfo& info, uint32_t uiBase) {'
GUARDED='    bool clearHeld=false;\n'+BEGIN
OLD='''            if (s->img.layout != eLayout)
            {
                EndRendering();
                Transition(hCmd, s->img, eLayout);
            }'''
HELD='            if (s->img.layout != eLayout) prepareInput(*this,hCmd,s->img,eLayout,clearHeld);'
OFF='            if (s->img.layout != eLayout) { EndRendering(); Transition(hCmd, s->img, eLayout); }'


def draw(body,enabled):
    if HELD in body:
        require(body.count(GUARDED)==body.count(HELD)==1,'partial clear hook')
        if not enabled:
            body=replace(replace(body,GUARDED,BEGIN),HELD,OFF)
    elif enabled:
        require(body.count(OLD)+body.count(OFF)==1 and 'clearHeld' not in body,'unexpected barrier site')
        body=replace(replace(body,BEGIN,GUARDED),OLD if OLD in body else OFF,HELD)
    require(('clearHeld' in body)==enabled and ('prepareInput(' in body)==enabled,'stale clear hook')
    return body


def install(files,enabled):
    files['VkDraw.cpp']=draw(files['VkDraw.cpp'],enabled)
    site='    if (d.m_bProfGpu && (::vegetation::probe() || ::vegetation::coverage())'
    check='    if (::foldclear::proof() && checkClear(d,type,base,minimum,vertices,start,count)) return;\n'
    front=files['GeometryFront.inc']
    if check in front:
        front=replace(front,check,'')
    require('checkClear(' not in front,'stale clear replay')
    files['GeometryFront.inc']=replace(front,site,check+site) if enabled else front
    if not enabled:
        return
    files['AlphaProof.inc']+='\n#include "ClearProof.inc"\n'
    for name in ('FoldClear.h','FoldClear.inc','ClearReplay.inc','ClearProof.inc'):
        files[name]=(HERE/name).read_text()
    files['VegetationFlags.h']+='''
#include "FoldClear.h"
namespace foldclear { bool enabled(); bool proof(); unsigned phase(); }
'''
    files['VegetationBind.inc']+='\n#include "FoldClear.inc"\n'
    files['VegetationConfig.inc']+='''
namespace foldclear {
static SettingT<INISettingCollection> on("bBenchFoldClear:Display", false);
static SettingT<INISettingCollection> pairs("iBenchFoldClearPairs:Display", 0);
static SettingT<INISettingCollection> replay("bBenchFoldClearProof:Display", false);
bool proof() { return replay.uValue.b; }
bool enabled() { return on.uValue.b && static_cast<unsigned>(pairs.uValue.i)<=2; }
unsigned phase() { return static_cast<unsigned>(pairs.uValue.i); }
}
'''
