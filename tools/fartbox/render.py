#!/usr/bin/env python3
"""FartBox offline renders (48 kHz mono) and checks.
  render.py <work> <out dir>
Compiles synthdefs/Source/PhysicalModelling/fartbox.scd for 1 channel with the bundled sclang,
renders a set of characters with scsynth -N and checks: finite, bounded, silent after the gate.
"""
import sys, pathlib, math
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'flutepro'))
import sc
work, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
D = sc.compile_exact(work, 'Source/PhysicalModelling/fartbox.scd', 1)
DEF = next(D.rglob('FartBox1.scsyndef'))
def new(t, node, **kw): return sc.bundle(t, [sc.message('/s_new', 'FartBox1', node, 0, 0, *[x for k, v in kw.items() for x in (k, float(v))])])
def setp(t, node, **kw): return sc.bundle(t, [sc.message('/n_set', node, *[x for k, v in kw.items() for x in (k, float(v))])])
def end(t): return sc.bundle(t, [sc.message('/c_set', 0, 0.0)])

CHARS = {   # name: (hold seconds, controls)
    'default':   (3.0, {}),
    'short_dry': (0.5, dict(tension=0.6, pressure=0.8, gas=0.5, liquid=0, cheeks=0.2)),
    'squeaker':  (3.0, dict(size=0.45, tension=0.85, pressure=0.75, gas=4, liquid=0, irregular=0.25, length=8)),
    'rumble':    (3.0, dict(size=2.2, tension=0.2, pressure=0.45, gas=3, diameter=8, length=40, cheeks=0.7)),
    'wet':       (3.0, dict(tension=0.35, pressure=0.55, liquid=0.9, solids=0.3, gas=3)),
    'chunky':    (3.0, dict(tension=0.4, pressure=0.7, solids=1, liquid=0.5, gas=4)),
    'helium':    (2.0, dict(density=0.25, tension=0.6, pressure=0.7)),
    'extreme':   (2.0, dict(size=0.3, tension=1, pressure=1, gas=60, solids=1, liquid=1, turbulence=1, irregular=1, density=0.2, diameter=1, length=4, cheeks=0)),
    'held_in':   (1.0, dict(tension=1, pressure=0.3)),
}
ok = True
score = sc.bundle(0, [sc.message('/d_load', str(DEF))]); t = 0.05; spans = {}
for i, (name, (hold, kw)) in enumerate(CHARS.items()):
    score += new(t, 1000 + i, gate=0, levels=1, **kw) + setp(t + 0.05, 1000 + i, gate=1) + setp(t + 0.05 + hold, 1000 + i, gate=0)
    score += sc.bundle(t + hold + 0.9, [sc.message('/n_free', 1000 + i)])
    spans[name] = (t + 0.05, t + 0.05 + hold); t += hold + 1.0
x, _, sr = sc.render(score + end(t), out / 'characters.wav', 1); x = np.array(x)
print('finite', np.all(np.isfinite(x)), 'peak %.3f' % np.max(np.abs(x)))
ok &= bool(np.all(np.isfinite(x))) and np.max(np.abs(x)) <= 1.0
for name, (a, b) in spans.items():
    seg = x[int(a * sr):int(b * sr)]; tail = x[int((b + 0.5) * sr):int((b + 0.85) * sr)]
    env = np.abs(seg); thr = 0.02
    on = np.nonzero(env > thr)[0]; dur = (on[-1] - on[0]) / sr if len(on) else 0
    print(f'{name:10s} rms {np.sqrt(np.mean(seg**2)):.3f} peak {np.max(env):.3f} sounding {dur:.2f}s tail {np.max(np.abs(tail)):.5f}')
    if np.max(np.abs(tail)) > 1e-3: ok = False; print('   NOT SILENT after the gate')
print('OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
