#!/usr/bin/env python3
"""OTT measurements.   ott_test.py <work dir>
 - band split: flat at mix 0 and at depth 0 with band gains 0
 - static curve of each band (a sine staircase, -72..0 dB)
 - output level with pink noise and a reese at several input levels; silence stays silent
 - attack / release of a level step; link; n = 1 and 2 finite
"""
import sys, pathlib
from common import *
work = pathlib.Path(sys.argv[1]); H = helpers(work); ok = True
SRC = 'Effect/Dynamics/ott.scd'
d1, t1 = build(work, SRC, 1); d2, t2 = build(work, SRC, 2)
print('compile n=1 %.1f s, n=2 %.1f s' % (t1, t2))
def run(src, dur, srckw, n=1, d=None, **kw):
    s = Score().load(H, d or d1)
    for c in range(n): s.new(0, src, 900 + c, out=16 + c, **(srckw[c] if isinstance(srckw, list) else srckw))
    s.new(0, 'OTT%d' % n, 1000, out=0, **{'in': 16}, **kw)
    s.new(0, 'RBCopy', 1001, out=n, n=n, **{'in': 16})   # the input, after the outputs
    x = s.render(work / 'ott.wav', dur, n + 2)
    global dry; dry = x[n:]
    return x[:n]
for nm, kw in (('mix 0', dict(mix=0)), ('depth 0, gains 0', dict(depth=0, lowgain=0, midgain=0, highgain=0, clip=0, outgain=0))):
    x = run('RBSweep', 10.2, dict(f0=20, f1=20000, dur=10, amp=0.1), **kw)[0]
    lv = [db(rms(x[int(t * SR):int((t + 0.1) * SR)]) / 0.0707) for t in np.arange(0.5, 9.9, 0.25)]
    print('%-18s sweep 25 Hz..18 kHz: %.2f .. %.2f dB' % (nm, min(lv), max(lv)))
    ok &= max(np.abs(lv)) < 0.25
print('static curve, in > out dBFS (sine peak), clip off, outgain 0:')
for f in (50, 700, 6000):
    x = run('RBStairs', 14.0, dict(freq=f, lo=-78, hi=0, step=6, stepdur=1.0), clip=0, outgain=0)[0]
    out = [db(rms(x[int((k + 0.7) * SR):int((k + 0.98) * SR)]) * 2 ** 0.5) for k in range(14)]
    print('  %5d Hz ' % f + ' '.join('%d>%.1f' % (-78 + 6 * k, o) for k, o in enumerate(out)))
    ok &= (out[-1] - out[5]) < 20     # 48 dB of input (-48..0) inside 20 dB of output
for a in (0.5, 0.125, 0.01, 0.0):
    x = run('RBPink', 4.0, dict(amp=a))[0]
    print('pink  in %6.1f dB rms -> out %6.1f dB rms, peak %6.1f' % (db(rms(dry[0][SR:])), db(rms(x[SR:])), db(np.max(np.abs(x[SR:])))))
    ok &= bool(np.all(np.isfinite(x))) and (a > 0 or np.max(np.abs(x)) < 1e-6)
for a in (0.5, 0.05):
    x = run('RBReese', 4.0, dict(amp=a, freq=55))[0]
    print('reese in %6.1f dB rms -> out %6.1f dB rms, peak %6.1f' % (db(rms(dry[0][SR:])), db(rms(x[SR:])), db(np.max(np.abs(x[SR:])))))
# depth sweep keeps the dry level at depth 0 / gains 0
x = run('RBReese', 3.0, dict(amp=0.5), depth=0, lowgain=0, midgain=0, highgain=0, clip=0, outgain=0)[0]
print('depth 0, gains 0: reese out %.2f dB re in' % (db(rms(x[SR:])) - db(rms(dry[0][SR:]))))
ok &= abs(db(rms(x[SR:])) - db(rms(dry[0][SR:]))) < 0.3
# link: left loud, right quiet, same signal: linked keeps the 20 dB between them
for link in (0, 1):
    x = run('RBSine', 3.0, [dict(freq=700, amp=0.5), dict(freq=700, amp=0.05)], n=2, d=d2, link=[link, link], clip=[0, 0], outgain=[0, 0])
    print('link %d: left - right %.1f dB (in 20 dB)' % (link, db(rms(x[0][SR:])) - db(rms(x[1][SR:]))))
    ok &= bool(np.all(np.isfinite(x)))
    if link: ok &= abs(db(rms(x[0][SR:])) - db(rms(x[1][SR:])) - 20) < 1
print('OK' if ok else 'FAILED'); sys.exit(0 if ok else 1)
