#!/usr/bin/env python3
"""Measure fart recordings or renders: analyze.py <wav> [<wav> ...]   (48 kHz mono float WAVs)
Per sounding event: duration, pulse rate (median, start > end, range), periodicity (autocorrelation peak),
cycle jitter and shimmer, crest, band levels (dB of the event's total), centroid, strongest spectral peaks."""
import sys, pathlib
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'flutepro'))
import sc
BANDS = [(20, 60), (60, 120), (120, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000), (4000, 8000), (8000, 16000)]

def events(x, sr, gap=0.25, minlen=0.08):
    w = int(0.01 * sr); e = np.sqrt(np.convolve(x * x, np.ones(w) / w, 'same'))
    thr = max(np.max(e) * 0.06, 1e-4); on = e > thr; out = []; i = 0; n = len(x)
    idx = np.nonzero(on)[0]
    if not len(idx): return out
    a = idx[0]; prev = idx[0]
    for k in idx[1:]:
        if k - prev > gap * sr:
            if prev - a > minlen * sr: out.append((a, prev))
            a = k
        prev = k
    if prev - a > minlen * sr: out.append((a, prev))
    return out

def f0track(x, sr, hop=0.01, win=0.06, lo=8, hi=700):
    xl = x
    res = []
    W = int(win * sr); H = int(hop * sr)
    for a in range(0, len(x) - W, H):
        s = xl[a:a + W] * np.hanning(W)
        if np.sqrt(np.mean(s * s)) < 1e-4: res.append((0, 0)); continue
        sp = np.fft.rfft(s, 2 * W); ac = np.fft.irfft(np.abs(sp) ** 2)[:W]
        ac /= ac[0] + 1e-12
        l0, l1 = int(sr / hi), min(int(sr / lo), W - 1)
        k = l0 + int(np.argmax(ac[l0:l1])); res.append((sr / k, ac[k]))
    return np.array(res) if res else np.zeros((0, 2))

def pulses(x, sr, f):
    """peak times of the low-passed envelope, for jitter/shimmer"""
    w = max(int(sr / max(f, 20) * 0.25), 8); e = np.convolve(np.abs(x), np.hanning(w) / np.sum(np.hanning(w)), 'same')
    pk = np.nonzero((e[1:-1] > e[:-2]) & (e[1:-1] >= e[2:]) & (e[1:-1] > 0.25 * np.max(e)))[0] + 1
    keep = []
    for p in pk:
        if keep and p - keep[-1] < 0.5 * sr / max(f, 20):
            if e[p] > e[keep[-1]]: keep[-1] = p
        else: keep.append(p)
    return np.array(keep), e

def describe(x, sr, label):
    dur = len(x) / sr
    tr = f0track(x, sr); v = tr[tr[:, 1] > 0.3] if len(tr) else tr
    line = f'  {label}: {dur:.2f}s'
    if len(v) > 3:
        f = v[:, 0]; third = max(len(f) // 3, 1)
        fm = float(np.median(f))
        line += f' | rate {fm:.0f} Hz ({np.percentile(f, 10):.0f}..{np.percentile(f, 90):.0f}), start {np.median(f[:third]):.0f} > end {np.median(f[-third:]):.0f}'
        line += f' | periodic {np.median(v[:, 1]):.2f}, voiced {len(v) / len(tr):.0%}'
        pk, e = pulses(x, sr, fm)
        if len(pk) > 4:
            T = np.diff(pk) / sr; A = e[pk]
            line += f' | jitter {np.median(np.abs(np.diff(T))) / np.median(T):.0%} shimmer {np.median(np.abs(np.diff(A))) / np.median(A):.0%} pulses {len(pk) / dur:.0f}/s'
    else: line += ' | no steady pulse rate'
    print(line)
    sp = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2; fr = np.fft.rfftfreq(len(x), 1 / sr); tot = np.sum(sp) + 1e-20
    bands = ' '.join(f'{10 * np.log10(np.sum(sp[(fr >= a) & (fr < b)]) / tot + 1e-12):4.0f}' for a, b in BANDS)
    cen = np.sum(fr * sp) / tot
    # smoothed spectrum peaks (third-octave smoothing)
    grid = np.geomspace(40, 8000, 70); sm = np.array([np.mean(sp[(fr >= g / 1.12) & (fr < g * 1.12)]) if np.any((fr >= g / 1.12) & (fr < g * 1.12)) else 0 for g in grid])
    db = 10 * np.log10(sm / np.max(sm) + 1e-12)
    pk = [i for i in range(1, len(grid) - 1) if db[i] > db[i - 1] and db[i] >= db[i + 1] and db[i] > -24]
    pk = sorted(pk, key=lambda i: -db[i])[:5]
    crest = 20 * np.log10(np.max(np.abs(x)) / (np.sqrt(np.mean(x * x)) + 1e-12))
    print(f'     bands dB [{bands}]  centroid {cen:.0f} Hz  crest {crest:.0f} dB  peaks ' + ' '.join(f'{grid[i]:.0f}Hz({db[i]:.0f})' for i in sorted(pk)))

for path in sys.argv[1:]:
    x, ch, sr = sc.read_wav(path); x = np.array(x)
    print(pathlib.Path(path).name, f'{len(x) / sr:.2f}s peak {np.max(np.abs(x)):.2f}')
    for i, (a, b) in enumerate(events(x, sr)):
        describe(x[a:b], sr, f'event {i} @{a / sr:.2f}')
