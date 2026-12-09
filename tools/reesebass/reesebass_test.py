#!/usr/bin/env python3
"""ReeseBass checks and demo renders.   reesebass_test.py <work dir> [<demo dir>]
 - a note by value and by audio cable: sounds, bounded, silent before and after
 - the gate is a level; Reset: two notes off the block grid are the same note; Free: they are not
 - the sub's level does not depend on the drive; the saws' aliasing at a high note
 - every curve x filter at the extremes, audio-rate cutoff sweeps: finite, bounded
 - compile time and render speed at 16 channels
"""
import sys, pathlib, time
from common import *
work = pathlib.Path(sys.argv[1]); H = helpers(work); ok = True
SRC = 'Source/Special/reesebass.scd'
D = {}
for n in (1, 2, 16):
    D[n], t = build(work, SRC, n); print('compile n=%d: %.1f s, %d kB' % (n, t, D[n].stat().st_size // 1024)); ok &= t < 30
T1, T2 = 0.1 + 37 / SR, 1.6 + 1013 / SR
def notes(cable, dur=3.2, glevel=1, **kw):
    s = Score().load(H, D[1])
    s.new(0, 'ReeseBass1', 1000, action=0, out=0, **kw)
    if cable:
        s.new(0, 'RBTwoGates', 900, action=0, out=20, t1=T1, t2=T2, len=1.0, level=glevel).cable(0, 1000, 'gate', 20)
    else:
        for t in (0.1, 1.6): s.set(t, 1000, gate=glevel).set(t + 1.0, 1000, gate=0)
    return s.render(work / 'rb.wav', dur, 1)[0]
seg = lambda x, t, d: x[round(t * SR):round((t + d) * SR)]
for cable in (0, 1):
    x = notes(cable)
    a, b = seg(x, T1 + 0.2, 0.7), seg(x, T2 + 0.2, 0.7)
    print('gate by %s: note rms %.1f dB, peak %.2f, before %.1e, 0.4 s after the release %.1e' % ('cable' if cable else 'value', db(rms(a)), np.max(np.abs(x)), np.max(np.abs(x[:4000])), np.max(np.abs(seg(x, T2 + 1.4, 0.15)))))
    ok &= bool(np.all(np.isfinite(x))) and rms(a) > 0.05 and np.max(np.abs(x)) <= 0.501 and np.max(np.abs(x[:4000])) < 1e-6 and np.max(np.abs(seg(x, T2 + 1.4, 0.15))) < 1e-3
# created with the gate already up (a loaded preset): the note starts with the synth
s = Score().load(H, D[1]).new(0, 'ReeseBass1', 1000, out=0, gate=1, levels=1).set(1.0, 1000, gate=0)
x = s.render(work / 'rb.wav', 1.6, 1)[0]
print('created with gate 1: rms %.1f dB in the first second, %.1e 0.5 s after the release' % (db(rms(x[SR // 10:SR])), np.max(np.abs(x[int(1.5 * SR):]))))
ok &= rms(x[SR // 10:SR]) > 0.05 and np.max(np.abs(x[int(1.5 * SR):])) < 1e-3
x1, x3 = notes(1), notes(1, glevel=0.3)
print('gate level 0.3: %.1f dB under level 1 (expected -10.5)' % (db(rms(seg(x3, T1 + 0.2, 0.7))) - db(rms(seg(x1, T1 + 0.2, 0.7)))))
ok &= abs(db(rms(seg(x3, T1 + 0.2, 0.7))) - db(rms(seg(x1, T1 + 0.2, 0.7))) + 10.46) < 0.3
for retrig, name, cable in ((1, 'Reset', 1), (1, 'Reset', 0), (0, 'Free', 1)):
    x = notes(cable, retrig=retrig); t1, t2 = (T1, T2) if cable else (0.1, 1.6)
    e = [db(rms(seg(x, t1 + a, b - a) - seg(x, t2 + a, b - a))) - db(rms(seg(x, t1 + a, b - a))) for a, b in ((0, 0.1), (0.1, 0.3), (0.3, 0.9))]
    print('%-5s (gate by %s): second note vs first: first 100 ms %.1f dB, 100..300 ms %.1f dB, 300..900 ms %.1f dB' % (name, 'cable' if cable else 'value', *e))
    ok &= (e[0] < -15 and e[2] < -60) if retrig else (e[2] > -20)
# a new pitch on a new note arrives at once (no slide), with glide it slides
def pitch_at(x, t):
    y = seg(x, t, 0.03); z = np.nonzero((y[:-1] < 0) & (y[1:] >= 0))[0]; return SR / np.mean(np.diff(z)) if len(z) > 2 else 0
for glide in (0, 0.2):
    s = Score().load(H, D[1]).new(0, 'ReeseBass1', 1000, out=0, levels=1, unison=1, sub=0, notchdepth=0, drive=0, drive2=0, ott=0, cutp=60, cutp2=135, glide=glide, pitch=45)
    s.set(0.1, 1000, gate=1).set(0.5, 1000, gate=0).set(0.7, 1000, gate=1, pitch=57)
    x = s.render(work / 'rb.wav', 1.4, 1)[0]; f = [pitch_at(x, 0.7 + a) for a in (0.005, 0.1, 0.6)]
    print('glide %.1f: note A2 (110 Hz) then A3 (220 Hz): pitch 5 / 100 / 600 ms into the new note %.0f / %.0f / %.0f Hz' % (glide, *f))
    ok &= (abs(f[0] - 220) < 12) if glide == 0 else (f[0] < 180 and abs(f[2] - 220) < 6)
# the sub under the drive
def tone(x, f):
    w = np.hanning(len(x)); p = np.abs(np.fft.rfft(x * w)); fr = np.fft.rfftfreq(len(x), 1 / SR)
    return db(p[np.argmin(np.abs(fr - f))] / (np.sum(w) / 2))
subs = []
for dr in (0, 36):
    x = notes(1, drive=dr, drive2=dr, levels=1); subs.append(tone(seg(x, T1 + 0.2, 0.7), 55.0))
print('sub 55 Hz with both drives at 0 / 36 dB: %.2f / %.2f dBFS' % tuple(subs)); ok &= abs(subs[0] - subs[1]) < 1.0
x = notes(1, sub=0, levels=1); print('sub off: 55 Hz at %.1f dBFS (what the saws leave there)' % tone(seg(x, T1 + 0.2, 0.7), 55.0))
# the saw alone, high: energy off the harmonics
f0 = 2 ** ((96 - 69) / 12) * 440
x = notes(1, pitch=96, unison=1, detune=100, notchdepth=0, drive=0, drive2=0, cutp=135, cutp2=135, ott=0, sub=0, xover=40, levels=1)
y = seg(x, T1 + 0.2, 0.7); w = np.blackman(len(y)); p = np.abs(np.fft.rfft(y * w)) ** 2; fr = np.fft.rfftfreq(len(y), 1 / SR)
keep = (fr > 30) & np.all([np.abs(fr - k * f0) > 12 for k in range(1, int(SR / 2 / f0) + 1)], axis=0)
al = 10 * np.log10(np.sum(p[keep]) / np.sum(p)); print('one saw at C7 (2093 Hz), nothing driven: aliases %.1f dB of the output' % al); ok &= al < -40
# extremes
worst = 0; cases = 0
for curve in range(4):
    for filt in range(4):
        for ext in (dict(drive=36, drive2=36, res=1, res2=1, fm=1, fmratio=8, unison=6, detune=100, notchrate=20, notchamt=48, notchwidth=0.02, ott=1),
                    dict(drive=0, drive2=0, res=1, res2=1, cutp=20, cutp2=20, pitch=0, ott=1, sub=1),
                    dict(drive=36, drive2=36, res=1, res2=1, cutp=135, cutp2=135, pitch=127, glide=2, attack=0.001, release=0.005, phasespread=0)):
            s = Score().load(H, D[1]).new(0, 'RBLfo', 901, action=0, out=18, freq=[30, 2000][filt % 2], lo=20, hi=135)
            s.new(0, 'RBTwoGates', 900, action=0, out=20, t1=T1, t2=0.9, len=0.4).new(0, 'ReeseBass1', 1000, out=0, levels=1, curve=curve, curve2=3 - curve, filter=filt, filter2=3 - filt, **ext)
            s.cable(0, 1000, 'gate', 20).cable(0, 1000, 'cutp', 18).cable(0.5, 1000, 'cutp2', 18).cable(0.5, 1000, 'notchcutp', 18)
            x = s.render(work / 'rb.wav', 1.6, 1)[0]; cases += 1
            fin = bool(np.all(np.isfinite(x))); worst = max(worst, np.max(np.abs(x))); ok &= fin and np.max(np.abs(x)) <= 1.0001
print('%d extreme cases (curves x filters, cutoffs swept by audio cable at 30 Hz and 2 kHz): finite, worst peak %.3f' % (cases, worst))
# loudness of the stages at the defaults
for nm, kw in (('defaults', {}), ('ott 0', dict(ott=0)), ('ott 1', dict(ott=1)), ('drives 0', dict(drive=0, drive2=0)), ('drives 36', dict(drive=36, drive2=36)), ('no notches', dict(notchdepth=0)), ('sub 0', dict(sub=0))):
    x = notes(1, levels=1, **kw); a = seg(x, T1 + 0.2, 0.7); print('  %-11s rms %6.1f dB  peak %.2f' % (nm, db(rms(a)), np.max(np.abs(a))))
# 16 voices: render speed, channels independent
s = Score().load(H, D[16]).new(0, 'ReeseBass16', 1000, out=0, gate=[1] * 16, pitch=[28 + k for k in range(16)], levels=[1] * 8 + [0] * 8)
t = time.time(); x = s.render(work / 'rb16.wav', 10.0, 16); t = time.time() - t
print('16 voices, 10 s render in %.1f s (%.0f%% of real time, load and file writing included); channels 9..16 at levels 0: peak %.1e' % (t, t * 10, np.max(np.abs(x[8:]))))
ok &= bool(np.all(np.isfinite(x))) and np.max(np.abs(x[8:])) < 1e-6 and all(rms(x[k][SR:]) > 0.05 for k in range(8))
print('OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
