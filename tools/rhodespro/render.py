#!/usr/bin/env python3
"""RhodesPro offline: compiles synthdefs/Source/PhysicalModelling/rhodespro.scd for 1 channel and renders notes.
  python3 render.py <out dir>   -> rh_<note>_v<velocity>.wav"""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'doublebass'))
import sc

WORK = pathlib.Path('/private/tmp/claude-501/s/565079025495/scratchpad/rhodes')
NOTES = {'A2': 45, 'C3': 48, 'F3': 53, 'C4': 60, 'E4': 64}

def render(outdir, cases, extra=()):
    outdir = pathlib.Path(outdir); outdir.mkdir(parents=True, exist_ok=True)
    defs = sc.compile_exact(WORK, 'Source/PhysicalModelling/rhodespro.scd', 1)
    f = defs / 'RhodesPro' / 'RhodesPro1.scsyndef'
    if not f.exists(): f = next(defs.rglob('RhodesPro1.scsyndef'))
    out = []
    for name, note, vel, held, total, params in cases:
        args = ['pitch', float(note)]
        for k, v in dict(extra, **params).items(): args += [k, float(v)]
        score = sc.bundle(0, [sc.message('/d_load', str(f))])
        score += sc.bundle(0.01, [sc.message('/s_new', 'RhodesPro1', 1000, 0, 0, 'out', 0, *args)])
        score += sc.bundle(0.1, [sc.message('/n_set', 1000, 'gate', float(vel))])
        score += sc.bundle(0.1 + held, [sc.message('/n_set', 1000, 'gate', 0.0)])
        score += sc.bundle(total, [sc.message('/c_set', 0, 0.0)])
        sc.render(score, outdir / f'{name}.wav', 1); out.append(outdir / f'{name}.wav')
    return out

if __name__ == '__main__':
    cases = [(f'rh_{n}_v{int(v*100)}', NOTES[n], v, 3.5, 5, {}) for n in ('A2', 'F3', 'C4', 'E4') for v in (0.25, 0.6, 1.0)]
    for p in render(sys.argv[1], cases): print('rendered', p.name)
