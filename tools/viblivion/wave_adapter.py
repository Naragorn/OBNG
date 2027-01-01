"""Select the fragment subgroup at pipeline creation. Never edit shader source."""
from bench_frames import require
from bench_plan import HERE
from guarded_overlay import replace


def install(files, vk):
    for name in ('WaveKey.h','WaveDevice.inc','WaveStage.inc'):
        files[name] = (HERE/name).read_text()
    hooks = {
        'VkDevice.h': [
            ('#include "VegetationFlags.h"', '#include "VegetationFlags.h"\n#include "WaveKey.h"'),
            ('bool pixel = false, benchFog = false;', 'bool benchWave = false; bool pixel = false, benchFog = false;'),
            ('bool m_bBenchDemote = false,', 'bool m_bBenchWave = false; bool m_bBenchDemote = false,'),
            ('PrecompileShaderLibrary(VkShaderModule hModule, bool bPixel);',
             'PrecompileShaderLibrary(VkShaderModule hModule, bool bPixel, bool wave32 = false);')],
        'VkResources.cpp': [('PrecompileShaderLibrary(m.module, m.pixel);',
                             'PrecompileShaderLibrary(m.module, m.pixel, m.benchWave);')],
        'VkPipelines.cpp': [
            ('struct PipelineDesc\n{', '#include "WaveStage.inc"\nstruct PipelineDesc\n{\n    WaveStage waveStage;'),
            ('alphaOn = k.alphaTest;', 'alphaOn = waveStage.bind(stages[1], k.alphaTest);'),
            ('PrecompileShaderLibrary(VkShaderModule hModule, bool bPixel)',
             'PrecompileShaderLibrary(VkShaderModule hModule, bool bPixel, bool wave32)'),
            ('FragmentKey(hModule, 1, 1)', 'FragmentKey(hModule, 1, ::wave::key(1, wave32, false, 1))')],
        'VkPrewarm.cpp': [
            ('    r.key = k;', '    r.key = k;\n    r.key.alphaTest = ::wave::alpha(k.alphaTest);'),
            ('                PipelineKey k = r.key;',
             '                PipelineKey k = r.key;\n                k.alphaTest = ::wave::alpha(k.alphaTest);')]
    }
    for name, changes in hooks.items():
        before = files[name] if name in files else (vk/name).read_text()
        body = before
        for old, new in changes:
            if new in body:
                require(body.count(new) == 1, 'repeated wave hook')
            else:
                body = replace(body, old, new)
        if body != before and before.count('\n') > 1000:
            body = body.replace('\n\n', '\n', body.count('\n') - before.count('\n') + 1)
            require(body.count('\n') < before.count('\n'), 'oversize adapter')
        files[name] = body
