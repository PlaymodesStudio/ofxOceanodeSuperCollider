#!/usr/bin/env python3
"""MultiNotch measurements.   multinotch_test.py <work dir>
 - still notches (rate 0): depth and place of each notch from a white-noise spectrum
 - mix 0 and depth 0 pass the input
 - an audio-rate cable sweeping the centre over its whole range, at the extremes of width: finite, bounded
 - reset: two notes started off the block grid get the same movement
"""
import sys, pathlib
from common import *
work = pathlib.Path(sys.argv[1]); H = helpers(work); ok = True
SRC = 'Effect/Filter/multiNotch.scd'
d1, t1 = build(work, SRC, 1); d2, t2 = build(work, SRC, 2); d16, t16 = build(work, SRC, 16)
print('compile n=1 %.1f s, n=2 %.1f s, n=16 %.1f s (%d kB)' % (t1, t2, t16, d16.stat().st_size // 1024))
def run(src, dur, srckw, pre=None, **kw):
    s = Score().load(H, d1).new(0, src, 900, out=16, **srckw)
    if pre: pre(s)
    s.new(0, 'MultiNotch1', 1000, out=0, **{'in': 16}, **{k: v for k, v in kw.items() if k != 'cables'})
    for name, bus in kw.get('cables', {}).items(): s.cable(0, 1000, name, bus)
    s.new(0, 'RBCopy', 1001, out=1, **{'in': 16})
    x = s.render(work / 'mn.wav', dur, 2)
    return x[0], x[1]
def spectrum(x):
    seg = 8192; w = np.hanning(seg)
    return np.mean([np.abs(np.fft.rfft(x[i:i + seg] * w)) ** 2 for i in range(SR, len(x) - seg, seg // 2)], axis=0)
y, x = run('RBWhite', 12.0, dict(amp=0.25), rate=0, amount=0, notches=4, spread=12, cutp=84, width=0.3)
g = 10 * np.log10(spectrum(y) / spectrum(x)); fr = np.fft.rfftfreq(8192, 1 / SR)
want = [1046.5 * 2 ** ((k - 1.5)) for k in range(4)]
for f in want:
    i = np.argmin(np.abs(fr - f)); j = i - 6 + np.argmin(g[i - 6:i + 7])
    print('notch wanted at %7.1f Hz: deepest %6.1f dB at %7.1f Hz' % (f, g[j], fr[j])); ok &= g[j] < -18
between = g[np.argmin(np.abs(fr - 200))]; print('at 200 Hz %.2f dB, at 12 kHz %.2f dB' % (between, g[np.argmin(np.abs(fr - 12000))])); ok &= abs(between) < 0.5
for nm, kw in (('mix 0', dict(mix=0)), ('depth 0', dict(depth=0))):
    y, x = run('RBWhite', 2.0, dict(amp=0.25), **kw); e = db(rms(y - x)) - db(rms(x)); print('%s: difference from the input %.1f dB' % (nm, e)); ok &= e < -100
# peaks grow a little with any notch (it shifts phases); what must not happen is a blow-up.
# The centre swept over its whole range at 2 kHz is audio-rate FM of eight filters: reported apart.
worst = {False: 0, True: 0}
for src, amp in (('RBWhite', 0.25), ('RBReese', 0.5)):
    for width in (0.02, 0.3, 2):
        for lo, hi, f in ((20, 135, 30), (20, 135, 2000), (100, 135, 7), (60, 108, 20), (84, 84, 1)):
            for rate, amount in ((20, 48), (0.3, 12)):
                y, x = run(src, 3.0, dict(amp=amp), pre=lambda s: s.new(0, 'RBLfo', 901, out=18, freq=f, lo=lo, hi=hi),
                           cables=dict(cutp=18), width=width, notches=8, spread=36, rate=rate, amount=amount)
                fin = bool(np.all(np.isfinite(y))); g = np.max(np.abs(y)) / np.max(np.abs(x)); fm = f == 2000
                worst[fm] = max(worst[fm], g); ok &= fin and g < (20 if fm else 2.5)
print('moving notches (8 notches, widths 0.02..2, LFOs up to 20 Hz +-48 semitones, centre by audio cable):')
print('  centre swept at 1..30 Hz, 48 cases: worst peak x%.2f of the input' % worst[False])
print('  centre swept 20..135 at 2 kHz, 12 cases: worst peak x%.2f of the input' % worst[True])
T1, T2 = 0.1 + 37 / SR, 1.6 + 1013 / SR
for cab in (0, 1):
    s = Score().load(H, d1).new(0, 'RBTwoGates', 899, out=20, t1=T1, t2=T2, level=0.2).new(0, 'RBSine', 900, out=16, freq=1046.5, amp=0.5)
    s.new(0, 'MultiNotch1', 1000, out=0, **{'in': 16}, rate=2, amount=12, notches=3)
    if cab: s.cable(0, 1000, 'reset', 20)
    x = s.render(work / 'mn.wav', 3.2, 1)[0]
    env = lambda t: np.array([rms(x[i:i + 480]) for i in range(round(t * SR), round(t * SR) + SR, 480)])
    e = db(rms(env(T1) - env(T2))) - db(rms(env(T1)))
    print('reset %s: movement of note 2 vs note 1 (level of a sine over 1 s) %.1f dB' % ('cabled' if cab else 'not used', e))
    ok &= (e < -30) if cab else (e > -20)
print('OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
