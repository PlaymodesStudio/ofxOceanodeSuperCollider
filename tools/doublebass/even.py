#!/usr/bin/env python3
"""(needs numpy: run with a Python that has it) Every semitone E1..G3 plucked at one strength: level and h1..h6 per note (jumps between neighbours = body peaks).
  python3 even.py <out dir> [pluck pos] [semitone step] [finger ms]"""
import pathlib, sys, math
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import render, sc
NAMES = ['C', 'Cs', 'D', 'Ds', 'E', 'F', 'Fs', 'G', 'Gs', 'A', 'As', 'B']
def nm(n): return NAMES[n % 12] + str(n // 12 - 1)
out = pathlib.Path(sys.argv[1])
PP = float(sys.argv[2]) if len(sys.argv) > 2 else None      # optional Pluck Pos
STEP = int(sys.argv[3]) if len(sys.argv) > 3 else 1
notes = list(range(28, 56, STEP))
cases = [(f'even_{nm(n)}', 'bassTest', n, 1.5, 2.2, dict(vel=0.8, **({'ppos': PP} if PP else {}), **({'pwidth': float(sys.argv[4])} if len(sys.argv) > 4 else {}))) for n in notes]
files = render.render(out, extra=cases)
import numpy as np
for f in files:
    x, ch, sr = sc.read_wav(f); x = np.array(x)
    n = notes[files.index(f)]; f0 = 440 * 2 ** ((n - 69) / 12)
    on = int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max())); seg = x[on + int(0.05 * sr): on + int(0.05 * sr) + int(0.4 * sr)]
    S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 8 * len(seg))); fr = np.fft.rfftfreq(8 * len(seg), 1 / sr)
    h = [S[(fr > f0 * k * 0.97) & (fr < f0 * k * 1.03)].max() for k in range(1, 7)]
    rms = 20 * math.log10(np.sqrt(np.mean(seg ** 2)) + 1e-9)
    print('%-4s rms %5.1f dB | h1..6 rel max: %s' % (nm(n), rms, ' '.join('%4.0f' % (20 * math.log10(v / max(h))) for v in h)))
