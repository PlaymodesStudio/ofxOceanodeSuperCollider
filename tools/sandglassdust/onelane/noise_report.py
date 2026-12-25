# NOISE: today's lanes against the one-lane version.
#  1. deterministic: the same noise samples under both versions' notes (a fixed noise buffer restarted at each attack in place
#     of the Noise node), so every difference left is the drive (timing, law cutoffs, peak) and nothing of the random draw;
#  2. statistical: the real Noise node, many seeds per version (the track is random by design).
import sys, os, numpy as np, time
from rig import *
from graphs import *
from analysis import *
import graphs
HERE_ = os.path.dirname(os.path.abspath(__file__))

N = notes_of(3); ns = in_song(N)
dur = st(T1) + 2.0
def R(r, name, **kw):
    p = tmp(name); x = r.render(p, dur, **kw); os.remove(p); return x
rng = np.random.default_rng(7)
LOCK = np.where(rng.random(int(SR * 1.0)) < 0.5, -1.0, 1.0).astype(np.float32)       # binary noise, as the ensemble's

def windows(a, b): return int(round(st(a) * SR)) - 220, int(round((st(b) + 0.08) * SR))
part = sys.argv[1] if len(sys.argv) > 1 else 'all'

if part in ('all', 'det'):
    runs = {}
    runs['today'] = R(noise_today(N, locked=LOCK), 'T')
    saved = dict(graphs.NOISE_CUT); graphs.NOISE_CUT.clear()                 # today's timing with the law's cutoffs: what the law alone changes
    runs['today_law'] = R(noise_today(N, locked=LOCK), 'Tl'); graphs.NOISE_CUT.update(saved)
    runs['one'] = R(noise_onelane(N, locked=LOCK), 'O')
    runs['one_live'] = R(noise_onelane(N, locked=LOCK, live=True), 'Ol')
    runs['exact'] = R(noise_exact(N, locked=LOCK), 'X')
    i0 = int(st(T0) * SR); i1 = int(st(T1 + 1.0) * SR)
    L = {k: v[i0:i1, 0].astype(float) for k, v in runs.items()}
    print('== NOISE, same noise under both (locked), %d notes' % len(ns))
    print('L = R:', all(np.array_equal(v[:, 0], v[:, 1]) for v in runs.values()))
    lv = {k: db(np.mean(v ** 2)) for k, v in L.items()}
    bt = band_levels(L['today'])
    for k in L:
        if k == 'today': continue
        bd = band_levels(L[k]) - bt
        print('%-10s vs today: level %+.3f dB, residual no alignment %6.1f dB; bands %s' % (k, lv[k] - lv['today'], residual_db(L['today'], L[k]),
              ' '.join('%+.2f' % d if bt[j] > lv['today'] - 60 else '  -  ' for j, d in enumerate(bd))))
    print('bands (Hz):', [int(c) for c in OCT], 'today levels re overall', np.round(bt - lv['today'], 1))
    X = {k: v[:, 0].astype(float) for k, v in runs.items()}
    for a_, b_ in (('today', 'one'), ('today', 'today_law'), ('today_law', 'one'), ('exact', 'today'), ('exact', 'one')):
        print('per note %s -> %s:' % (a_, b_))
        for j, (a, b, p, v) in enumerate(ns):
            w0, w1 = windows(a, b)
            s, d = best_shift(X[a_], X[b_], w0, w1)
            lvl = db(np.sum(X[b_][w0:w1] ** 2)) - db(np.sum(X[a_][w0:w1] ** 2))
            bl = band_levels(X[b_][w0:w1]) - band_levels(X[a_][w0:w1]); ref = band_levels(X[a_][w0:w1]); top = ref.max()
            if a_ != 'today' or b_ != 'one':
                tops = band_levels(X[a_][w0:w1]) - db(np.sum(X[a_][w0:w1] ** 2)) - db(1.0 / (w1 - w0) ** 2)
            print('   %8.3f p%3d v%3d  aligned residual %6.1f dB (shift %3d)  level %+.3f dB  bands %s' % (a, p, v, d, s, lvl,
                  ' '.join('%+.2f' % x if ref[k] > top - 50 else '  -  ' for k, x in enumerate(bl))))
    # envelope: today = EventADSR out (Peak includes 0.5 and the halving); one-lane = EventADSR out x Level
    for j, (a, b, p, v) in enumerate(ns):
        if p != 120: continue
        w0, w1 = windows(a, b)
        for k in ('today', 'one', 'exact'):
            seg = X[k][w0:w1]; bl = band_levels(seg) + db(2.0 * len(seg)) - db(np.sum(seg ** 2))
            print('   note 120 at %.3f, %-6s band levels re the note (dB): %s' % (a, k, ' '.join('%d:%.1f' % (c, x) for c, x in zip(OCT, bl))))
    for run in ('today', 'one', 'one_live', 'exact'):
        e = runs[run][:, 2].astype(float); on, rel, pk, en = [], [], [], []
        for a, b, p, v in ns:
            i = int(round(st(a) * SR)); io = int(round(st(b) * SR))
            on.append(onset(e, i, thr=1e-7)); rel.append(release_start(e, io)); pk.append(e[i:io + 100].max()); en.append(np.sum(e[i - 200:io + 400] ** 2))
        on = np.array(on, float); rel = np.array(rel, float)
        print('envelope %-8s onset re note-on min %d med %d max %d | release re note-off min %d med %d max %d | sounding - written mean %+.1f samples | peaks %s'
              % (run, on.min(), np.median(on), on.max(), rel.min(), np.median(rel), rel.max(), np.mean(rel - on), np.round(np.unique(np.round(pk, 5)), 5)))
        if run == 'today': en0 = np.array(en)
        else: print('   envelope energy per note re today: %s dB' % np.round(db(np.array(en) / en0), 3))
    # cutoffs the filters get, one-lane against today (fitted) and the law
    for p in sorted(set(n[2] for n in ns)):
        fh, fl = NOISE_CUT[p]; lh, ll = noise_cutoffs(p)
        print('cutoffs pitch %d: today (fitted) HP %.4f LP %.4f | one-lane (law) HP %.4f LP %.4f | difference %+.3f / %+.3f semitones'
              % (p, fh, fl, lh, ll, lh - fh, ll - fl))

if part in ('all', 'stat'):
    K = int(sys.argv[2]) if len(sys.argv) > 2 else 60
    print('== NOISE statistics, real Noise node, %d seeds per version' % K)
    levels = {'today': [], 'one': [], 'exact': []}
    t = time.time()
    for k in range(K):
        for name, fn in (('today', lambda: noise_today(N)), ('one', lambda: noise_onelane(N)), ('exact', lambda: noise_exact(N))):
            x = R(fn(), 'S', seed=1000 + 7919 * k + {'today': 0, 'one': 13, 'exact': 29}[name])[:, 0].astype(float)
            row = []
            for a, b, p, v in ns:
                w0, w1 = windows(a, b); seg = x[w0:w1]
                row.append(np.concatenate([[db(np.sum(seg ** 2))], band_levels(seg) + db(len(seg) ** 2)]))
            seg = x[int(st(T0) * SR):int(st(T1) * SR)]
            row.append(np.concatenate([[db(np.sum(seg ** 2))], band_levels(seg) + db(len(seg) ** 2)]))
            levels[name].append(row)
        if k == 0: print('  (%.1f s per pair)' % (time.time() - t))
    for refname, othername in (("today", "one"), ("exact", "today"), ("exact", "one")):
        A = np.array(levels[refname]); B = np.array(levels[othername])          # draws x (notes + passage) x (overall + bands)
        print('#### %s - %s' % (othername, refname))
        labels = ['overall'] + ['%d' % c for c in OCT]
        groups = {}
        for j, (a, b, p, v) in enumerate(ns): groups.setdefault((p, v), []).append(j)
        print('expected level, %s - %s, dB (+- standard error); spread sd %s / %s' % (othername, refname, othername, refname))
        for (p, v), js in sorted(groups.items()):
            a = A[:, js, :].reshape(-1, A.shape[2]); b = B[:, js, :].reshape(-1, B.shape[2])
            ea = 10 ** (a / 10); eb = 10 ** (b / 10)
            diff = db(eb.mean(0) / ea.mean(0))
            se = 4.343 * np.sqrt(ea.var(0) / ea.mean(0) ** 2 / len(ea) + eb.var(0) / eb.mean(0) ** 2 / len(eb))
            ref = db(ea.mean(0)); top = ref[0]
            print('  note %3d v%3d (n %d): %s' % (p, v, len(a), ' '.join('%s %+.2f+-%.2f' % (labels[k], diff[k], se[k]) if ref[k] > top - 60 else '%s -' % labels[k] for k in range(len(labels)))))
            sd = ' '.join('%s %.2f/%.2f' % (labels[k], b[:, k].std(), a[:, k].std()) for k in range(len(labels)) if ref[k] > top - 60)
            print('      spread sd %s/%s: %s' % (othername, refname, sd))
        a = A[:, -1, :]; b = B[:, -1, :]; ea = 10 ** (a / 10); eb = 10 ** (b / 10)
        diff = db(eb.mean(0) / ea.mean(0)); se = 4.343 * np.sqrt(ea.var(0) / ea.mean(0) ** 2 / len(ea) + eb.var(0) / eb.mean(0) ** 2 / len(eb))
        print('whole passage: %s' % ' '.join('%s %+.2f+-%.2f' % (labels[k], diff[k], se[k]) for k in range(len(labels))))
    np.save(os.path.join(WORK, "noise_stats.npy"), np.stack([np.array(levels[k]) for k in ("today", "one", "exact")]))

if part in ('all', 'reg'):
    # RegisterNoise (tools/sandglassdust/extras): Reaktor's register at the song position, so the noise is REAPER's and the same
    # on every playback; the drives can now be compared sample for sample.
    sys.path.insert(0, os.path.join(os.path.dirname(HERE_), 'extras')); import rnmodel
    runs = {}
    runs['today'] = R(noise_today(N, locked='register'), 'RT')
    runs['one'] = R(noise_onelane(N, locked='register'), 'RO')
    runs['one_live'] = R(noise_onelane(N, locked='register', live=True), 'ROl')
    runs['exact'] = R(noise_exact(N, locked='register'), 'RX')
    X = {k: v[:, 0].astype(float) for k, v in runs.items()}
    # the rig's exact drive against the extras' exact model (REAPER's own note samples, register from the stem's sample 0)
    off = int(round(LEAD * SR)); i0 = int(round((77.0 - 60) * SR)); i1 = int(round((141.5 - 60) * SR))
    model = rnmodel.chain(i1, rnmodel.note_samples(), 0)
    seg = X['exact'][off + i0: off + i1]; mseg = model[i0:i1]
    print('== NOISE with RegisterNoise (play start on a block boundary)')
    print('rig exact drive vs extras model (77..141.5 s): residual %.1f dB (one note starts a sample earlier in the model: REAPER\'s)'
          % residual_db(mseg, seg))
    w = lambda a, b: windows(a, b)
    for a_, b_ in (('exact', 'today'), ('exact', 'one'), ('exact', 'one_live'), ('today', 'one')):
        res = []; lv = []; bl = []
        for a, b, p, v in ns:
            w0, w1 = w(a, b)
            res.append(residual_db(X[a_][w0:w1], X[b_][w0:w1]))
            lv.append(db(np.sum(X[b_][w0:w1] ** 2)) - db(np.sum(X[a_][w0:w1] ** 2)))
            ref = band_levels(X[a_][w0:w1]); top = ref.max()
            bl.append(np.where(ref > top - 50, band_levels(X[b_][w0:w1]) - ref, np.nan))
        bl = np.array(bl)
        print('%-6s -> %-8s per note residual (no alignment) %s dB | level %s dB | band diff mean |.| %s, largest %.2f dB'
              % (a_, b_, np.round(res, 1), np.round(lv, 3), np.round(np.nanmean(np.abs(bl), 0), 2), np.nanmax(np.abs(bl))))
    i0 = int(st(T0) * SR); i1 = int(st(T1) * SR)
    for k in ('today', 'one'):
        print('whole passage %-5s vs exact: level %+.3f dB, residual %.1f dB, bands %s' % (k, db(np.sum(X[k][i0:i1] ** 2)) - db(np.sum(X['exact'][i0:i1] ** 2)),
              residual_db(X['exact'][i0:i1], X[k][i0:i1]), np.round(band_levels(X[k][i0:i1]) - band_levels(X['exact'][i0:i1]), 2)))
    print('whole passage one vs today: level %+.3f dB, residual %.1f dB' % (db(np.sum(X['one'][i0:i1] ** 2)) - db(np.sum(X['today'][i0:i1] ** 2)), residual_db(X['today'][i0:i1], X['one'][i0:i1])))
