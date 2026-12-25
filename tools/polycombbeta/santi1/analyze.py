#!/usr/bin/env python3
"""Measures for comparing a PolycombBox render with a polycombBetaBox render of the same preset.

    metrics(x, sr, segments) -> dict      x: float array (frames, channels)

Nothing here needs the two renders to be sample-alike (they cannot be: random LFO draws, phases, detunes): every
number is a statistic of a stretch of audio, so two renders agree when the numbers agree within the spread that
seeds alone give (render each side with several seeds; `spread()` gives mean and standard deviation).

Per segment (start, end) seconds:
  level        dB of the mean power over channels (box_render.level_db's convention: summed channels)
  bands        dB per octave band 20-40 ... 10240-20000 Hz (box_render.bands_db: bands add up to the level)
  peaks        the 12 strongest pitches of the mono sum (MIDI, dB), at least 0.4 st apart
  chroma       energy per pitch class 0..11 (C..B) of the spectrum 40 Hz .. 5 kHz, normalised to sum 1
  env          frame level (46 ms frames, floored at -100 dBFS): mean / std / p5 / p95 dB (movement of the loudness)
  am           the envelope's modulation spectrum (11.6 ms frames, 2.7-s windows): fraction of the envelope's
               variance in 0.05-0.5 / 0.5-2 / 2-8 / 8-30 Hz, and the strongest AM rate (Hz) above 0.5 Hz
  centroid     spectral centroid in semitones (MIDI of the centroid frequency) per 186 ms frame: mean / std / p5 / p95,
               and the std of its first difference (how fast the colour moves)
  bandmove     std over time (dB) of each octave band's frame level (186 ms frames): which bands move
  stereo       L-R level difference per 186 ms frame: mean / std dB; inter-channel correlation
  pitchtrack   the strongest peak (MIDI) per 0.37-s frame below 2 kHz: the series (for glides) and its median
"""
import math

import numpy as np

SR = 44100
EDGES = [20, 40, 80, 160, 320, 640, 1280, 2560, 5120, 10240, 20000]


def level_db(x):
    return float(10 * np.log10((x.astype('float64') ** 2).mean() * x.shape[1] + 1e-30))


def bands_db(x, sr=SR):
    n = 1 << 14
    spec = np.zeros(n // 2 + 1)
    win = np.hanning(n)
    count = 0
    for ch in range(x.shape[1]):
        for i in range(0, len(x) - n, n // 2):
            spec += np.abs(np.fft.rfft(x[i:i + n, ch] * win)) ** 2
            if ch == 0: count += 1
    f = np.fft.rfftfreq(n, 1 / sr)
    frames = max(1, count) * (n * 0.375) * n / 2
    return [float(10 * np.log10(spec[(f >= a) & (f < b)].sum() / frames + 1e-30)) for a, b in zip(EDGES[:-1], EDGES[1:])], spec, f


def peaks(spec, f, count=12):
    lo = int(np.searchsorted(f, 20.0))
    out = []
    idx = np.argsort(spec[lo:])[::-1] + lo
    for k in idx[:6000]:
        if 0 < k < len(spec) - 1 and spec[k] >= spec[k - 1] and spec[k] >= spec[k + 1]:
            # parabolic interpolation of the peak in log magnitude
            a, b, c = (math.log(spec[k - 1] + 1e-30), math.log(spec[k] + 1e-30), math.log(spec[k + 1] + 1e-30))
            d = 0.5 * (a - c) / (a - 2 * b + c) if (a - 2 * b + c) != 0 else 0.0
            fr = f[k] + d * (f[1] - f[0])
            if fr <= 0: continue
            p = 69 + 12 * math.log2(fr / 440.0)
            if all(abs(p - q) > 0.4 for q, _ in out):
                out.append((round(p, 2), round(10 * math.log10(spec[k] + 1e-30), 1)))
                if len(out) >= count: break
    return out


def chroma(spec, f):
    sel = (f >= 40) & (f <= 5000)
    pc = np.mod(np.round(69 + 12 * np.log2(f[sel] / 440.0)), 12).astype(int)
    c = np.bincount(pc, weights=spec[sel], minlength=12)
    return [round(float(v), 4) for v in c / max(c.sum(), 1e-30)]


def frames_rms(m, hop, size):
    count = max(1, (len(m) - size) // hop)
    return np.array([np.sqrt((m[i * hop:i * hop + size] ** 2).mean() + 1e-20) for i in range(count)])


def stats(v):
    return dict(mean=round(float(np.mean(v)), 2), std=round(float(np.std(v)), 2),
                p5=round(float(np.percentile(v, 5)), 2), p95=round(float(np.percentile(v, 95)), 2))


def am(m, sr=SR):
    hop = 512
    env = frames_rms(m, hop, 1024)
    fr = sr / hop
    n = 256                                           # 2.97 s windows
    if len(env) < n: return {}
    spec = np.zeros(n // 2 + 1)
    for i in range(0, len(env) - n, n // 2):
        seg = env[i:i + n]
        seg = (seg - seg.mean()) * np.hanning(n)
        spec += np.abs(np.fft.rfft(seg)) ** 2
    f = np.fft.rfftfreq(n, 1 / fr)
    tot = spec[1:].sum() + 1e-30
    out = {}
    for a, b in ((0.05, 0.5), (0.5, 2), (2, 8), (8, 30)):
        out['%g-%g' % (a, b)] = round(float(spec[(f >= a) & (f < b)].sum() / tot), 3)
    sel = f >= 0.5
    out['peak_hz'] = round(float(f[sel][np.argmax(spec[sel])]), 2)
    out['depth'] = round(float(np.std(env) / (np.mean(env) + 1e-20)), 3)    # envelope std / mean
    return out


def spectral_series(x, sr=SR, size=8192):
    hop = size
    win = np.hanning(size)
    m = x.mean(1)
    f = np.fft.rfftfreq(size, 1 / sr)
    cents, bands, lr = [], [], []
    for i in range(0, len(m) - size, hop):
        s = np.abs(np.fft.rfft(m[i:i + size] * win)) ** 2
        tot = s[1:].sum() + 1e-30
        c = (s * f).sum() / tot
        cents.append(69 + 12 * math.log2(max(c, 1.0) / 440.0))
        bands.append([10 * math.log10(s[(f >= a) & (f < b)].sum() + 1e-30) for a, b in zip(EDGES[:-1], EDGES[1:])])
        if x.shape[1] > 1:
            l = (x[i:i + size, 0] ** 2).mean() + 1e-20
            r = (x[i:i + size, 1] ** 2).mean() + 1e-20
            lr.append(10 * math.log10(l / r))
    return np.array(cents), np.array(bands), np.array(lr)


def pitchtrack(x, sr=SR, size=16384):
    m = x.mean(1)
    win = np.hanning(size)
    f = np.fft.rfftfreq(size, 1 / sr)
    sel = (f > 25) & (f < 2000)
    out = []
    for i in range(0, len(m) - size, size):
        s = np.abs(np.fft.rfft(m[i:i + size] * win))[sel]
        k = int(np.argmax(s))
        out.append(round(69 + 12 * math.log2(f[sel][k] / 440.0), 2))
    return out


def metrics(x, sr=SR, segments=((3.0, 24.0),)):
    res = {}
    for a, b in segments:
        s = x[int(a * sr):int(b * sr)].astype('float64')
        if len(s) < sr: continue
        bands, spec, f = bands_db(s, sr)
        m = s.mean(1)
        env = 20 * np.log10(np.maximum(frames_rms(m, 2048, 2048), 1e-5))     # frames floored at -100 dBFS
        cents, bandser, lr = spectral_series(s, sr)
        d = dict(level=round(level_db(s), 2), bands=[round(v, 1) for v in bands], peaks=peaks(spec, f), chroma=chroma(spec, f),
                 env=stats(env), am=am(m, sr), centroid=dict(stats(cents), dstd=round(float(np.std(np.diff(cents))), 2)) if len(cents) > 2 else {},
                 bandmove=[round(float(v), 2) for v in bandser.std(0)] if len(bandser) else [],
                 pitchtrack=pitchtrack(s, sr))
        if s.shape[1] > 1:
            d['stereo'] = dict(lr_mean=round(float(lr.mean()), 2), lr_std=round(float(lr.std()), 2),
                               corr=round(float(np.corrcoef(s[:, 0], s[:, 1])[0, 1]), 3))
        res['%g-%g' % (a, b)] = d
    return res


def spread(runs):
    """Mean and std over seeds of every scalar in a list of metrics dicts of the same shape."""
    def walk(items):
        first = items[0]
        if isinstance(first, dict): return {k: walk([it[k] for it in items if k in it]) for k in first}
        if isinstance(first, (int, float)): return dict(mean=round(float(np.mean(items)), 3), std=round(float(np.std(items)), 3))
        if isinstance(first, list) and first and isinstance(first[0], (int, float)) and all(len(it) == len(first) for it in items):
            arr = np.array(items, dtype=float)
            return dict(mean=[round(float(v), 3) for v in arr.mean(0)], std=[round(float(v), 3) for v in arr.std(0)])
        return items
    return walk(runs)
