#!/usr/bin/env python3
"""A/B against real recordings: compare.py <work> <refs dir> <out dir>
<refs dir> holds 48 kHz mono float WAVs (ffmpeg -ac 1 -ar 48000 -c:a pcm_f32le) of these Wikimedia Commons files,
named as in PAIRS: human = "Human fart.wav" (CC BY-SA 4.0), clement = "Flatulence de Clément.ogg" (CC BY-SA 4.0),
avk = "Fart (avk).wav" (CC0), jjzh = "Flatulences 03°2° JJZh.ogg" (CC BY-SA 4.0), flatus = "Flatus.wav" (CC BY-SA 3.0),
drietraps = "Menselijke wind drietraps.wav" (CC BY-SA 4.0), aimee = "Flatulence d'Aimée.ogg" (CC BY-SA 4.0).
The recordings and ab.wav are not ours to commit.
Writes ab.wav: each reference excerpt followed by the model set to imitate it, and prints both measured."""
import sys, pathlib, subprocess
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'flutepro'))
import sc
work, refs, out = map(pathlib.Path, sys.argv[1:4]); out.mkdir(parents=True, exist_ok=True)
DEF = next(sc.compile_exact(work, 'Source/PhysicalModelling/fartbox.scd', 1).rglob('FartBox1.scsyndef'))
PAIRS = [  # reference file, start, length, model hold, model controls
    ('human', 0.0, 0.43, 0.42, dict(tension=0.55, pressure=0.6, gas=0.6, irregular=0.2, liquid=0)),
    ('clement', 1.45, 0.85, 0.7, dict(tension=0.52, pressure=0.6, gas=1, irregular=0.3, liquid=0.05)),
    ('clement', 2.75, 1.9, 1.6, dict(tension=0.42, pressure=0.3, gas=1.2, irregular=0.8, liquid=0.1)),
    ('avk', 0.38, 0.52, 0.42, dict(size=0.8, tension=0.7, pressure=0.75, gas=0.8, irregular=0.2, liquid=0)),
    ('jjzh', 0.25, 1.2, 1.0, dict(tension=0.5, pressure=0.5, gas=1.5, irregular=0.7, diameter=6, liquid=0.1)),
    ('flatus', 0.1, 0.4, 0.2, dict(tension=0.5, pressure=0.6, gas=0.5, diameter=6, irregular=0.2, cheeks=0.4)),
    ('drietraps', 1.2, 0.45, 0.28, dict(size=0.75, tension=0.75, pressure=0.8, gas=0.6, irregular=0.1, liquid=0)),
    ('aimee', 0.1, 1.0, 0.85, dict(size=0.75, tension=0.75, pressure=0.7, gas=2, irregular=1, liquid=0.2, turbulence=0.6)),
]
score = sc.bundle(0, [sc.message('/d_load', str(DEF))]); t = 0.05; spans = []
for i, (ref, a, ln, hold, kw) in enumerate(PAIRS):
    args = [x for k, v in dict(gate=0, levels=1, **kw).items() for x in (k, float(v))]
    score += sc.bundle(t, [sc.message('/s_new', 'FartBox1', 1000 + i, 0, 0, *args)])
    score += sc.bundle(t + 0.02, [sc.message('/n_set', 1000 + i, 'gate', 1.0)]) + sc.bundle(t + 0.02 + hold, [sc.message('/n_set', 1000 + i, 'gate', 0.0)])
    score += sc.bundle(t + hold + 0.7, [sc.message('/n_free', 1000 + i)]); spans.append((t, t + hold + 0.7)); t += hold + 0.8
m, _, sr = sc.render(score + sc.bundle(t, [sc.message('/c_set', 0, 0.0)]), out / 'model.wav', 1); m = np.array(m)
def norm(x): return x / (np.max(np.abs(x)) + 1e-9) * 0.7
parts = []
for (ref, a, ln, hold, kw), (ta, tb) in zip(PAIRS, spans):
    r, _, _ = sc.read_wav(refs / (ref + '.wav')); r = np.array(r)[int(a * sr):int((a + ln) * sr)]
    parts += [norm(r), np.zeros(int(0.35 * sr)), norm(m[int(ta * sr):int(tb * sr)]), np.zeros(int(0.6 * sr))]
x = np.concatenate(parts).astype('<f4')
raw = out / 'ab.f32'; raw.write_bytes(x.tobytes())
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(sr), '-ac', '1', '-i', str(raw), '-c:a', 'pcm_f32le', str(out / 'ab.wav')], check=True); raw.unlink()
print('wrote', out / 'ab.wav', f'{len(x) / sr:.1f}s')
