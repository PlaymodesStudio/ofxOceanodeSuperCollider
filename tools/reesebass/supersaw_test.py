#!/usr/bin/env python3
"""SuperSaw start phase.   supersaw_test.py <work dir>
 1. Default path: with its random phases replaced by the same constants, the new def must null
    against the def of the last commit (LFSaw oscillators).
 2. Fixed mode: two notes started by a gate cable at times that are not block-aligned must begin
    identically; in Random mode they must not.
"""
import sys, pathlib, re
import numpy as np
from common import *
work = pathlib.Path(sys.argv[1]); work.mkdir(parents=True, exist_ok=True)
SRC = 'Source/Analog/supersaw.scd'
PH = [0.31, 1.27, 0.84, 1.93, 0.05, 1.5, 0.66]
ok = True

old = git_old('synthdefs/' + SRC); k = iter(PH)
old, cnt = re.subn(r'\{Rand\(0,2\)\}\.dup\(n\)', lambda m: '%s.dup(n)' % next(k), old); assert cnt == 7
new = (ROOT / 'synthdefs' / SRC).read_text()
assert 'TRand.kr(0, 2, T2K.kr(rst[c]))' in new
new = new.replace('TRand.kr(0, 2, T2K.kr(rst[c]))', '%s[k]' % PH)
for n in (1, 2):
    a, _ = build(work, SRC, n, old, 'SuperSawOld'); b, _ = build(work, SRC, n, new, 'SuperSawNew')
    for case, kw in {'default': dict(pitch=40, levels=1), 'wide': dict(pitch=67.3, levels=1, detune=1, mix=1, vibf=5, viba=0.4, tremf=3, trema=0.5)}.items():
        s = Score().load(a, b)
        s.new(0, 'SuperSawOld%d' % n, 1000, out=0, **kw).new(0, 'SuperSawNew%d' % n, 1001, out=n, **kw)
        x = s.render(work / 'null.wav', 2.0, 2 * n)
        # LFSaw computes one sample when it is created, so the HPF after the saws starts from another
        # first sample: the two differ while that start transient decays, then only by rounding
        q = SR // 4
        ref, diff, start = rms(x[:n, q:].ravel()), rms((x[:n, q:] - x[n:, q:]).ravel()), rms((x[:n, :q] - x[n:, :q]).ravel())
        print(f'null n={n} {case:8s} level {db(ref):6.1f} dB   difference after 250 ms {db(diff) - db(ref):7.1f} dB   (first 250 ms {db(start) - db(ref):.1f} dB)')
        ok &= ref > 0.05 and db(diff) - db(ref) < -90

H = helpers(work); d, _ = build(work, SRC, 1)
T1, T2 = 0.1 + 37 / SR, 1.1 + 1013 / SR   # neither on a 64-sample block
for mode, name in ((0, 'Random'), (1, 'Fixed')):
    for spread in ((1,) if mode == 0 else (1, 0)):
        s = Score().load(H, d).new(0, 'RBTwoGates', 900, out=16, t1=T1, t2=T2, level=0.2)   # a quiet gate resets too
        s.new(0, 'SuperSaw1', 1000, out=0, pitch=33, levels=1, phasemode=mode, phasespread=spread).cable(0, 1000, 'reset', 16)
        x = s.render(work / f'notes{mode}.wav', 2.0, 1)[0]
        i1, i2 = round(T1 * SR), round(T2 * SR)
        a, b = x[i1:i1 + SR // 4], x[i2:i2 + SR // 4]
        m = SR // 10   # the HPF after the saws remembers the note before for some ms
        d0, d1 = db(rms(a[:m] - b[:m])) - db(rms(a[:m])), db(rms(a[m:] - b[m:])) - db(rms(a[m:]))
        print(f'{name:6s} spread {spread}: second note vs first  first 100 ms {d0:7.1f} dB, 100..250 ms {d1:7.1f} dB, peak of the first 5 ms {np.max(np.abs(a[:240])):.2f}')
        ok &= (d1 < -80) if mode == 1 else (d1 > -20)
# cost of the default path: 16 channels, 60 s, old (LFSaw) against new
import time
a, _ = build(work, SRC, 16, git_old('synthdefs/' + SRC), 'SuperSawOld'); b, _ = build(work, SRC, 16)
cost = {}
for name, path in (('SuperSawOld16', a), ('SuperSaw16', b)):
    best = 1e9
    for rep in range(3):
        s = Score().load(path)
        for k in range(4): s.new(0, name, 1000 + k, out=0, pitch=[30 + j for j in range(16)], levels=[1] * 16)
        t = time.time(); s.render(work / 'cpu.wav', 60.0, 16); best = min(best, time.time() - t)
    cost[name] = best
print('64 voices (4 synths x 16 channels), 60 s: old %.2f s, new %.2f s to render (%.1f%% / %.1f%% of real time)' % (cost['SuperSawOld16'], cost['SuperSaw16'], cost['SuperSawOld16'] / 0.6, cost['SuperSaw16'] / 0.6))
print('OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
