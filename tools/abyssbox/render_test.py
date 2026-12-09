#!/usr/bin/env python3
"""AbyssBox against ABYSS: the 21 factory sounds through the original engine and through the port.

    python3.14 tools/abyssbox/render_test.py <path to a clone of github.com/Tentacletunes/abyss> [work folder]

1. kernel   AbyssKernel.h on the host at the original rate against the original engine, modulation off:
            the non-chaotic sounds must match sample for sample (correlation), all within a few dB per band.
2. synthdef AbyssBoxVoice (with its drive and clipper) in scsynth at 48 kHz, with the converted snapshots'
            values, against the original's output with its delays and reverb off: third-octave bands.
3. delays   the same through AbyssBoxDelays1 against the original with its delays on.
4. reverb   the same through AbyssBoxReverb1 too, against the original with delays and reverb on.
Not covered: the LFOs, envelopes and routes of the snapshots (shared Mod* synths; node_test.py checks
their values on the node), the node in the app.
"""
import json, pathlib, re, subprocess, sys
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/flutepro'))
import sc
ABYSS = pathlib.Path(sys.argv[1]).resolve()
WORK = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else '/tmp/abyssbox_test').resolve()
WORK.mkdir(parents=True, exist_ok=True)
FS = 24e6 / 544
sc.PLUGINS = '/Applications/SuperCollider.app/Contents/Resources/plugins:' + str(ROOT / 'ugens/OceanodeAbyss')

def run(*cmd, **kw): return subprocess.run([str(c) for c in cmd], check=True, capture_output=True, text=True, **kw)
gen = WORK / 'gen'; gen.mkdir(exist_ok=True)
run(sys.executable, '-I', ABYSS / 'tools/gen_tables.py', gen / 'abyss_tables.h')
run('cc', '-O2', '-w', f'-I{gen}', f'-I{ABYSS}/firmware/dsp', ROOT / 'tools/abyssbox/reference.c', '-o', WORK / 'reference')
run('c++', '-std=c++17', '-O2', f'-I{ROOT}/ugens/OceanodeAbyss', ROOT / 'tools/abyssbox/kernel_test.cpp', '-o', WORK / 'kernel_test')

def compile_defs():
    (WORK / 'run.scd').write_text(f'"{ROOT}/synthdefs/Defaults/AbyssBox/abyssBox.scd".load;\n"COMPILED_OK".postln;\n0.exit;\n')
    (WORK / 'config.yaml').write_text('includePaths:\n' f'    - {ROOT}/sclang/SCClassLibrary\n' f'    - {ROOT}/ugens/OceanodeAbyss\n'
                                      'excludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')
    home = WORK / 'home'; home.mkdir(exist_ok=True)
    r = subprocess.run([str(sc.SCLANG), '-l', str(WORK / 'config.yaml'), str(WORK / 'run.scd')], capture_output=True, text=True,
                       timeout=900, stdin=subprocess.DEVNULL, env={'HOME': str(home), 'PATH': '/usr/bin:/bin'})
    errors = [l for l in r.stdout.splitlines() if l.startswith('ERROR') and 'Class extension for nonexistent' not in l]
    if 'COMPILED_OK' not in r.stdout or errors: raise SystemExit(r.stdout[-4000:])
    return ROOT / 'synthdefs/Defaults/AbyssBox/CompiledSynthdefs/AbyssBox'
DEFS = compile_defs()
print('SynthDefs compiled:', len(list(DEFS.glob('*.scsyndef'))), 'files in', DEFS)

data = (ROOT / 'src/nodes/boxSynths/abyssBox/scAbyssBoxData.h').read_text()
controls, factory = [json.loads(x) for x in re.findall(r'R"ABYSS\((.*?)\)ABYSS"', data, re.S)]
SCNAME = {c['name']: c['sc'] for c in controls}

def bands(x, sr):
    n = len(x); X = np.abs(np.fft.rfft(x * np.hanning(n))) ** 2 / n; f = np.fft.rfftfreq(n, 1 / sr)
    edges = 40 * 2 ** (np.arange(0, 27) / 3.0)
    return np.array([10 * np.log10(X[(f >= a) & (f < b)].sum() / sr + 1e-12) for a, b in zip(edges[:-1], edges[1:])])
def compare(a, b, rate):
    a = a[int(0.5 * FS):int(3.8 * FS)]; b = b[int(0.5 * rate):int(3.8 * rate)]
    ba, bb = bands(a, FS), bands(b, rate); m = ba > ba.max() - 40
    d = (bb - ba)[m]
    return 20 * np.log10(a.std() + 1e-9), 20 * np.log10(b.std() + 1e-9), np.abs(d).mean(), np.abs(d).max()
def reference(k, mode):
    run(WORK / 'reference', k, mode, WORK / 'v.f32', WORK / 'o.f32', 45, WORK / 'p.txt')
    return np.fromfile(WORK / 'v.f32', dtype=np.float32), np.fromfile(WORK / 'o.f32', dtype=np.float32)

def synthdef(preset, delays, reverb=False):
    v, x = preset['values'], preset['extras']
    args = []
    for name, value in v.items(): args += [SCNAME[name], float(value)]
    args += ['polygain', 1.0]   # (the reference plays one voice)
    args += ['pitch', 45.0, 'gatebus', 20, 'vca', 0.0, 'voice', 0, 'out', 16 if delays else 0,
             'drive_on', 1.0, 'dtype', float(x['Drive_Type']), 'drive', float(x['Drive']), 'dtone', float(x['Drive_Tone']),
             'dmix', float(x['Drive_Mix']), 'clip', 0.0 if delays else 1.0,
             'mpitch', 900, 'mosc2', 900, 'mcut', 900, 'mres', 900, 'mfm', 900, 'mxmod', 900, 'mchaos', 900, 'mnoise', 900,
             'mlevel', 900, 'mamp', 900, 'vis', 950]
    first = [sc.message('/d_loadDir', str(DEFS))]
    notes = [sc.message('/s_new', 'AbyssBoxVoice', 1000, 0, 0, *args)]
    if delays:
        notes.append(sc.message('/s_new', 'AbyssBoxDelays1', 1001, 1, 0, 'in', 16, 'out', 18 if reverb else 0, 'on', 1.0,
            'clip', 0.0 if reverb else 1.0,
            'mix', float(x['Delays_Mix']), 'mode', float(x['Delay_Routing']), 'xfb', float(x['Delay_Cross_Feedback']),
            'tone', float(x['Delay_Tone']),
            'time1', float(x['Delay_1_Time']), 'fb1', float(x['Delay_1_Feedback']), 'wobble1', float(x['Delay_1_Wobble']), 'pan1', 0.0,
            'time2', float(x['Delay_2_Time']), 'fb2', float(x['Delay_2_Feedback']), 'wobble2', float(x['Delay_2_Wobble']), 'pan2', 0.0))
    if reverb:
        notes.append(sc.message('/s_new', 'AbyssBoxReverb1', 1002, 1, 0, 'in', 18, 'out', 0, 'on', 1.0, 'clip', 1.0,
            'mix', float(x['Reverb_Mix']), 'size', float(x['Reverb_Size']), 'tone', float(x['Reverb_Tone']),
            'mod', float(x['Reverb_Mod']), 'shimmer', float(x['Reverb_Shimmer'])))
    score = sc.bundle(0, first) + sc.bundle(0.05, notes) + sc.bundle(4.2, [sc.message('/c_set', 0, 0.0)])
    samples, ch, sr = sc.render(score, WORK / 'box.wav', 1)
    return np.array(samples, dtype=np.float32)[int(0.05 * sr):], sr

fail = 0
print('\n1. kernel (host, original rate), modulation, noise and chaos off')
for k, preset in enumerate(factory):
    a, _ = reference(k, 0)
    run(WORK / 'kernel_test', WORK / 'p.txt', 45, WORK / 'k.f32')
    b = np.fromfile(WORK / 'k.f32', dtype=np.float32)
    ra, rb, mean, worst = compare(a, b, FS)
    n = 4096; i = int(0.3 * FS)
    corr = np.corrcoef(a[i:i + n], b[i:i + n])[0, 1] if a[i:i + n].std() > 1e-6 else 1.0
    ok = abs(ra - rb) < 1.0 and (corr > 0.99 or mean < 1.5)
    fail += not ok
    print(f"  {preset['name']:18s} level {ra:6.1f} / {rb:6.1f} dB  bands off by {mean:4.1f} mean {worst:4.1f} max dB  correlation {corr:+.3f}  {'ok' if ok else 'DIFFERS'}")
for title, mode, delays in [('2. SynthDef voice + drive (scsynth, 48 kHz), noise and chaos on, modulation off', 3, False),
                            ('3. the same through the delays', 4, True),
                            ('4. the same through the delays and the reverb (level, bands; a long tail: looser)', 5, True)]:
    print('\n' + title)
    for k, preset in enumerate(factory):
        if delays and not preset['extras']['Delays_On']: continue
        _, a = reference(k, mode)
        b, sr = synthdef(preset, delays, mode == 5)
        ra, rb, mean, worst = compare(a, b, sr)
        ok = abs(ra - rb) < (3.0 if mode == 5 else 2.0) and mean < (4.0 if mode == 5 else 3.0)
        fail += not ok
        print(f"  {preset['name']:18s} level {ra:6.1f} / {rb:6.1f} dB  bands off by {mean:4.1f} mean {worst:4.1f} max dB  {'ok' if ok else 'DIFFERS'}")
print('\nFAILED: %d' % fail if fail else '\nall within tolerance')
sys.exit(1 if fail else 0)
