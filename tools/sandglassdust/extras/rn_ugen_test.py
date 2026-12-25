# (a) RegisterNoise (the UGen in the plugin given) against the register model, sample for sample.
#   python3.14 rn_ugen_test.py <folder with OceanodePrimitives.scx>
#  1. from position 0, 160 s: every sample equals b[n] of the recurrence (the whole REAPER stem's stream)
#  2. jumps: position set + resync at mid-block times; after the jump's block start the output is b[P..] for
#     the ten note positions of the report (their states are the report's), 0, a negative and far positions
#  3. check / tolerance: a check within tolerance does not jump, one beyond it does; fine + scale (beats x spb) jump
import os, sys, numpy as np
from xlib import *
import rnmodel as M
PLUG = sys.argv[1]
W = SCRATCH + '/rnugen'; os.makedirs(W, exist_ok=True)
plugins = [SC + '/Scsynth/bin/plugins', PLUG]

# 1. free run from 0
dur = 160.0
y = render([(0.0, msg('/s_new', 'xRN', 1000, 0, 0, 'pos', 0.0))], W + '/r.wav', dur, SCRATCH + '/helpers', nch=1, plugins=plugins)[:, 0]
n = int(dur * SR) - 64; ref = M.signs(0, n)
bad = int(np.count_nonzero(y[:n] != ref))
print('1. free run from position 0: %d samples, %d differ from the recurrence (values only +1/-1: %s)' % (n, bad, set(np.unique(y[:n])) <= {-1.0, 1.0}))

# 2. jumps
rng = np.random.default_rng(20261225)
P = [s for s, _, _, _ in M.note_samples()] + [0, 1, 12345, -12345, 6879600, int(rng.integers(1e7, 1e8)), int(rng.integers(1e9, 4e9))]
SEG = 70 * 64
ev = [(0.0, msg('/s_new', 'xRN', 1000, 0, 0, 'pos', 0.0))]
times = []
for k, p in enumerate(P):
    t = ((k + 1) * SEG + 32) / SR; times.append(t)
    # positions above 2^24 do not fit a float32: coarse part in pos, the rest in fine (as the SynthDef does)
    coarse = float(np.float32(p)); fine = float(p - coarse)
    ev.append((t, msg('/n_set', 1000, 'pos', coarse, 'fine', fine, 'scale', 1.0, 't_res', 1.0)))
y = render(ev, W + '/r.wav', (len(P) + 2) * SEG / SR, SCRATCH + '/helpers', nch=1, plugins=plugins)[:, 0]
ok = 0
for k, (p, t) in enumerate(zip(P, times)):
    b0 = int(t * SR) // 64 * 64; L = SEG - 64
    r = M.signs(p, L); hit = [s for s in (b0, b0 + 64) if np.array_equal(y[s:s + L], r)]
    stp = '%08X' % M.state_at(p)
    print('2. jump to %11d at %.5f s: %s  (output from sample %s; state %s%s)' % (p, t, 'OK' if hit else 'FAIL', hit[0] if hit else '-', stp,
          ', report ' + ('%08X' % M.STATES[k]) if k < 10 else ''))
    ok += bool(hit)
print('2. %d of %d jumps exact' % (ok, len(P)))

# 3. check / tolerance and beats x samples-per-beat
ev = [(0.0, msg('/s_new', 'xRN', 1000, 0, 0, 'pos', 0.0, 'tol', 1024.0))]
t1 = (100 * 64 + 10) / SR; t2 = (200 * 64 + 10) / SR; t3 = (300 * 64 + 10) / SR
ev.append((t1, msg('/n_set', 1000, 'pos', 100 * 64 + 500.0, 't_chk', 1.0)))        # 500 samples off: within 1024, no jump
ev.append((t2, msg('/n_set', 1000, 'pos', 200 * 64 + 5000.0, 't_chk', 1.0)))       # 5000 off: jumps
ev.append((t3, msg('/n_set', 1000, 'pos', 1024.0, 'fine', 3.25, 'scale', M.SPB, 't_res', 1.0)))   # beat 1027.25 at 80 BPM
y = render(ev, W + '/r.wav', 400 * 64 / SR, SCRATCH + '/helpers', nch=1, plugins=plugins)[:, 0]
a = np.array_equal(y[:200 * 64], M.signs(0, 200 * 64))
b = np.array_equal(y[200 * 64:300 * 64], M.signs(200 * 64 + 5000, 100 * 64))
c = np.array_equal(y[300 * 64:400 * 64 - 64], M.signs(int(np.floor(1027.25 * M.SPB + 0.5)), 100 * 64 - 64))
print('3. check 500 samples off (tolerance 1024) keeps running: %s; check 5000 off jumps: %s; beats (1024 + 3.25) x 33075 jumps to %d: %s'
      % (a, b, int(np.floor(1027.25 * M.SPB + 0.5)), c))
os.remove(W + '/r.wav')
