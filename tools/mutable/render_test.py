#!/usr/bin/env python3
"""Mutable Instruments SynthDefs (synthdefs/*/Mutable): compile each for 1 and 4 channels with the
bundled sclang, NRT render it with a gate / input, check every channel is finite and not silent.
Needs mi-UGens in ~/Library/Application Support/SuperCollider/Extensions/mi-UGens.
  python3.13 tools/mutable/render_test.py <work dir>"""
import sys, pathlib, subprocess, math
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/flutepro'))
import sc
MI = pathlib.Path.home() / 'Library/Application Support/SuperCollider/Extensions/mi-UGens'
sc.PLUGINS = '/Applications/SuperCollider.app/Contents/Resources/plugins:' + str(MI)

def run(work, body):
    work.mkdir(parents=True, exist_ok=True)
    (work / 'run.scd').write_text(body + '\n"COMPILED_OK".postln;\n0.exit;\n')
    (work / 'config.yaml').write_text('includePaths:\n'
        f'    - {ROOT}/sclang/SCClassLibrary\n    - {ROOT}/synthdefs/Oceanode\n    - "{MI}/Classes"\n'
        'excludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')
    home = work / 'home'; home.mkdir(exist_ok=True)
    r = subprocess.run([str(sc.SCLANG), '-l', str(work / 'config.yaml'), str(work / 'run.scd')], capture_output=True,
                       text=True, timeout=600, stdin=subprocess.DEVNULL, env={'HOME': str(home), 'PATH': '/usr/bin:/bin'})
    errors = [l for l in r.stdout.splitlines() if l.startswith('ERROR') and 'Class extension for nonexistent' not in l]
    if 'COMPILED_OK' not in r.stdout or errors: raise RuntimeError(r.stdout[-3000:])

# source, name, controls (name -> value, per channel the same), needs input, gate control
CASES = [
    ('Source/Mutable/miPlaits.scd', 'MiPlaits', dict(engine=11, amp=1), False, 'gate'),
    ('Source/Mutable/miPlaits.scd', 'MiPlaits', dict(engine=0, lpgmode=1, amp=1), False, 'gate'),
    ('Source/Mutable/miBraids.scd', 'MiBraids', dict(model=28, amp=1, decim=4, bits=2), False, 'gate'),
    ('Source/Mutable/miElements.scd', 'MiElements', dict(amp=1), False, 'gate'),
    ('Source/Mutable/miOmi.scd', 'MiOmi', dict(amp=1, fm1=0.4), False, 'gate'),
    ('Effect/Mutable/miClouds.scd', 'MiClouds', dict(transpose=7, mix=1), True, None),
    ('Effect/Mutable/miVerb.scd', 'MiVerb', dict(time=0.9, mix=0.6), True, None),
    ('Effect/Mutable/miMu.scd', 'MiMu', dict(gain=4), True, None),
    ('Effect/Mutable/miWarps.scd', 'MiWarps', dict(osc=1, algo=2.5), True, None),
    ('Modulation/Mutable/miTides.scd', 'MiTides', dict(hz=3), False, None),
    ('Modulation/Mutable/miGrids.scd', 'MiGrids', dict(bpm=180, bddens=0.7, sddens=0.7, hhdens=0.7), False, None),
]

def main(work):
    work = pathlib.Path(work).resolve(); fails = 0
    built = {}
    for src, name, ctl, needs_in, gate in CASES:
        for n in (1, 4):
            key = (src, n)
            if key not in built:
                out = work / f'{name}{n}'
                run(out, f'"{ROOT}/synthdefs/Oceanode/mainDefinitions.scd".load;\nd = "{out}/exact";\nFile.mkdir(d);\n'
                         f'~useExactSynthCreator.({n});\n"{ROOT / "synthdefs" / src}".load;')
                built[key] = next((out / 'exact').rglob(f'{name}{n}.scsyndef'))
            defpath = built[key]
            msgs = [sc.message('/d_recv', defpath.read_bytes())]
            # input: a saw on bus 16..16+n, from a source synth; Warps also gets a modulator on 32
            score = sc.bundle(0, msgs)
            args = ['out', 0]
            if needs_in:
                src_def = work / 'src.scsyndef'
                if not src_def.exists():
                    run(work / 'srcdef', f'SynthDef(\\src, {{ |o=16, n=1| Out.ar(o, Saw.ar([110, 165, 220, 275] * LFNoise1.kr(1).range(0.9, 1.1)) * 0.3) }}).writeDefFile("{work}");')
                score += sc.bundle(0, [sc.message('/d_recv', src_def.read_bytes()), sc.message('/s_new', 'src', 999, 0, 0, 'o', 16),
                                       sc.message('/s_new', 'src', 998, 0, 0, 'o', 32)])
                args += ['in', 16, 'in2', 32]
            # array controls get a value per channel, as the app sends them (/n_set sets only the first)
            setn = lambda k, v: sc.message('/n_setn', 1000, k, n, *([float(v)] * n))
            score += sc.bundle(0, [sc.message('/s_new', name + str(n), 1000, 1, 0, *args)] + [setn(k, v) for k, v in ctl.items()])
            if gate:
                for t in (0.1, 0.6, 1.1, 1.6):
                    score += sc.bundle(t, [setn(gate, 0.8)])
                    score += sc.bundle(t + 0.25, [setn(gate, 0.0)])
            score += sc.bundle(2.5, [sc.message('/c_set', 0, 0)])
            x, c, sr = sc.render(score, work / f'{name}{n}_{len(ctl)}.wav', n)
            chans = [x[j::c] for j in range(c)]
            ok = True; desc = []
            for j, ch in enumerate(chans):
                finite = all(math.isfinite(v) for v in ch)
                rms = math.sqrt(sum(v * v for v in ch) / len(ch)) if finite else float('nan')
                peak = max(abs(v) for v in ch) if finite else float('nan')
                desc.append(f'{rms:.3f}/{peak:.2f}')
                if not finite or rms < 1e-4 or peak > 4: ok = False
            fails += not ok
            print(('ok  ' if ok else 'FAIL'), f'{name}{n}', ' '.join(f'{k}={v}' for k, v in ctl.items()), '| rms/peak', ' '.join(desc))
    print('failures:', fails)
    return fails

if __name__ == '__main__':
    sys.exit(1 if main(sys.argv[1]) else 0)
