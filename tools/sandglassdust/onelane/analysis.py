import numpy as np
from rig import SR, st

def db(x): return 10 * np.log10(np.maximum(x, 1e-30))
def rms(x): return float(np.sqrt(np.mean(np.asarray(x, float) ** 2)))

OCT = [31.25 * 2 ** k for k in range(10)]          # octave band centres 31 Hz .. 16 kHz
def band_levels(x):
    """energy per octave band (dB), whole signal"""
    X = np.fft.rfft(np.asarray(x, float)); f = np.fft.rfftfreq(len(x), 1.0 / SR); P = np.abs(X) ** 2
    out = []
    for c in OCT:
        m = (f >= c / np.sqrt(2)) & (f < c * np.sqrt(2)); out.append(db(P[m].sum() / len(x) ** 2))
    return np.array(out)

def residual_db(a, b):
    """level of (b - a) re a, dB"""
    return db(np.sum((b - a) ** 2) / max(np.sum(a ** 2), 1e-30))

def best_shift(ref, x, i0, i1, maxs=130):
    """integer shift s (x[n + s] ~ ref[n]) minimising the residual over [i0, i1)"""
    r = ref[i0:i1]; e = np.sum(r ** 2); best = (0, 1e9)
    for s in range(-maxs, maxs + 1):
        if i0 + s < 0 or i1 + s > len(x): continue
        d = np.sum((x[i0 + s:i1 + s] - r) ** 2)
        if d < best[1]: best = (s, d)
    return best[0], db(best[1] / max(e, 1e-30))

def onset(env, i, look=200, thr=1e-5):
    """first sample (re i) where the envelope rises by more than thr per sample: the attack"""
    seg = env[i - look:i + look]; k = np.flatnonzero(np.diff(seg) > thr)
    return (k[0] + 1 - look) if len(k) else None

def release_start(env, i_off, look=300):
    """first sample (re i_off) where the envelope starts to fall: the release (or the end of the hold)"""
    seg = env[i_off - look:i_off + look].astype(float)
    ratio = seg[1:] / np.maximum(seg[:-1], 1e-30)
    k = np.flatnonzero(ratio < 1 - 1e-5)
    return (k[0] + 1 - look) if len(k) else None

def zc_pitch(x, i0, i1):
    """mean MIDI pitch over [i0,i1) from rising zero crossings (sub-sample)"""
    s = x[i0:i1]; k = np.flatnonzero((s[:-1] <= 0) & (s[1:] > 0))
    if len(k) < 3: return np.nan
    zc = k + (-s[k]) / (s[k + 1] - s[k])
    per = (zc[-1] - zc[0]) / (len(zc) - 1)
    return 69 + 12 * np.log2(SR / per / 440.0)
