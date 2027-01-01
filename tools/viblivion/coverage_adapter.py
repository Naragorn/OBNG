"""Add an opt-in sample-count control to the private vegetation build."""
from bench_plan import HERE
from bench_frames import require
from guarded_overlay import replace


def replay_gate(body):
    # A previous order build already guarded the same depth replay.
    old = '::vegetation::probe() && replayDepth('
    coverage = '(::vegetation::probe() || ::vegetation::coverage()) && '
    new = coverage+'replayDepth('
    ordered = coverage+'!::grassorder::enabled() && replayDepth('
    require(sum(body.count(site) for site in (old,new,ordered)) == 1, 'unexpected depth replay guard')
    return replace(body, old, new) if old in body else body


def install(files, vk):
    sites = {
        'VkProfile.cpp': [
            ('#include "FragmentStats.inc"', '#include "CoverageStats.inc"'),
            ('    if (m_bProfGpu && ::vegetation::probe()) fragment::queries.open(m_hDevice);',
             '    if (m_bProfGpu && ::vegetation::coverage()) coverage::queries.open(*this);'),
            ('    fragment::queries.shutdown(m_hDevice);', '    coverage::queries.shutdown(m_hDevice);'),
            ('    if (m_bProfGpu && ::vegetation::probe()) fragment::queries.reset(m_uiFrame, hCmd);',
             '    if (m_bProfGpu && ::vegetation::coverage()) coverage::queries.reset(m_uiFrame, hCmd);'),
            ('    if (m_bProfGpu && ::vegetation::probe()) fragment::queries.done(m_hDevice, uiSlot, s.frame);',
             '    if (m_bProfGpu && ::vegetation::coverage()) coverage::queries.done(m_hDevice, uiSlot, s.frame);')
        ]
    }
    for name, changes in sites.items():
        body = files[name] if name in files else (vk/name).read_text()
        for site, added in changes:
            if added in body:
                require(body.count(added) == 1, 'repeated coverage hook')
            else:
                body = replace(body, site, site+'\n'+added)
        files[name] = body
    name = 'GeometryFront.inc'
    body = files[name] if name in files else (vk/name).read_text()
    files[name] = replay_gate(body)
    body = (HERE/'FragmentFront.inc').read_text()
    site = '    struct Population {'
    files['FragmentFront.inc'] = replace(body, site, '''    if (::vegetation::coverage() && (!a.rs[D3DRS_ALPHATESTENABLE] ||
        (a.rs[D3DRS_ALPHAFUNC] != 5 && a.rs[D3DRS_ALPHAFUNC] != 7))) return false;
'''+site)
    files['CoverageStats.inc'] = (HERE/'CoverageStats.inc').read_text()
