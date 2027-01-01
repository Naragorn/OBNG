"""Observe only the dedicated stereo mirror in the private harness."""
from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace

HEAD='#include "VR/Stereo.h"'
INCLUDE='#include "RHI/Vulkan/MirrorScope.h"'
MIRROR='void Mirror()\n{'
SCOPE='    ::mirrorbench::Scope benchMirror(::mirrorbench::enabled() ? EyeSurface(0) : nullptr);'
CHECK='    if (::mirrorbench::left && ::mirrorbench::proof() && mirrorControl(d,type,base,minimum,vertices,start,count)) return;\n'


def stereo(body,enabled):
    for site,code in ((HEAD,INCLUDE),(MIRROR,SCOPE)):
        full=site+'\n'+code
        if code in body:
            body=replace(body,full,site)
        if enabled:
            body=replace(body,site,full)
    require(body.count('benchMirror')==int(enabled),'stale mirror scope')
    return body


def install(files,vk,enabled):
    target=vk.parent.parent/'VR/Stereo.cpp'
    require(target.resolve()==target and target.is_file(),'private stereo source required')
    source=target.read_text()
    edited=stereo(source,enabled)
    front=files['GeometryFront.inc']
    if CHECK in front:
        front=replace(front,CHECK,'')
    require('mirrorControl(' not in front,'stale mirror probe')
    site='    if (d.m_bProfGpu && (::vegetation::probe() || ::vegetation::coverage())'
    files['GeometryFront.inc']=replace(front,site,CHECK+site) if enabled else front
    if enabled:
        for inc in ('MirrorScope.h','MirrorProof.inc'):
            files[inc]=(HERE/inc).read_text()
        files['VegetationFlags.h']+='#include "MirrorScope.h"\n'
        files['AlphaProof.inc']+='\n#include "MirrorProof.inc"\n'
        files['VegetationConfig.inc']+='''
namespace mirrorbench {
static SettingT<INISettingCollection> replay("bBenchMirrorProof:Display", false);
bool proof() { return replay.uValue.b; }
bool enabled() { return proof(); }
}
'''
    return (target,edited) if source!=edited else None
