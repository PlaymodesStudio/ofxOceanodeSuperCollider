# MetaVerb: the installed builds (before Lforate) against the new builds at the default Lforate 1, sample for sample.
#   python3.14 mv_nulltest.py <old build folder> <new build folder>
# Both folders hold MetaVerb1.scsyndef and MetaVerb2.scsyndef. Parameter sets: the two presets that use MetaVerb
# (DEBUG/36 flutepro, GENERATIVE_MUSIC/206 Prism), the defaults, and seeded random sets, some moved during the render.
import os, sys, shutil, numpy as np
from xlib import *

OLD, NEW = sys.argv[1], sys.argv[2]
W = SCRATCH + '/mvnull'; os.makedirs(W, exist_ok=True)
rng = np.random.default_rng(20261225)

# input: clicks, noise bursts and sine pings, different on each channel (seeded)
n = int(9 * SR); x = np.zeros((n, 2))
for c in range(2):
    for t in rng.uniform(0.05, 6.5, 6): x[int(t * SR), c] += rng.uniform(0.3, 1.0)
    for t in rng.uniform(0.05, 6.5, 4):
        a = int(t * SR); L = int(rng.uniform(0.01, 0.2) * SR); x[a:a + L, c] += rng.uniform(-0.5, 0.5, L)
    for t in rng.uniform(0.05, 6.5, 4):
        a = int(t * SR); L = int(0.3 * SR); tt = np.arange(L) / SR
        x[a:a + L, c] += 0.4 * np.sin(2 * np.pi * rng.uniform(60, 3000) * tt) * np.exp(-tt / 0.05)
wav_write(W + '/in.wav', x)

DEF = dict(size=0.865, locut=0.005, hicut=0.595, mix=0.5)
sets = [('preset DEBUG/36 flutepro', dict(size=0.865, locut=0.005, hicut=0.8806, mix=0.2537), None),
        ('preset 206 Prism', dict(size=0.73, locut=0.305, hicut=0.555, mix=0.65), None),
        ('defaults', DEF, None)]
for i in range(5):
    p = dict(size=rng.uniform(0, 1), locut=rng.uniform(0, 1), hicut=rng.uniform(0, 1), mix=rng.uniform(0, 1))
    moves = None
    if i >= 3:   # moved twice during the render (exercises the VarLags)
        moves = [(t, dict(size=rng.uniform(0, 1), locut=rng.uniform(0, 1), hicut=rng.uniform(0, 1), mix=rng.uniform(0, 1))) for t in (3.0, 5.5)]
    sets.append(('random %d%s' % (i, ' (moved)' if moves else ''), p, moves))


def defdir(src, tag):
    d = W + '/defs_' + tag; shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    for f in ('MetaVerb1.scsyndef', 'MetaVerb2.scsyndef'): shutil.copy(os.path.join(src, f), d)
    for f in os.listdir(W + '/../helpers'): shutil.copy(W + '/../helpers/' + f, d)
    return d


DO, DN = defdir(OLD, 'old'), defdir(NEW, 'new')


def run(d, nch, p, moves, extra=None):
    ev = [(0.0, msg('/b_allocRead', 0, W + '/in.wav', 0, 0))]
    args = ['MetaVerb%d' % nch, 1000, 0, 0, 'in', 16, 'out', 0]
    for k, v in p.items(): args += [k, float(v)]
    for k, v in (extra or {}).items(): args += [k, float(v)]
    ev.append((0.01, msg('/s_new', *args)))
    ev.append((0.02, msg('/s_new', 'xPlay%d' % (2 if nch == 2 else 1), 1001, 0, 0, 'buf', 0, 'out', 16)))
    for t, q in (moves or []):
        a = [1000]
        for k, v in q.items(): a += [k, float(v)]
        ev.append((t, msg('/n_set', *a)))
    return render(ev, W + '/r.wav', 12.0, d, nch=nch)


worst = 0.0
for name, p, moves in sets:
    for nch in (1, 2):
        a = run(DO, nch, p, moves); b = run(DN, nch, p, moves)
        m = min(len(a), len(b)); d = float(np.abs(a[:m] - b[:m]).max()); worst = max(worst, d)
        print('%-26s MetaVerb%d  peak %.4f  rms %6.1f dB  max |new - old| %g' % (name, nch, np.abs(a).max(), 10 * np.log10(np.mean(a ** 2) + 1e-30), d), flush=True)
# the multiplier is live: Lforate 1.046 must change the output
b = run(DN, 2, sets[1][1], None, dict(lforate=1.046)); a = run(DO, 2, sets[1][1], None)
print('control check: Lforate 1.046 vs installed, preset 206: residual %.1f dB (must not be -inf)' % db(b - a, a))
print('WORST max |new - old| over all sets: %g' % worst)
os.remove(W + '/r.wav')
