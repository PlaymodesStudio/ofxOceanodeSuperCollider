#!/usr/bin/env python3
"""Distortion audit and MultibandDrive checks.   distortion_test.py <work dir>
 1. Aliasing of the distortion defs: a 1244.5 Hz sine at -6 dBFS driven hard; the energy that is
    not on a harmonic of it (folded back from above Nyquist), relative to the output.
 2. MultibandDrive: all bands Clean passes the input; a clean low band keeps the sub's level under a
    driven mid; every curve finite at the extremes; levels; compile time.
"""
import sys, pathlib
from common import *
work = pathlib.Path(sys.argv[1]); H = helpers(work); ok = True
F0 = 1244.5
def inharmonic(x):
    """dB of the energy away from the harmonics of F0, relative to the whole output."""
    x = x[SR:SR + 4 * SR]; w = np.blackman(len(x)); p = np.abs(np.fft.rfft(x * w)) ** 2
    fr = np.fft.rfftfreq(len(x), 1 / SR); keep = np.ones(len(p), bool)
    for k in range(0, int(SR / 2 / F0) + 1):
        keep &= np.abs(fr - k * F0) > 8
    keep &= fr > 30
    return 10 * np.log10(np.sum(p[keep]) / np.sum(p) + 1e-30), 10 * np.log10(1 - p[np.abs(fr - F0) <= 8].sum() / np.sum(p) + 1e-30)
def run(defpath, name, dur=5.2, src='RBSine', srckw=None, **kw):
    s = Score().load(H, defpath).new(0, src, 900, out=16, **(srckw or dict(freq=F0, amp=0.5)))
    s.new(0, name, 1000, out=0, **{'in': 16}, **kw).new(0, 'RBCopy', 1001, out=1, **{'in': 16})
    x = s.render(work / 'dist.wav', dur, 2); return x[0], x[1]
CASES = [   # source, def name, settings for about +24 dB into the curve
    ('Effect/Distortion/tanh.scd', 'Tanh', dict(drive=16, mix=1)),
    ('Effect/Distortion/hardclip.scd', 'HardClip', dict(drive=16, mix=1)),
    ('Effect/Distortion/distort.scd', 'Distort', dict(pregain=0.45, type=5, mix=1)),
    ('Effect/Distortion/sineshaper.scd', 'SineShaper', dict(level=16, mix=1)),
    ('Effect/Distortion/wavefold.scd', 'WaveFold', dict(amount=0.9, mix=1)),
    ('Effect/Distortion/softsaturator.scd', 'SoftSaturator', dict(amount=0.9, mix=1)),
    ('Effect/Distortion/roar.scd', 'Roar', dict(drive=24, amount=1, feedamt=-90, tone=0, filterfreq=20000, filterpre=0)),
    ('Effect/Distortion/multibandhardclip.scd', 'MultibandHardClip', None),
    ('Effect/Distortion/saturatorpro.scd', 'SaturatorPro', dict(drive=24, autogain=0)),
    ('Effect/Distortion/tubesat.scd', 'TubeSat', dict(drive=24, autogain=0)),
    ('Effect/Distortion/multibandDrive.scd', 'MultibandDrive', dict(midtype=1, middrive=24, autogain=0)),
    ('Effect/Distortion/multibandDrive.scd', 'MultibandDrive', dict(midtype=2, middrive=24, autogain=0)),
    ('Effect/Distortion/multibandDrive.scd', 'MultibandDrive', dict(midtype=3, middrive=24, autogain=0)),
    ('Effect/Distortion/multibandDrive.scd', 'MultibandDrive', dict(midtype=4, middrive=24, autogain=0)),
]
print('aliasing: 1244.5 Hz sine at -6 dBFS, about +24 dB of drive')
print('  %-22s %-34s %9s %10s %8s' % ('def', 'settings', 'out rms', 'harmonics', 'aliases'))
names = 'Clean Tanh Hard Fold Tube'.split()
for src, name, kw in CASES:
    if kw is None: continue
    try: d, _ = build(work, src, 1)
    except Exception as e: print('  %-22s does not compile here: %s' % (name, str(e).strip().splitlines()[-1][:80])); continue
    y, x = run(d, name + '1', **kw)
    al, thd = inharmonic(y); label = ('mid ' + names[int(kw['midtype'])]) if 'midtype' in kw else ' '.join('%s=%s' % i for i in kw.items())[:34]
    print('  %-22s %-34s %6.1f dB %7.1f dB %6.1f dB' % (name, label, db(rms(y[SR:])), thd, al))
    if name == 'MultibandDrive': ok &= al < -45 and thd > -25

# MultibandDistortion: its drive now goes into the tanh (it was a gain after it)
MBD = 'Effect/Distortion/multibanddistortion.scd'
dn, _ = build(work, MBD, 1); do, _ = build(work, MBD, 1, git_old('synthdefs/' + MBD).replace("""distortedLow = (low * lowDrive).tanh;
	distortedMid = (mid * midDrive).tanh;
	distortedHigh = (high * highDrive).tanh;""", """distortedLow = low.tanh * lowDrive;
	distortedMid = mid.tanh * midDrive;
	distortedHigh = high.tanh * highDrive;"""), 'MultibandDistortionOld')
assert 'low.tanh * lowDrive' in (work / 'MultibandDistortionOld_src.scd').read_text()
for amp, drive in ((0.5, 1), (0.02, 5), (0.5, 5), (0.5, 10)):
    s = Score().load(H, dn, do).new(0, 'RBReese', 900, out=16, freq=110, amp=amp)
    kw = dict(lowdrive=drive, middrive=drive, highdrive=drive, mix=1)
    s.new(0, 'MultibandDistortion1', 1000, out=0, **{'in': 16}, **kw).new(0, 'MultibandDistortionOld1', 1001, out=1, **{'in': 16}, **kw)
    x = s.render(work / 'dist.wav', 3.0, 2); a, b = x[0][SR:], x[1][SR:]
    print('MultibandDistortion, reese at %5.1f dB peak, drives %2d: new %6.1f dB rms peak %.2f | old %6.1f dB rms peak %.2f | difference %.1f dB' % (db(amp), drive, db(rms(a)), np.max(np.abs(a)), db(rms(b)), np.max(np.abs(b)), db(rms(a - b)) - db(rms(b))))
    if drive == 1: ok &= db(rms(a - b)) - db(rms(b)) < -120
    ok &= bool(np.all(np.isfinite(a))) and np.max(np.abs(a)) <= 3.0
y, x = run(dn, 'MultibandDistortion1', lowdrive=10, middrive=10, highdrive=10, mix=1); al, thd = inharmonic(y)
print('MultibandDistortion, 1244.5 Hz sine, drives 10: harmonics %.1f dB (were -27.6), aliases %.1f dB' % (thd, al)); ok &= thd > -15

SRC = 'Effect/Distortion/multibandDrive.scd'
d1, t1 = build(work, SRC, 1); d16, t16 = build(work, SRC, 16)
print('MultibandDrive compile n=1 %.1f s, n=16 %.1f s (%d kB)' % (t1, t16, d16.stat().st_size // 1024))
y, x = run(d1, 'MultibandDrive1', 3.0, 'RBPink', dict(amp=0.25), lowtype=0, midtype=0, hightype=0)
s = Score().load(H, d1).new(0, 'RBPink', 900, out=16, amp=0.25).new(0, 'MultibandDrive1', 1000, out=0, **{'in': 16}, mix=0).new(0, 'MultibandDrive1', 1002, out=1, **{'in': 16}, lowtype=0, midtype=0, hightype=0)
z = s.render(work / 'dist.wav', 3.0, 2); e = db(rms(z[0][SR:] - z[1][SR:])) - db(rms(z[0][SR:]))
print('all bands Clean vs Mix 0: difference %.1f dB; level re input %.2f dB' % (e, db(rms(y[SR:])) - db(rms(x[SR:])))); ok &= e < -100
# a 50 Hz sub under a driven mid: the sub's level must not move
for drive in (0, 36):
    s = Score().load(H, d1).new(0, 'RBSine', 900, out=16, freq=50, amp=0.5).new(0, 'RBReese', 901, out=16, freq=440, amp=0.5)
    s.new(0, 'MultibandDrive1', 1000, out=0, **{'in': 16}, middrive=drive, highdrive=drive, midtype=2, hightype=3)
    y = s.render(work / 'dist.wav', 4.0, 1)[0][SR:]; w = np.hanning(len(y)); p = np.abs(np.fft.rfft(y * w)); fr = np.fft.rfftfreq(len(y), 1 / SR)
    sub = db(p[np.argmin(np.abs(fr - 50))] / (np.sum(w) / 2)); print('sub 50 Hz at -6.0 dBFS under mid/high drive %2d dB: comes out at %.2f dBFS, total rms %.1f dB' % (drive, sub, db(rms(y))))
    ok &= abs(sub + 6.0) < 0.5
worst = 0
for t in range(5):
    for drive in (0, 36):
        for bias in (0, 1):
            for auto in (0, 1):
                y, x = run(d1, 'MultibandDrive1', 1.5, 'RBReese', dict(freq=55, amp=1.0), lowtype=t, midtype=t, hightype=t, lowdrive=drive, middrive=drive, highdrive=drive, bias=bias, autogain=auto)
                fin = bool(np.all(np.isfinite(y))); worst = max(worst, np.max(np.abs(y))); ok &= fin and np.max(np.abs(y)) < 7   # autogain off: three bands at their ceilings (Tube's is 2 on one side)
print('5 curves x drive 0/36 x bias 0/1 x autogain: finite, worst peak %.2f' % worst)
for drive in (0, 12, 24, 36):
    y, x = run(d1, 'MultibandDrive1', 3.0, 'RBReese', dict(freq=55, amp=0.5), lowtype=1, lowdrive=drive, middrive=drive, highdrive=drive)
    print('autogain, all bands Tanh at %2d dB: out %.1f dB rms (in %.1f)' % (drive, db(rms(y[SR:])), db(rms(x[SR:]))))
print('OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
