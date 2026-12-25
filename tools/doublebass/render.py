#!/usr/bin/env python3
"""Renders BassVoice (and the DWG baselines) offline.
  python3 render.py <out dir> [case-filter]      -> one WAV per case
Cases: (name, def, note, seconds held, total seconds, params)."""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import sc

WORK = pathlib.Path('/private/tmp/claude-501/s/565079025495/scratchpad/bass')
def midi(n): return 440 * 2 ** ((n - 69) / 12)

def cases():
    P = {}   # BassVoice defaults
    out = []
    for nm, n in [('E1', 28), ('A1', 33), ('D2', 38), ('A2', 45), ('D3', 50), ('A3', 57)]:
        out.append(('pizz_' + nm, 'bassTest', n, 2.5, 4, dict(P, vel=0.8)))
    out.append(('dwgpluck_A1', 'dwgPluckTest', 33, 2.5, 4, {}))
    out.append(('dwgpluck_D2', 'dwgPluckTest', 38, 2.5, 4, {}))
    out.append(('arco_A1', 'bassTest', 33, 3, 4, dict(pluck=0, bow=1, vel=0.8)))
    out.append(('arco_D2', 'bassTest', 38, 3, 4, dict(pluck=0, bow=1, vel=0.8)))
    out.append(('dwgbow_A1', 'dwgBowTest', 33, 3, 4, {}))
    return out

def render(outdir, flt=None, extra=None):
    outdir = pathlib.Path(outdir); outdir.mkdir(parents=True, exist_ok=True)
    defs = sc._run(WORK, f'd = "{WORK}/defs"; File.mkdir(d);\n"{pathlib.Path(__file__).parent / "test_defs.scd"}".load;') and WORK / 'defs'
    res = []
    for name, d, note, held, total, p in (extra or cases()):
        if flt and flt not in name: continue
        p = dict(p); vel = p.pop('vel', 0.8)
        args = ['freq', float(midi(note))]
        for k, v in p.items(): args += [k, float(v)]
        score = sc.bundle(0, [sc.message('/d_load', str(defs / f'{d}.scsyndef'))])
        score += sc.bundle(0.01, [sc.message('/s_new', d, 1000, 0, 0, *args)])
        score += sc.bundle(0.1, [sc.message('/n_set', 1000, 'gate', float(vel))])
        score += sc.bundle(0.1 + held, [sc.message('/n_set', 1000, 'gate', 0.0)])
        score += sc.bundle(total, [sc.message('/c_set', 0, 0.0)])
        sc.render(score, outdir / f'{name}.wav', 1)
        res.append(outdir / f'{name}.wav')
    return res

if __name__ == '__main__':
    for f in render(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None): print('rendered', f.name)
