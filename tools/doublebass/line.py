#!/usr/bin/env python3
"""DoubleBass def offline: compiles doublebass.scd (1 channel) and renders a walking line, a slide and an arco phrase.
  python3 line.py <out dir>"""
import pathlib, sys
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import sc
WORK = pathlib.Path('/private/tmp/claude-501/s/565079025495/scratchpad/bass/def')

def score_for(f, notes, params, total):
    s = sc.bundle(0, [sc.message('/d_load', str(f))])
    args = []
    for k, v in params.items(): args += [k, float(v)]
    s += sc.bundle(0.01, [sc.message('/s_new', 'DoubleBass1', 1000, 0, 0, 'out', 0, 'pitch', float(notes[0][1]), *args)])
    for t, p, d, v in notes:      # (start s, midi, duration s, level)
        s += sc.bundle(0.1 + t, [sc.message('/n_set', 1000, 'pitch', float(p), 'gate', float(v))])
        if d is not None: s += sc.bundle(0.1 + t + d, [sc.message('/n_set', 1000, 'gate', 0.0)])
    s += sc.bundle(total, [sc.message('/c_set', 0, 0.0)])
    return s

if __name__ == '__main__':
    out = pathlib.Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
    defs = sc.compile_exact(WORK, 'Source/PhysicalModelling/doublebass.scd', 1)
    f = next(defs.rglob('DoubleBass1.scsyndef'))
    beat = 60 / 52      # the noir tempo
    walk = [(i * beat, p, beat * 0.85, v) for i, (p, v) in enumerate([(36, .8), (39, .6), (43, .7), (46, .6), (44, .85), (43, .6), (41, .7), (38, .6)])]
    sc.render(score_for(f, walk, {}, len(walk) * beat + 1.5), out / 'line_walk.wav', 1)
    slide = [(0, 36, None, .8), (1.0, 38, None, .8), (2.5, None, None, None)]
    s = sc.bundle(0, [sc.message('/d_load', str(f))])
    s += sc.bundle(0.01, [sc.message('/s_new', 'DoubleBass1', 1000, 0, 0, 'out', 0, 'pitch', 36.0, 'slide', 0.12)])
    s += sc.bundle(0.1, [sc.message('/n_set', 1000, 'gate', 0.8)])
    s += sc.bundle(1.1, [sc.message('/n_set', 1000, 'pitch', 38.0)])           # slide up a tone on the held note
    s += sc.bundle(2.6, [sc.message('/n_set', 1000, 'gate', 0.0)])
    s += sc.bundle(3.5, [sc.message('/c_set', 0, 0.0)])
    sc.render(s, out / 'line_slide.wav', 1)
    arco = [(0, 36, 2.6, .7), (2.8, 43, 2.6, .8), (5.6, 41, 3.0, .6)]
    sc.render(score_for(f, arco, {'pluck': 0, 'bow': 1, 'vibrato': 18, 'vibrate': 5, 'vibdelay': 0.5}, 9.5), out / 'line_arco.wav', 1)
    print('rendered', sorted(p.name for p in out.glob('line_*.wav')))
