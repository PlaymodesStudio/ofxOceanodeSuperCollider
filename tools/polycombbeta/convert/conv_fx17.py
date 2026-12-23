"""PolyComb 1.7 effects -> the Box's effect stages (Compressor -> EQ -> Echo -> Reverb).

    convert(values, bpm=120.0) -> {Box key: value}

`values`: one preset's 1.7 control values in their own units, by hierarchy path as in
ens/spec/legacy_values.json ("controls" of a "pc17" preset; a leading "/Instrument#5/" is accepted too).
None / missing = the snapshot does not store the control: the effect did not exist when the preset was
made, so it is off (project rule).

The result holds every effect key of the node (ens/spec/box_fx_keys.json) plus two keys that are not
controls of the node:
    "_gain_dB"  level the Box has to add after the effects' input (anywhere in the linear part of the
                chain, e.g. the instrument's output level) so that the dry level equals 1.7's. With the
                compressor on it is already folded into Comp_Makeup as far as its range allows.
    "_notes"    what of this preset has no counterpart.

Where each law comes from, what was rendered on Reaktor and the residuals: ens/spec/fx17.md.
Summary of the 1.7 chain (after the voices' sum x Amp):
    Compressor #31645 -> Cabinet #25940 -> Parametric EQ #34353 -> Delay #25959 -> Reverb #3033
    -> one-pole high-pass 8.2 Hz -> x output gain #20698 (1 in every preset)
"""
import cmath
import functools
import math

SR = 44100.0  # the rate the 1.7 measurements were made at (the 1.7 filters below are not bilinear)

DEFAULTS = {
    'Comp_On': False, 'Comp_Threshold': -18.0, 'Comp_Ratio': 3.0, 'Comp_Knee': 6.0, 'Comp_Attack': 10.0,
    'Comp_Release': 150.0, 'Comp_Makeup': 0.0, 'Comp_Auto_Makeup': False, 'Comp_RMS': 0.0, 'Comp_SC_HPF': 20.0,
    'Comp_Mix': 1.0,
    'EQ_On': False, 'EQ_Low': 0.0, 'EQ_Low_Freq': 80.0, 'EQ_Low_Slope': 1.0, 'EQ_Lo_Mid': 0.0, 'EQ_Lo_Mid_Freq': 250.0,
    'EQ_Lo_Mid_Q': 1.0, 'EQ_Mid': 0.0, 'EQ_Mid_Freq': 1000.0, 'EQ_Mid_Q': 1.0, 'EQ_Hi_Mid': 0.0, 'EQ_Hi_Mid_Freq': 4000.0,
    'EQ_Hi_Mid_Q': 1.0, 'EQ_High': 0.0, 'EQ_High_Freq': 12000.0, 'EQ_High_Slope': 1.0,
    'Echo_On': False, 'Echo_Delay': 0.375, 'Echo_Sync': True, 'Echo_Beats': 0.75, 'Echo_Feed': 0.45, 'Echo_Cutoff': 84.0,
    'Echo_Resonance': 0.2, 'Echo_Filter': 0, 'Echo_Ping-pong': 0.5, 'Echo_Mix': 0.3, 'Echo_Model': 0, 'Echo_Hi': 6000.0,
    'Echo_Lo': 40.0, 'Echo_Res': 0.0, 'Echo_Spread': 0.0,
    'Reverb_On': False, 'Reverb_Mix': 0.3, 'Reverb_Decay': 3.0, 'Reverb_Size': 30.0, 'Reverb_Predelay': 20.0,
    'Reverb_Late': 0.8, 'Reverb_Spread': 0.15, 'Reverb_Lowpass': 10000.0, 'Reverb_Hi_Damp': 6.0, 'Reverb_Lo_Damp': 0.0,
    'Reverb_Mod_Rate': 0.2, 'Reverb_Spin': 1.0, 'Reverb_Wander': 0.25,
}


def mtof(p):
    return 8.1757989156 * 2.0 ** (p / 12.0)


def ftom(f):
    return 12.0 * math.log2(f / 8.1757989156)


def clip(v, lo, hi):
    return max(lo, min(hi, v))


def db(a):
    return 20.0 * math.log10(max(a, 1e-12))


class _Values:
    """values by module id (the '#id' at the end of the path)"""

    def __init__(self, values):
        self.v = {}
        for k, x in values.items():
            if '#' in k:
                try:
                    self.v[int(k.rsplit('#', 1)[1])] = x
                except ValueError:
                    pass

    def __call__(self, module_id, default=None):
        x = self.v.get(module_id)
        return default if x is None else x


# ------------------------------------------------------------------------------------------------ compressor
def _knee17(e, k):
    t = max(e + k, 0.0) / k
    u = min(t, 2.0)
    return k * (t - u + u * u / 4.0)


def _knee_box(e, w):
    xk = clip(e + w / 2.0, 0.0, w)
    return xk * xk / (2.0 * w) + max(e - w / 2.0, 0.0)


def compressor(v, out, notes):
    """1.7 Core cell (one per channel in every preset that stores it):
        over = softknee(20 log10|x| - Tresh, +-Knee);  F = follower(over; half-life 10^(Att/20) ms up, 10^(Rel/20) ms down)
        out  = sat(x, level F + Tresh + Sat dB) x dB2A(Out Gain + 0.666 |Tresh| Ratio - Ratio F)
    On: Switch#31677 (snapshot id 491; the exported Switch#31683 mirrors it in all 37 presets that store it)."""
    if v(31683) != 1 or v(31649) is None:
        return 0.0
    thr, r, knee = v(31649), clip(v(31651, 0.0), 0.0, 1.0), max(v(31662, 1.0), 0.001)
    makeup = v(31652, 0.0) + 0.666 * abs(thr) * r
    w = min(48.0, 2.0 * knee)
    t_box = thr
    if 2.0 * knee > 48.0 and r > 0:
        # the Box's knee is at most 48 dB wide: threshold and make-up that keep the static curve (-70..0 dB)
        best = None
        levels = [-70.0 + 0.5 * i for i in range(141)]
        target = [makeup - r * _knee17(x - thr, knee) for x in levels]
        for i in range(-60, 61):
            t2 = thr + 0.1 * i
            curve = [-r * _knee_box(x - t2, w) for x in levels]
            mk = sum(a - b for a, b in zip(target, curve)) / len(levels)
            err = sum((a - b - mk) ** 2 for a, b in zip(target, curve))
            if best is None or err < best[0]:
                best = (err, t2, mk)
        t_box, makeup = best[1], best[2]
    out['Comp_On'] = True
    out['Comp_Threshold'] = clip(t_box, -60.0, 0.0)
    out['Comp_Ratio'] = clip(1.0 / max(1.0 - r, 0.05), 1.0, 20.0)
    out['Comp_Knee'] = clip(w, 0.0, 48.0)
    out['Comp_Attack'] = clip(10.0 ** (v(31648, 0.0) / 20.0) / math.log(2.0), 0.1, 200.0)   # half-life -> time constant
    out['Comp_Release'] = clip(10.0 ** (v(31650, 40.0) / 20.0) / math.log(2.0), 5.0, 2000.0)
    out['Comp_Auto_Makeup'] = False
    out['Comp_RMS'] = 0.0
    out['Comp_SC_HPF'] = 20.0
    out['Comp_Mix'] = 1.0
    notes.append('compressor: 1.7 compresses each channel on its own (the Box links them) and soft-clips %g dB above the '
                 'envelope (no counterpart: about -36 dB of distortion at 9 dB)' % v(31655, 9.0))
    return makeup


# ------------------------------------------------------------------------------------------------ EQ
def powerscale(x):
    """the EQ's frequency faders: 20 .. 20000 Hz on a 4th-power scale (linear Crossfade of the 4th roots)"""
    return ((1.0 - x) * 20.0 ** 0.25 + x * 20000.0 ** 0.25) ** 4


def peak_q(bw, f):
    """RBJ peaking band given by its bandwidth in octaves (1.7: alpha = sin w0 sinh(ln2/2 BW w0/sin w0))"""
    w0 = 2.0 * math.pi * f / SR
    return 1.0 / (2.0 * math.sinh(min(math.pi / 2.0, 0.34657359 * bw * w0 / math.sin(w0))))


def eq(v, out):
    """Lo shelf -> Band 1 -> Band 2 -> Hi shelf, RBJ biquads; the shelves' "Slope" fader is RBJ's 1/S."""
    if v(34475) != 1 or v(34356) is None:
        return False
    out['EQ_On'] = True
    out['EQ_Low'] = clip(v(34356, 0.0), -24.0, 24.0)
    out['EQ_Low_Freq'] = clip(powerscale(v(34364, 0.19)), 20.0, 20000.0)
    out['EQ_Low_Slope'] = clip(1.0 / max(v(34357, 2.0), 0.25), 0.1, 4.0)
    for name, fx, gain, bw in (('Lo_Mid', 34383, 34384, 34386), ('Hi_Mid', 34441, 34442, 34444)):
        f = clip(powerscale(v(fx, 0.5)), 20.0, 20000.0)
        out['EQ_' + name] = clip(v(gain, 0.0), -24.0, 24.0)
        out['EQ_' + name + '_Freq'] = f
        out['EQ_' + name + '_Q'] = clip(peak_q(v(bw, 2.0), f), 0.1, 20.0)
    out['EQ_Mid'] = 0.0
    out['EQ_High'] = clip(v(34414, 0.0), -24.0, 24.0)
    out['EQ_High_Freq'] = clip(powerscale(v(34422, 0.45)), 20.0, 20000.0)
    out['EQ_High_Slope'] = clip(1.0 / max(v(34415, 2.0), 1.0), 0.1, 4.0)
    return True


# ------------------------------------------------------------------------------------------------ cabinet
# No stage of the Box distorts. Measured on Reaktor per preset (cabinet on against off, note held): the level change
# and, over the bands that carry the sound, the best "gain + high shelf" stand-in.
# key: (Mix, Drive, Tilt, Cab Lvl, Lo Freq, Hi Freq) rounded -> (gain dB, shelf Hz, shelf dB, gain dB when no shelf is free,
#       share of the output that is not a scaled copy of the input, dB)
CABINET = {
    (0.105, 29.5, -15.0, -18.0, 27.3, 129.4): (1.38, 3594.0, -3.0, 1.15, -17.4),     # SELECTED 0
    (0.03, 47.5, -15.0, -22.5, 27.3, 129.4): (1.0, 2798.0, -1.5, 0.53, -23.3),       # SELECTED 3
    (0.05, 43.25, -15.0, -20.0, 27.3, 129.4): (2.3, 3906.0, -4.75, 1.5, -17.4),      # SELECTED 4
    (0.91, 18.0, 14.0, -26.75, 30.9, 93.5): (-6.53, 3306.0, -12.0, -7.48, -3.4),     # SELECTED 8
    (0.29, 28.5, -24.5, -18.75, 27.3, 129.4): (4.13, 1560.0, -2.0, 3.66, -16.9),     # SELECTED 10
    (0.315, 49.25, -23.5, -10.25, 26.5, 87.9): (8.46, 1435.0, -9.25, 4.58, -1.0),    # SELECTED 63
    (0.25, 24.5, -3.5, -18.75, 21.0, 107.8): (1.35, 1843.0, -3.25, 0.38, -15.6),     # SELECTED 73
    (0.32, 24.5, -3.5, -10.5, 21.0, 107.8): (3.35, 2004.0, -4.25, 2.63, -11.8),      # SELECTED 74
    (0.33, 30.25, 7.5, -18.75, 27.3, 129.4): (2.03, 9000.0, 2.5, 2.08, -12.4),       # SELECTED 77
}


def cabinet(v, out, eq_on, notes):
    mix = v(25949, 0.0)
    if mix <= 0:
        return 0.0
    key = (round(mix, 3), round(v(25948, 0.0), 2), round(v(25943, 0.0), 1), round(v(25941, 0.0), 2),
           round(v(25946, 0.0), 1), round(v(25947, 0.0), 1))
    hit = None
    for k, val in CABINET.items():
        if all(abs(a - b) <= 0.06 for a, b in zip(k, key)):
            hit = val
    if hit is None:
        notes.append('cabinet (mix %g, drive %g dB): no counterpart and not measured for these values' % (mix, v(25948, 0.0)))
        return 0.0
    gain, hz, shelf, gain_only, rest = hit
    if eq_on:
        notes.append('cabinet (mix %g, drive %g dB): a distortion, no counterpart; its level change (%+.1f dB) is in the '
                     'gain, its tone (high shelf %g Hz %+.1f dB) is left out because the preset uses the EQ; %0.f dB of '
                     'the 1.7 output is distortion' % (mix, v(25948, 0.0), gain_only, hz, shelf, rest))
        return gain_only
    out['EQ_On'] = True
    for k in ('EQ_Low', 'EQ_Lo_Mid', 'EQ_Mid', 'EQ_Hi_Mid'):
        out[k] = 0.0
    out['EQ_High'] = shelf
    out['EQ_High_Freq'] = hz
    out['EQ_High_Slope'] = 1.0
    notes.append('cabinet (mix %g, drive %g dB): a distortion, no counterpart; stood in for by gain %+.1f dB and the EQ\'s '
                 'high shelf (%g Hz %+.1f dB); %.0f dB of the 1.7 output is distortion' % (mix, v(25948, 0.0), gain, hz, shelf, rest))
    return gain


# ------------------------------------------------------------------------------------------------ delay
def delay_time(knob, bpm, sync=True):
    """(beats, seconds) of the 1.7 Delay. Free: 1.5 knob^2 s. Synced (every preset): that time, as a number of
    notes per beat n = 1 / beats, rounded to 1 (n >= 8), 1/2 (4..8), 1/4 (1.75..4) or 1/12 (below)."""
    sec = max(1.5 * knob * knob, 1e-4)
    bps = bpm / 60.0
    if not sync:
        return sec * bps, sec
    n = 1.0 / (sec * bps)
    step = 1.0 if n >= 8 else 0.5 if n >= 4 else 0.25 if n >= 1.75 else 1.0 / 12.0
    nq = max(math.floor(n / step + 0.5) * step, step)
    return 1.0 / nq, 1.0 / (nq * bps)


def _svf17(f, hi_pitch, res):
    """|H| of the 1.7 Delay's loop low-pass: Core "2 Pole SV C", a Chamberlin loop with w = 2 pi F / sr, damping
    d = 2 (1 - res) warped to (4 - w^2) d / (2 (2 - w + w d)), fed and read through two-point averages"""
    w = min(1.9, 2.0 * math.pi * mtof(hi_pitch) / SR)
    d = max(0.02, 2.0 * (1.0 - res))
    dw = ((2.0 + w) * (2.0 - w) * d) / (2.0 * ((2.0 - w) + w * d))
    z1 = cmath.exp(-2j * math.pi * f / SR)
    return abs(0.25 * w * w * (1 + z1) ** 2 / ((1 - z1) ** 2 + w * dw * z1 * (1 - z1) + w * w * z1))


def _blowpass(f, fc, rq):
    w0 = 2.0 * math.pi * fc / SR
    al, cw = math.sin(w0) * 0.5 * rq, math.cos(w0)
    z1 = cmath.exp(-2j * math.pi * f / SR)
    b0 = (1 - cw) / 2
    return abs((b0 + 2 * b0 * z1 + b0 * z1 * z1) / (1 + al - 2 * cw * z1 + (1 - al) * z1 * z1))


@functools.lru_cache(maxsize=None)
def echo_filter(hi_pitch, res):
    """(Echo Hi in Hz, Echo Res) of PCEchoR whose loop low-pass (BLowPass, rq = 2 (1 - res)) is nearest the 1.7 one.
    Only rq >= sqrt 2 (Echo Res <= 0.293): below that PCEchoR scales the low-pass by its peak and the repeats come
    out quieter; the 1.7 filter never peaks by more than 0.8 dB in the presets."""
    freqs = [100.0 * (140.0 ** (i / 39.0)) for i in range(40)]
    target = [db(_svf17(f, hi_pitch, res)) for f in freqs]
    weight = [1.0 if t > -18 else 0.25 for t in target]

    def err(fc, rq):
        return sum(w * (db(_blowpass(f, fc, rq)) - t) ** 2 for f, t, w in zip(freqs, target, weight))

    best = None
    for i in range(60):
        fc = 200.0 * (99.0 ** (i / 59.0))
        for j in range(20):
            rq = 2 ** 0.5 + (4.0 - 2 ** 0.5) * j / 19.0
            e = err(fc, rq)
            if best is None or e < best[0]:
                best = (e, fc, rq)
    _, fc0, rq0 = best
    for i in range(-10, 11):                      # refine
        fc = fc0 * 1.08 ** (i / 10.0)
        for j in range(-10, 11):
            rq = clip(rq0 + 0.14 * j / 10.0, 2 ** 0.5, 4.0)
            e = err(fc, rq)
            if e < best[0]:
                best = (e, fc, rq)
    return min(best[1], 19800.0), 1.0 - best[2] / 2.0


def delay(v, out, bpm, notes):
    """1.7 "Beat Delay" Core cell: a line per channel at T (1 + LR) / T (1 - LR), each through the resonant low-pass
    (Hi, res) and a one-pole high-pass (Lo); 0.5 Feed (L + R) back into both lines;
    out = dry (1 - m^2) + wet (2 m - m^2), m = Mix^2.  -> Echo Model 1 (PCEchoR, the port of this cell)."""
    mix = v(25982, 0.0)
    if mix <= 0:
        return 0.0
    sync = v(25983, 0.5) >= 0.25                   # stored 0.5 in all 85 presets = on (rendered)
    beats, sec = delay_time(v(25965, 0.4425), bpm, sync)
    hi, res = echo_filter(round(v(25973, 117.92), 3), round(v(26205, 0.0), 3))
    m = clip(mix * mix, 0.0, 1.0)
    wet, dry = 2.0 * m - m * m, 1.0 - m * m
    if dry <= 1e-9:
        mp, gain = 1.0, 0.0
    else:
        rho = wet / dry
        mp = rho / (1.0 + rho)                     # PCEchoR: dry (1 - mp) + wet mp, mp = Echo Mix^2
        gain = db(dry / (1.0 - mp))
    out['Echo_On'] = True
    out['Echo_Model'] = 1
    out['Echo_Sync'] = bool(sync)
    out['Echo_Beats'] = clip(beats, 0.0625, 4.0)
    out['Echo_Delay'] = clip(sec, 0.005, 4.0)
    out['Echo_Feed'] = clip(v(25962, 0.5), 0.0, 0.98)
    out['Echo_Mix'] = clip(math.sqrt(mp), 0.0, 1.0)
    out['Echo_Hi'] = clip(hi, 20.0, 20000.0)
    out['Echo_Lo'] = clip(mtof(v(25975, 29.84)), 1.0, 4000.0)
    out['Echo_Res'] = clip(res, -1.0, 0.98)
    out['Echo_Spread'] = clip(v(25966, 0.0), -0.33, 0.33)
    # the generic echo's own controls, should Echo Model be switched back to 0 (no L / R times, no high-pass)
    out['Echo_Cutoff'] = clip(ftom(hi), 12.0, 130.0)
    out['Echo_Resonance'] = 0.0
    out['Echo_Filter'] = 0
    out['Echo_Ping-pong'] = 0.5
    if sync:
        notes.append('delay: tempo-synced; Echo Beats %.4g is the 1.7 division at %g BPM (1.7 picks the division nearest '
                     '%.3f s again at every tempo)' % (beats, bpm, 1.5 * v(25965, 0.4425) ** 2))
    return gain


# ------------------------------------------------------------------------------------------------ reverb
# (size, feedback, low-pass pitch, high-pass pitch) -> (Decay s, Size, Hi Damp dB, Lo Damp dB, Lowpass Hz, Late,
#   typical wet level of 1.7 over the Box's at Mix 1 for a steady tone in dB (log-mean of the two transfer functions;
#   by energy, i.e. for noise, 1.7 is 0 to 5 dB louder still), fit score).  Fitted by impulse-response profile: fx17.md.
REVERB = {
    # REVERB_TABLE_BEGIN
    (0.84, 0.96, 94, 27): (27, 54.3, 10.8, 0.0, 19400, 0.74, 1.6, 4.78),
    (0.65, 0.61, 33, 87): (0.196, 38.1, 1.3, 0.0, 11100, 0.92, 0.0, 0.30),
    (0.84, 0.96, 111, 37): (30, 51.9, 2.3, 0.7, 19500, 0.81, 1.0, 5.92),
    (0.84, 0.96, 40, 76): (2.16, 41.7, 1.0, 0.0, 9500, 0.97, -0.4, 0.21),
    (0.65, 0.61, 120, 20): (3.43, 43.3, 0.9, 0.0, 20000, 0.53, -1.0, 0.35),
    (1, 1, 107, 33): (30, 52.5, 4.0, 0.0, 19700, 0.97, 2.1, 24.54),
    (0.69, 1, 94, 27): (30, 48.6, 10.4, 0.0, 17900, 0.98, 3.5, 11.69),
    (0.63, 0.83, 111, 37): (9.48, 38.7, 1.9, 0.6, 11100, 0.59, -0.6, 1.49),
    (0.46, 0.86, 105, 39): (7.57, 44.1, 1.9, 0.3, 15100, 0.24, -0.1, 1.90),
    (0.84, 0.91, 111, 37): (21.1, 52.9, 1.5, 0.3, 17000, 0.15, 0.3, 2.82),
    (0.84, 0.92, 94, 27): (18.9, 49.5, 6.7, 0.0, 7700, 0.58, 0.6, 2.89),
    (0.27, 0.3, 94, 27): (0.597, 17.6, 2.3, 0.0, 19600, 0.88, -0.6, 0.44),
    (0.84, 0.94, 94, 27): (22.3, 47.7, 5.8, 0.0, 11800, 0.89, 1.0, 3.90),
    (0.42, 0.83, 102, 45): (4.86, 35.8, 2.1, 0.4, 7900, 0.52, -0.3, 1.59),
    (0.4, 0.96, 94, 27): (13.8, 40.0, 11.0, 0.0, 16500, 0.82, 1.8, 5.70),
    (0.84, 0.96, 118, 27): (30, 47.1, 0.9, 0.0, 11400, 0.43, 0.6, 5.17),
    (0.71, 0.8, 61, 33): (4.9, 47.3, 55.7, 0.0, 20000, 0.52, 1.7, 1.59),
    (1, 0.8, 107, 33): (12, 49.0, 2.4, 0.0, 9700, 0.41, -0.9, 1.76),
    (0.92, 0.9, 107, 33): (18.4, 48.3, 2.2, 0.0, 8500, 0.56, -0.1, 3.04),
    (0.84, 0.96, 35, 101): (0.331, 52.3, 10.2, 0.8, 10900, 0.29, -0.2, 0.37),
    (0.48, 1, 94, 27): (29.9, 46.7, 14.8, 0.0, 19200, 0.87, 3.2, 9.27),
    # REVERB_TABLE_END
}


def _shelf_db(f, f0, gain_db, kind):
    a = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * f0 / SR
    cw, sw = math.cos(w0), math.sin(w0)
    b = 2.0 * math.sqrt(a) * (sw / 2.0 * math.sqrt(2.0))
    if kind == 'lo':
        b0, b1, b2 = a * ((a + 1) - (a - 1) * cw + b), 2 * a * ((a - 1) - (a + 1) * cw), a * ((a + 1) - (a - 1) * cw - b)
        a0, a1, a2 = (a + 1) + (a - 1) * cw + b, -2 * ((a - 1) + (a + 1) * cw), (a + 1) + (a - 1) * cw - b
    else:
        b0, b1, b2 = a * ((a + 1) + (a - 1) * cw + b), -2 * a * ((a - 1) + (a + 1) * cw), a * ((a + 1) + (a - 1) * cw - b)
        a0, a1, a2 = (a + 1) - (a - 1) * cw + b, 2 * ((a - 1) - (a + 1) * cw), (a + 1) - (a - 1) * cw - b
    z = cmath.exp(-2j * math.pi * f / SR)
    return db(abs((b0 + b1 * z + b2 * z * z) / (a0 + a1 * z + a2 * z * z)))


def reverb_loss(f, fb, lp, hp):
    """dB lost per pass through one chain of the 1.7 reverb at f: feedback x one-pole low-pass x high-pass
    (Reaktor's HP/LP 1-Pole: y += (x - y) 2 pi F / sr)"""
    z = cmath.exp(-2j * math.pi * f / SR)
    cl, ch = min(1.0, 2 * math.pi * mtof(lp) / SR), min(1.0, 2 * math.pi * mtof(hp) / SR)
    return -db(abs(fb * (cl / (1 - (1 - cl) * z)) * (1 - ch / (1 - (1 - ch) * z))))


def box_loop_time(size):
    """seconds once around mixerProRvb's tank"""
    return 0.0958 * 2.0 ** ((size - 30.0) / 12.0)


@functools.lru_cache(maxsize=None)
def reverb_formula(size, fb, lp, hp):
    """the Box reverb for values no preset uses (not calibrated by rendering): the same loop time and, by least
    squares over the octave bands, the same loss per second (Decay, Hi Damp, Lo Damp)"""
    sb = clip(30.0 + 12.0 * math.log2(max(1e-3, 0.35 * size) / 0.0958), 0.0, 60.0)
    t = box_loop_time(sb)
    bands = (125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 8000.0)
    weights = (1, 1, 1, 1, 1, 1, 0.5)
    want = [min(reverb_loss(f, fb, lp, hp), 60.0) * t / max(0.35 * size, 1e-3) for f in bands]
    steps = (0, 1, 2, 3, 4, 6, 8, 10, 12, 16, 20, 26, 32, 40, 50, 60)
    best = None
    for hd in steps:
        sh = [-_shelf_db(f, mtof(96), -hd, 'hi') if hd else 0.0 for f in bands]
        for ld in steps:
            sl = [-_shelf_db(f, mtof(60), -ld, 'lo') if ld else 0.0 for f in bands]
            for i in range(60):
                dec = 0.05 * (600.0 ** (i / 59.0))
                base = min(60.0 * t / dec, 60.0)
                e = sum(w * math.log(max(base + a + b, 1e-3) / max(x, 1e-3)) ** 2 for w, a, b, x in zip(weights, sh, sl, want))
                if best is None or e < best[0]:
                    best = (e, dec, hd, ld)
    return (best[1], sb, float(best[2]), float(best[3]), 20000.0, 0.7, 2.5, None)


def reverb(v, out, notes):
    """1.7: two chains of six Diffuser Delays (1..6 x 16.667 ms x size, coefficient 0.72 fb + 0.12, all moved by one
    sine), each chain's output through HP -> LP one-poles x fb into the other chain; out = (1 - X) dry + X chain."""
    x = v(3038, 0.0)
    if x <= 0:
        return 0.0
    size, fb, lp, hp = v(3090, 0.84), v(3091, 0.96), v(3141, 94.0), v(3144, 27.0)
    fit = None
    for k, val in REVERB.items():
        if abs(k[0] - size) < 0.006 and abs(k[1] - fb) < 0.006 and abs(k[2] - lp) < 0.6 and abs(k[3] - hp) < 0.6:
            fit = val
    if fit is None:
        fit = reverb_formula(round(size, 3), round(fb, 3), round(lp, 1), round(hp, 1))
        notes.append('reverb: these values were not fitted by rendering (formula)')
    decay, sb, hidamp, lodamp, lowpass, late, delta = (float(q) for q in fit[:7])
    x = clip(x, 0.0, 1.0)
    if x >= 0.9999:
        mix, gain = 1.0, delta
    else:
        rho = x / (1.0 - x) * 10.0 ** (delta / 20.0)   # wet over dry, with the Box's wet `delta` dB quieter
        mix = rho * rho / (1.0 + rho * rho)            # mixerProRvb: dry sqrt(1 - mix) + wet sqrt(mix)
        gain = db((1.0 - x) * math.sqrt(1.0 + rho * rho))
    rate = mtof(100.0 * v(3114, 0.47) - 100.0)         # the sine's pitch = 100 fader - 100
    depth = v(3115, 0.23)                              # ms on each of the six delays
    out['Reverb_On'] = True
    out['Reverb_Mix'] = clip(mix, 0.0, 1.0)
    out['Reverb_Decay'] = clip(decay, 0.05, 30.0)
    out['Reverb_Size'] = clip(sb, 0.0, 60.0)
    out['Reverb_Predelay'] = 0.0
    out['Reverb_Late'] = clip(late, 0.0, 1.0)
    out['Reverb_Spread'] = 0.0
    out['Reverb_Lowpass'] = clip(lowpass, 20.0, 20000.0)
    out['Reverb_Hi_Damp'] = clip(hidamp, 0.0, 60.0)
    out['Reverb_Lo_Damp'] = clip(lodamp, 0.0, 60.0)
    out['Reverb_Mod_Rate'] = clip(rate, 0.001, 20.0)
    out['Reverb_Spin'] = clip(8.1 * depth * box_loop_time(sb) / max(0.35 * size, 1e-3), 0.0, 20.0)
    out['Reverb_Wander'] = 0.0
    return gain


# ------------------------------------------------------------------------------------------------ all
def convert(values, bpm=120.0):
    v = _Values(values)
    out = dict(DEFAULTS)
    notes = []
    makeup = compressor(v, out, notes)                 # dB after the compressor, before the rest
    eq_on = eq(v, out)
    gain = cabinet(v, out, eq_on, notes)
    gain += delay(v, out, bpm, notes)
    gain += reverb(v, out, notes)
    gain += db(v(20698, 1.0))                          # output gain 1..10 (1 in all 210 presets)
    if out['Comp_On']:
        total = makeup + gain
        out['Comp_Makeup'] = clip(total, -24.0, 24.0)
        gain = total - out['Comp_Makeup']
    if (v(40067, 0.0) or 0.0) > 0:
        notes.append('sub oscillator on (level %g): before the compressor, not an effect (see the oscillator part)' % v(40067))
    out['_gain_dB'] = round(gain, 3)
    out['_notes'] = notes
    for k, x in out.items():
        if isinstance(x, float):
            out[k] = round(x, 5)
    return out


if __name__ == '__main__':
    import json
    import sys
    legacy = json.load(open(sys.argv[1] if len(sys.argv) > 1 else
                            '/private/tmp/claude-501/s/082639364471/scratchpad/sgd/ens/spec/legacy_values.json'))
    want = sys.argv[2] if len(sys.argv) > 2 else None
    for key, preset in legacy.items():
        if preset.get('file') != 'pc17' or (want and key != want):
            continue
        r = convert(preset['controls'])
        on = [s for s in ('Comp', 'EQ', 'Echo', 'Reverb') if r[s + '_On']]
        print(key, preset['name'], on, 'gain %+.1f dB' % r['_gain_dB'], '; '.join(r['_notes'])[:160] if want is None else '')
        if want:
            print(json.dumps({k: x for k, x in r.items() if k.split('_')[0] in on or k.startswith('_')}, indent=1))
