"""Optional private scissor trial on top of the original vegetation diagnostics."""
from bench_plan import HERE
from bench_frames import require
from guarded_overlay import replace


def install(files):
    for name in ('TileLogic.h','TileDraw.inc','TileProof.inc'):
        files[name] = (HERE/name).read_text()
    files['VegetationFlags.h'] += '#include "TileLogic.h"\nnamespace vegetation { unsigned tileEdge(); }\n'
    files['VegetationConfig.inc'] += '''
namespace vegetation {
static SettingT<INISettingCollection> tiles("iBenchGrassTile:Display", 0);
unsigned tileEdge() {
    const int size = tiles.uValue.i;
    return size == 512 || size == 1024 ? unsigned(size) : 0;
}
}
'''
    bind = files['VegetationBind.inc']
    files['VegetationBind.inc'] = replace(bind, 'if (!shader.benchWave &&',
                                          'if (!shader.benchWave && !::vegetation::tileEdge() &&')
    calls = files['ShaderPairs.inc']
    calls = replace(calls, 'static inline bool recordDraw(', '#include "TileDraw.inc"\nstatic inline bool recordDraw(')
    site = '    d.m_kProf.verts += count;'
    files['ShaderPairs.inc'] = replace(calls, site, site+'''
    static const auto edge = ::vegetation::tileEdge();
    if (edge) return tiles::dispatch(d,shader,key,indexed,count,first,base,edge);''')
    proof = files['AlphaProof.inc']
    require('repeatAlpha(' in proof, 'tile diagnostics require repeat proof')
    proof = replace(proof,'static bool compareAlpha(', '#include "TileProof.inc"\nstatic bool compareAlpha(')
    test = '''    if ((!::benchalpha::enabled() && !::vegetation::proof()) || !count || !sampleAlpha(d, tag)) return false;
    if (::vegetation::proof()) {'''
    files['AlphaProof.inc'] = replace(proof, test, '''    if (::vegetation::tileEdge()) {
        if (!::vegetation::proof() || base || start || !sampleTiles(d, tag, count*3)) return false;
        auto* pixel = static_cast<VkPixelShaderObj*>(d.m_kApi.ps);
        fprintf(stderr, "EarlySample tag=%u bytes=%zu blend=%u\\n", tag, pixel->m_kCode.size()*4,
                unsigned(d.m_kApi.rs[D3DRS_ALPHABLENDENABLE]));
    } else if ((!::benchalpha::enabled() && !::vegetation::proof()) || !count || !sampleAlpha(d, tag)) return false;
    else if (::vegetation::proof()) {''')
