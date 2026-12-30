"""Private scene timers. Build from verified inputs without changing either game or the fork."""

import argparse
import hashlib
import re
import subprocess
from pathlib import Path

import combat_probe as combat

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
CLASSIC = {
    'FastVolatilePack': (
        (
            '3cca3f98b84d6660f00b43d13d75d4b11304af95f532b0ac2f29e6fae4f91ecd',  # Beta 1
            '2e3b91e7dfd3a00a3d699a177b4c929f4b7994ffdfe0786e12834556b9aa5784',  # with VolatilePack=2
        ),
        {},
    ),
    'AlphaGeometryIndex': (
        '2a2301befc3b019b251ff94bd4b96dc7ab6f3429515107fb1348d3a205b7b157',
        {'Replacement(': 'Alpha'},
    ),
    'DrawInstancing': (
        (
            'e2429580b35232e3504a5fe54600a704d6243031751f50277db8e51aa27eee60',
            '6e807590bcc26ede95daea5e1709e714ba63c6df5dcb2039856b11bd0141fe2c',  # Candidate-only keys
        ),
        {'RenderPassList(': 'List'},
    ),
    'RouteStereoDraw': (
        (
            '610e2d3ab146948e64e9cedc0d2af8c2f8fe9e9bcb94f5aa1cf63a79aa92590b',
            '465bbedff226281a1d0d4e46ccdefee7f7419c8d43d9fc4b8002529705d38dc1',  # Direct draw census
            'fa44297ffec83ab9b841c902f49673828350b46ada5ef91f18b97776a0f67f76',  # Gate eye trace reads
            'd6fd3ed3642d462fdd318ee9bb72dae681fa523315c9bc13f7826fb5876e08b4',  # Terrain layer routing
        ),
        {
            'RouteDrawPrimitive(': 'Plain',
            'RouteDrawSkinned(': 'Skin',
        },
    ),
    'OcclusionCull': (
        (
            'a777ddbf20caf349f972d93b3120aba00dd6a11c4fef05240fb38caa9c0933b5',
            '6cbb676d1b98c905a7ab8135d7d265bdf264f503d6d33c381e5ff414e04d0de5',  # Tree node candidates
        ),
        {
            'CullDriver(': 'Driver',
            'CullVisit(': 'Visit',
            'CullFinish(': 'Finish',
            'CullDrawRenderPass(': 'Record',
            'CullRenderShape(': 'Shape',
        },
    ),
    'TimedCalls': ('dd318eb16f14f131f32198c7c70a897faf4f57e40ea65db365ebafa0611ce1cf', {}),
}
FRONT = 'RHI/Vulkan/VkFront.cpp'
NATIVE = {
    FRONT: ('c0ceba7dd13fc2000a21a9028d26e7e0ff72a81383b0c2f6b9125ecf2b568518', {}),
    'BSShader/BSShaderAccumulator.cpp': (
        '73dd789e261962fecdc934255afc1c8ee2c3b593df9d600ab6943435361d3b33',
        {
            'BSShaderAccumulator::RenderPassList(': 'List',
            'BSShaderAccumulator::DrawPass(': 'Record',
            'BSShaderAccumulator::FinishAccumulating(': 'Finish',
            'BSShaderAccumulator::RenderAlphaGeometry(': 'Alpha',
        },
    ),
    'BSShader/ShadowSceneNode.cpp': (
        '4cd43c5bb01d000b7d412295895d1b79139b50d7931031672ec4557dfdab0dce',
        {
            'ShadowSceneNode::OnVisible(': 'Driver',
        },
    ),
    combat.NIMAIN + 'NiCullingProcess.cpp': (
        '8468484b31f15c6f96bc778dc07ce958b796ce1fdd0a361d7758ab7897601b37',
        {
            'NiCullingProcess::Process(NiAVObject*': 'Visit',
        },
    ),
    combat.NIMAIN + 'NiDrawSceneUtility.cpp': (
        'e412eb448953d93e3877b705f490bb90a5af754224835621d6b1763afb9c4bb0',
        {
            'NiDrawScene(': 'Root',
        },
    ),
    'Gamebryo2.0/CORELIBS/NiDX9Renderer/NiDX9Renderer.cpp': (
        'a359418d1ea8ce99c20eb407deea201c4a8988b9634f9c9109dbcc1cb0ee127d',
        {
            'NiDX9Renderer::Do_RenderShape(': 'Shape',
            'NiDX9Renderer::DrawSkinnedPrimitive(': 'Skin',
            'NiDX9Renderer::DrawPrimitive(': 'Plain',
        },
    ),
}


def verified(data, expected):
    """One hash, or several where the injection was checked against each version of the file."""
    if hashlib.sha256(data).hexdigest() not in ([expected] if isinstance(expected, str) else expected):
        raise ValueError(f'changed source, expected {expected}')
    return data.decode()


def after(text, anchor, insert):
    if text.count(anchor) != 1:
        raise ValueError(f'expected a unique insertion point for {anchor}')
    return text.replace(anchor, anchor + insert)


def inject(text, anchor, stage):
    pattern = r'^(?:void|UInt32) (?:__fastcall )?' + re.escape(anchor) + r'[^;{}]*?\{'
    matches = re.findall(pattern, text, flags=re.MULTILINE)
    if len(matches) != 1:
        raise ValueError(f'expected one definition of {anchor}')
    statement = f'{stage} measured' if stage in ('Root', 'Visit') else f'Scope measured(render_cost::{stage})'
    return after(text, matches[0], f'\n    render_cost::{statement};')


def decorate(path, spec):
    sha, points = spec
    text = verified(path.read_bytes(), sha)
    for name, stage in points.items():
        text = inject(text, name, stage)
    return text


def observe_shader(text, slot, method, expected):
    pattern = r'pkShader->' + method + r'\([^;]+?\)(?=;)'
    replacement = rf'render_cost::timed({slot}, [&]() {{ return \g<0>; }})'
    result, count = re.subn(pattern, replacement, text)
    if count != expected:
        raise ValueError(f'expected {expected} shader calls for {method}, found {count}')
    return result


def shader_calls(code):
    a = code.index('void NiDX9Renderer::DrawPrimitive(')
    b = code.index('void NiDX9Renderer::Do_RenderShape(', a)
    segment = code[a:b]
    methods = (
        'PreProcessPipeline',
        'UpdatePipeline',
        'SetupRenderingPass',
        'SetupTransformations',
        'SetupShaderPrograms',
        'PrepareGeometryForRendering',
        'PostRender',
        'PostProcessPipeline',
    )
    for slot, method in enumerate(methods, 10):
        segment = observe_shader(segment, slot, method, 2)
    return code[:a] + segment + code[b:]


def classic_slots(text):
    a = text.index('struct SkinnedEnginePorts {')
    b = text.index('static_assert(skinned::DrawSkinnedPrimitivePorts', a)
    segment = text[a:b]
    for index in range(10, 18):
        (signature,) = re.findall(rf'shaderSlot{index}\([^;{{]+\{{', segment)
        segment = after(segment, signature, f' render_cost::SlotTime slotCost({index});')
    return after(
        text[:a] + segment + text[b:],
        'Slot(whole::Handle shader, const whole::ShaderCall& call) {',
        '\n        render_cost::SlotTime slotCost(call.slot);',
    )


def classic(src, out, slots):
    # Existing verified NiDrawScene timer. No new executable addresses or detours.
    for stem, spec in CLASSIC.items():
        if stem == 'FastVolatilePack' and not slots:
            continue
        text = decorate(src / (stem + '.cpp'), spec)
        if stem == 'FastVolatilePack':
            text = after(text, 'in.force = (force & 0xFFu) != 0;', '\n    render_cost::PackTime packTime;')
            # Beta 1 has the verdict at once, later versions after the look at equivalent layouts.
            decided = 'const vp::Verdict verdict = vp::Decide(in);'
            if decided not in text:
                decided = 'InterlockedIncrement64(&g_counts[static_cast<int>(verdict)]);'
            text = after(
                text,
                decided,
                """
    packTime.decision(record, data, in.packedDeclaration, decl,
                      verdict == vp::Verdict::DeclarationChanged, verdict == vp::Verdict::Skip);""",
            )
        if slots and stem == 'RouteStereoDraw':
            text = classic_slots(text)
        if stem == 'TimedCalls':
            text = after(
                text,
                '*slot = g_stub;',
                """
        if (g_spec[index].address == 0x0070C0B0) {
            render_cost::book.enterScene(g_calls.Depth(), render_cost::stamp());
        }""",
            )
            text = after(
                text,
                'void __cdecl Exit(UInt32* room) {',
                """
    if (render_cost::book.depth == g_calls.Depth()) {
        render_cost::book.exitScene(g_calls.Depth(), render_cost::stamp());
    }""",
            )
        (out / (stem + '.cpp')).write_text(text)
    step = out / 'StepHooks.cpp'
    step.write_text(
        after(
            step.read_text(),
            'void __fastcall Step(void* main, void*) {',
            """
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    render_cost::step(now.QuadPart * 100ULL, censusLog);""",
        )
    )
    if slots:
        step.write_text(
            after(
                step.read_text(),
                'LARGE_INTEGER now;',
                '\n    render_cost::flushPacks(censusLog);\n    render_cost::flushSlots(censusLog);',
            )
        )


def add_states(code, expected=30):
    prefixes = (
        'SetVertexShaderConstant',
        'SetPixelShaderConstant',
        'Draw',
        'SetTexture(',
        'SetSamplerState',
        'SetRenderState',
        'SetStreamSource',
        'SetIndices',
        'SetVertexDeclaration',
    )

    def insert(match):
        index = next((i for i, name in enumerate(prefixes) if match[1].startswith(name)), len(prefixes))
        return match[0] + f'render_cost::State<{index}> cost(m_iApiTicks,m_uiApiDedupe,m_uiApiStateCalls);\n    '

    pattern = r'^HRESULT VulkanDevice::(\w+\()[^{};]+\{\s*(?=API_TIMER;)'
    result, count = re.subn(pattern, insert, code, flags=re.MULTILINE)
    if count != expected or code.count('API_TIMER;') != count:
        raise ValueError(f'expected {expected} unique API timers, found {count}')
    return result


def link(command, replacements, out):
    direct = {}
    archives = []
    for obj, new in replacements.items():
        match = re.match(r'CMakeFiles/(NiMain|BSShader|NiDX9Renderer|RHI)\.dir/', obj)
        if match:
            archives.append((f'lib{match[1]}.a', new))
        else:
            direct[obj] = new
    args = combat.link_args(command, direct, out)
    for lib, new in archives:
        if args.count(lib) != 1:
            raise ValueError(f'unexpected link inputs for {lib}')
        args.insert(args.index(lib), new)
    return args


def native(out):
    fork = REPO.parent / 'viblivion'
    root = fork / 'build/linux'
    if subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=fork, text=True).strip() != combat.REVISION:
        raise ValueError('check the fork revision')
    commands = subprocess.check_output(['ninja', '-t', 'commands', 'Oblivion'], cwd=root, text=True).splitlines()
    out.mkdir(parents=True, exist_ok=False)
    replacements = {}
    for name in ['FpsUnlock.cpp', 'TESShared/TESScriptCompiler.cpp', *NATIVE]:
        path = fork / 'src' / name
        code = decorate(path, NATIVE[name]) if name in NATIVE else combat.checked_source(path.read_bytes(), name)
        if name == FRONT:
            code = add_states(code)
        if name.endswith('/NiDX9Renderer.cpp'):
            code = shader_calls(code)
        if name == 'FpsUnlock.cpp':
            code = after(
                code,
                's_aiMarks[aiMark] = Now();',
                r"""
    if (!aiMark) {
        timespec ts{};
        render_cost::flushSlots([](const char* fmt, auto... args) {
            fprintf(stderr, fmt, args...);
            fputc('\n', stderr);
        });
        render_cost::flushStates();
        clock_gettime(CLOCK_MONOTONIC, &ts);
        render_cost::step(ts.tv_sec * 1000000000ULL + ts.tv_nsec, [](const char* fmt, auto... args) {
            fprintf(stderr, fmt, args...);
            fputc('\n', stderr);
        });
    }""",
            )
            code = '#include <ctime>\n' + code
        (cmd,) = (c for c in commands if c.endswith(f' -c {path}'))
        obj = out / (path.stem + '.o')
        args, original = combat.compile_args(cmd, str(obj))
        args[1:1] = ['-I', str(path.parent), '-include', str(HERE / 'RenderStates.h')]
        subprocess.run(args, cwd=root, input=code, text=True, check=True)
        replacements[original] = str(obj)
    subprocess.run(link(commands[-1], replacements, str(out / 'OblivionRender')), cwd=root, check=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--classic-source', type=Path)
    parser.add_argument('--slots', action='store_true')
    args = parser.parse_args()
    if args.classic_source:
        classic(args.classic_source, args.out, args.slots)
    else:
        native(args.out.resolve())
