#!/usr/bin/env python3
"""Audit of the Source/Sync oscillators against an ideal hard-synced saw.

Renders each def (n = 1) offline at a few master pitches / sync ratios and a ratio sweep, and
measures: aliasing (energy off the master's harmonics), how close the harmonic spectrum is to an
exactly synced saw at the same master / slave frequencies, level, DC.
Reference: MorphOsc (OceanodeAnalog) as a synced saw (skew 1), the BLEP-corrected sync.
  python3 tools/hardsync/hardsync_test.py
"""
import sys, pathlib, math
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'reesebass'))
import common as C
from common import sc
ROOT = C.ROOT
ANALOG = ROOT / 'ugens/OceanodeAnalog'
C.UGENS.append(ANALOG)
sc.PLUGINS += ':' + str(ANALOG)
WORK = pathlib.Path(__file__).resolve().parent / 'renders'
SR = C.SR


def ref_defs():
    d = WORK / 'refdefs'; d.mkdir(parents=True, exist_ok=True)
    C._run(WORK / 'ref_run', f'''d = "{d}";
SynthDef(\\RefMorphSync, {{
    var f0 = \\f0.kr(130, 1/30), r = \\ratio.kr(2, 1/30);
    Out.ar(0, LeakDC.ar(MorphOsc.ar(f0 * r, 0, 1, 0, 0.5, 1, f0), 0.9995) * 0.5);
}}).writeDefFile(d);''')
    return d


def ideal(f0, r, n):
    """Exactly synced saw (slave phase reset at each master cycle), band-limited by additive synthesis."""
    N = 1 << 16
    ph = np.arange(N) / N                           # master phase
    one = 2 * ((ph * r) % 1.0) - 1                  # slave saw over one master period
    one -= one.mean()
    X = np.fft.rfft(one) / N
    t = np.arange(n) / SR
    y = np.zeros(n)
    for k in range(1, int(20000 / f0) + 1):
        y += 2 * np.abs(X[k]) * np.cos(2 * np.pi * k * f0 * t + np.angle(X[k]))
    return y


def harmonics(x, f0, kmax):
    w = np.blackman(len(x)); S = np.abs(np.fft.rfft(x * w)); f = np.fft.rfftfreq(len(x), 1 / SR)
    P = S ** 2
    on = np.zeros_like(P, dtype=bool); amps = []
    df = f[1]
    for k in range(1, kmax + 1):
        fk = k * f0
        if fk > 16000: break
        m = np.abs(f - fk) <= max(4 * df, 0.0005 * fk); on |= m; amps.append(math.sqrt(P[m].sum()))
    on |= (f < 15) | (f > 16000)
    off = P[~on].sum(); tot = P.sum() + 1e-30
    return np.array(amps), 10 * math.log10(off / tot + 1e-15)


def compare(x, f0, r):
    """(alias dB, spectral match 0..1 vs the ideal synced saw, rms, dc)"""
    kmax = int(20000 / f0)
    a, alias = harmonics(x, f0, kmax)
    b, _ = harmonics(ideal(f0, r, len(x)), f0, kmax)
    m = min(len(a), len(b))
    la, lb = C.db(a[:m] + 1e-9), C.db(b[:m] + 1e-9)
    la -= la.max(); lb -= lb.max()
    la, lb = np.maximum(la, -60), np.maximum(lb, -60)
    err = float(np.sqrt(np.mean((la - lb) ** 2)))   # dB RMS distance of the harmonic envelope
    return alias, err, C.rms(x), float(np.mean(x))


def midi(f): return 69 + 12 * math.log2(f / 440)


DEFS = {   # name: (source, settings(f0, r))
    'HardSync':        ('Source/Sync/HardSync.scd',        lambda f0, r: dict(pitch=midi(f0), ratio=r)),
    'HardSyncPulse':   ('Source/Sync/HardSyncPulse.scd',   lambda f0, r: dict(pitch=midi(f0), ratio=r, prelpf=2000, preq=1)),
    'HardSyncBLSaw':   ('Source/Sync/HardSyncBLSaw.scd',   lambda f0, r: dict(syncpitch=midi(f0), sawpitch=midi(f0 * r))),
    'HardSyncBLPulse': ('Source/Sync/HardSyncBLPulse.scd', lambda f0, r: dict(syncpitch=midi(f0), pulsepitch=midi(f0 * r))),
    'SyncSaw':         ('Source/Sync/SyncSaw.scd',         lambda f0, r: dict(pitch=midi(f0), synchz=f0 * r, levels=1)),
    'RefMorphSync':    (None,                               lambda f0, r: dict(f0=f0, ratio=r)),
}
CASES = [(130.81, 2.5), (130.81, 5.3), (261.63, 3.7), (523.25, 7.7), (1046.5, 4.4)]


def main():
    WORK.mkdir(parents=True, exist_ok=True)
    ref = ref_defs()
    paths = {}
    for name, (src, _) in DEFS.items():
        paths[name] = C.build(WORK / 'build', src, 1)[0] if src else ref / (name + '.scsyndef')
    print('%-16s %-14s %9s %9s %7s %7s' % ('def', 'f0 x ratio', 'alias dB', 'shape dB', 'rms', 'dc'))
    for name, (src, kw) in DEFS.items():
        for f0, r in CASES:
            s = C.Score().load(paths[name])
            s.new(0, name + ('1' if src else ''), 1000, out=0, **kw(f0, r))
            x = s.render(WORK / f'{name}_{int(f0)}_{r}.wav', 1.3)[0][int(0.25 * SR):]
            a, e, rm, dc = compare(x, f0, r)
            print('%-16s %6.0f x %-5.1f %9.1f %9.1f %7.3f %7.3f' % (name, f0, r, a, e, rm, dc))
        # ratio sweep 1 -> 8 over 3 s at 110 Hz: worst alias over 85 ms windows, and the master period's stability
        f0 = 110.0
        s = C.Score().load(paths[name]); s.new(0, name + ('1' if src else ''), 1000, out=0, **kw(f0, 1.0))
        steps = 300
        for i in range(steps + 1):
            s.set(0.2 + 3.0 * i / steps, 1000, **kw(f0, 1 + 7 * i / steps))
        x = s.render(WORK / f'{name}_sweep.wav', 3.4)[0]
        win = 4096; worst = -200
        for st in range(int(0.3 * SR), int(3.1 * SR) - win, win // 2):
            _, al = harmonics(x[st:st + win], f0, int(20000 / f0)); worst = max(worst, al)
        print('%-16s sweep 1..8 @110 Hz: worst alias %.1f dB, peak %.2f' % (name, worst, float(np.max(np.abs(x)))))
        print()


if __name__ == '__main__':
    main()
