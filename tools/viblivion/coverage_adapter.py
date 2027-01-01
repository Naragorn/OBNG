"""Add an opt-in sample-count control to the private vegetation build."""
from bench_plan import HERE
from bench_frames import require
from guarded_overlay import replace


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
    old = '::vegetation::probe() && replayDepth'
    new = '(::vegetation::probe() || ::vegetation::coverage()) && replayDepth'
    files[name] = body if body.count(new) == 1 else replace(body, old, new)
    body = (HERE/'FragmentFront.inc').read_text()
    site = '    struct Population {'
    files['FragmentFront.inc'] = replace(body, site, '''    if (::vegetation::coverage() && (!a.rs[D3DRS_ALPHATESTENABLE] ||
        (a.rs[D3DRS_ALPHAFUNC] != 5 && a.rs[D3DRS_ALPHAFUNC] != 7))) return false;
'''+site)
    files['CoverageStats.inc'] = (HERE/'CoverageStats.inc').read_text()
