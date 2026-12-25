# sinus A (4) / sinus B (5): today's lanes against the one-lane version, and both against the exact drive.
import sys, os, json, numpy as np
from rig import *
from graphs import *
from analysis import *

idx = int(sys.argv[1]) if len(sys.argv) > 1 else 4
N = notes_of(idx); ns = in_song(N)
dur = st(T1) + TAIL
def R(r, name, **kw):
    p = tmp(name); x = r.render(p, dur, **kw); os.remove(p); return x

G = dict(ghosts='note') if idx == 5 else {}        # the delivered sinus B: the ghost notes as ordinary quiet notes of the lane
runs = {}
runs['today'] = R(sinus_today(idx, N), 'T')
runs['today_gp'] = R(sinus_today(idx, N, gtr=True), 'Tg', gtr=True)
r1 = sinus_onelane(idx, N, **G); runs['one'] = R(r1, 'O')
slot1 = [r1.slot[[round(n[0], 4) for n in r1.notes].index(round(a, 4))] for a, b, p, v in ns]
runs['one_gp'] = R(sinus_onelane(idx, N, gtr=True, **G), 'Og', gtr=True)
runs['one_live'] = R(sinus_onelane(idx, N, live=True, **G), 'Ol')
runs['one_live_gp'] = R(sinus_onelane(idx, N, live=True, gtr=True, **G), 'Olg', gtr=True)
rx = sinus_exact(idx, N); runs['exact'] = R(rx, 'X')
if idx == 5:
    runs['one_noghost'] = R(sinus_onelane(idx, N), 'On')
    for gp_, gl_ in ((-2, 1 / 64.0), (-2, 1 / 16.0), (-2, 1 / 8.0), (-3, 1 / 32.0)):
        runs['ghost%d_%gbeat' % (gp_, gl_)] = R(sinus_onelane(idx, N, ghosts='note', gpitch=gp_, glen=gl_), 'Ogn')
    runs['exact_noghost'] = R(sinus_exact(idx, N, ghosts=False), 'Xn')

out = {}
i0 = int(st(T0) * SR); i1 = int(st(T1 + 6.0) * SR)
if idx == 5: i0 = int(st(66.0) * SR)            # as the sinus report: 60..66 s holds the render-start oddity of REAPER's stem (not here, kept for comparability)
i0 = int(st(T0) * SR)
L = {k: v[i0:i1, 0].astype(float) for k, v in runs.items()}
print('== track', idx, 'notes', len(ns))
print('L = R:', all(np.array_equal(v[:, 0], v[:, 1]) for v in runs.values()))
lv = {k: db(np.mean(v ** 2)) for k, v in L.items()}
print('level (dB re full scale, whole passage):', {k: round(v, 3) for k, v in lv.items()})
bt = band_levels(L['today'])
for k in L:
    if k == 'today': continue
    bd = band_levels(L[k]) - bt
    print('%-15s vs today: level %+.3f dB, residual no alignment %6.1f dB; bands %s' % (k, lv[k] - lv['today'], residual_db(L['today'], L[k]),
          ' '.join('%+.2f' % d if bt[j] > lv['today'] - 60 else '  -  ' for j, d in enumerate(bd))))
print('bands (Hz):', [int(c) for c in OCT], 'today levels', np.round(bt - lv['today'], 1))
for k in ('today', 'one'):
    print('%-6s vs exact: level %+.3f dB, residual no alignment %6.1f dB' % (k, lv[k] - lv['exact'], residual_db(L['exact'], L[k])))

# ---- per note: windows on the full render
X = {k: v[:, 0].astype(float) for k, v in runs.items()}
starts = [a for a, b, p, v in ns]
def window(j):
    a, b, p, v = ns[j]
    w0 = int(round(st(a) * SR)) - 220
    nxt = starts[j + 1] if j + 1 < len(ns) else T1 + 6.0
    w1 = int(round(min(st(nxt) - 0.005, st(b) + (0.5 if idx == 4 else 2.5)) * SR))     # sinus B: up to 5 ms before the ghost note (ghosts apart)
    return w0, w1
def per_note(ref, x):
    res, sh, lvl = [], [], []
    for j in range(len(ns)):
        w0, w1 = window(j)
        s, d = best_shift(ref, x, w0, w1); res.append(d); sh.append(s)
        lvl.append(db(np.sum(x[w0:w1] ** 2)) - db(np.sum(ref[w0:w1] ** 2)))
        if not np.isfinite(d): pass
    return np.array(res), np.array(sh), np.array(lvl)
for a_, b_ in (('today', 'one'), ('today', 'one_live'), ('today', 'one_gp'), ('today_gp', 'one_gp'), ('exact', 'today'), ('exact', 'one'), ('exact', 'today_gp'), ('exact', 'one_gp'), ('exact', 'one_live_gp')) + ((('exact_noghost', 'one_noghost'), ('exact_noghost', 'today')) if idx == 5 else ()):
    res, sh, lvl = per_note(X[a_], X[b_])
    nores = [residual_db(X[a_][window(j)[0]:window(j)[1]], X[b_][window(j)[0]:window(j)[1]]) for j in range(len(ns))]
    print('per note %-8s -> %-12s: aligned residual mean %6.1f dB worst %6.1f | unaligned mean %6.1f | shift min/med/max %d/%d/%d | level mean %+.3f worst %+.3f dB'
          % (a_, b_, np.mean(res), np.max(res), np.mean(nores), sh.min(), int(np.median(sh)), sh.max(), np.mean(lvl), lvl[np.argmax(np.abs(lvl))]))

# ---- envelopes from the taps (per voice channel)
def env_feats(run, r_slot):
    on, rel, pk = [], [], []
    for j, (a, b, p, v) in enumerate(ns):
        ch = 2 + r_slot[j]; e = runs[run][:, ch]
        i = int(round(st(a) * SR)); io = int(round(st(b) * SR))
        on.append(onset(e, i)); rel.append(release_start(e, io)); pk.append(float(e[i:io + 200].max()))
    return np.array(on, float), np.array(rel, float), np.array(pk)
slot_today = [k % 2 for k in range(len(ns))] if idx == 4 else [0] * len(ns)
for run, sl in (('today', slot_today), ('one', slot1), ('one_live', slot1), ('exact', None)):
    if sl is None:
        sv, _, _ = voicing([(a, b, p, v) for a, b, p, v in rx.notes], 2)
        m = {round(n[0], 4): sv[k] for k, n in enumerate(rx.notes)}; sl = [m[round(a, 4)] for a, b, p, v in ns]
    on, rel, pk = env_feats(run, sl)
    print('envelope %-9s onset re note-on: min %d med %d max %d | release re note-off: min %d med %d max %d | sounding length - written: mean %+.1f samples | peaks %s'
          % (run, np.nanmin(on), np.nanmedian(on), np.nanmax(on), np.nanmin(rel), np.nanmedian(rel), np.nanmax(rel), np.nanmean(rel - on),
             np.round(np.unique(np.round(pk, 5)), 5)))

# ---- pitch
if idx == 5:
    offs = (0.1, 0.25, 0.5, 1.0, 1.5, 2.0)
    for run in ('today', 'one', 'one_gp', 'one_live', 'exact'):
        rows = []
        for a, b, p, v in ns:
            io = int(round(st(b) * SR)); hold = zc_pitch(X[run], int(round(st(a) * SR)) + 600, io - 100)
            rows.append([hold - p] + [zc_pitch(X[run], io + int(o * SR) - 1500, io + int(o * SR) + 1500) - p for o in offs])
        rows = np.array(rows)
        print('pitch %-8s held (cents re note) mean %+.3f | after note-off %s s: %s semitones re note' % (run, 100 * np.nanmean(rows[:, 0]), offs, np.round(np.nanmean(rows[:, 1:], 0), 4)))
    # pitch-changing notes: phase/glide at the onset
    prev = 25
    for j, (a, b, p, v) in enumerate(ns):
        if p != prev:
            w0, w1 = int(round(st(a) * SR)) - 220, int(round(st(a) * SR)) + 4410
            for a_, b_ in (('exact', 'today'), ('exact', 'one'), ('exact', 'today_gp'), ('exact', 'one_gp'), ('exact', 'one_live_gp'), ('today', 'one')):
                s, d = best_shift(X[a_], X[b_], w0, w1)
                print('  pitch change note %.3f (%d->%d) first 100 ms, %s -> %s: aligned residual %.1f dB (shift %d)' % (a, prev, p, a_, b_, d, s))
            prev = p
    # ghosts
    for g in SINUS_GHOSTS:
        pass
    gw = []
    for g in SINUS_GHOSTS:
        w0 = int(round(st(g) * SR)) - 100; w1 = int(round(st(g + 2.0) * SR))
        gw.append((w0, w1))
    for k in ['today', 'one', 'one_noghost', 'exact_noghost'] + [k for k in runs if k.startswith('ghost')]:
        e_win = np.array([residual_db(X['exact'][w0:w1], X[k][w0:w1]) for w0, w1 in gw])
        lvl = np.array([db(np.sum(X[k][w0:w1] ** 2)) - db(np.sum(X['exact'][w0:w1] ** 2)) for w0, w1 in gw])
        print('ghost windows (2 s from each ghost) %-15s vs exact: residual mean %6.1f dB worst %6.1f | level mean %+.2f dB (min %+.2f max %+.2f)'
              % (k, e_win.mean(), e_win.max(), lvl.mean(), lvl.min(), lvl.max()))
    for k in ['one', 'one_noghost', 'exact_noghost'] + [k for k in runs if k.startswith('ghost')]:
        print('whole passage %-15s vs today: residual %6.1f dB, level %+.4f dB; vs exact: residual %6.1f dB' % (k, residual_db(L['today'], L[k]), lv[k] - lv['today'], residual_db(L['exact'], L[k])))
    # the ghost's own level and the tail it sits on
    gl = []; tl = []
    for g in SINUS_GHOSTS:
        i = int(round(st(g) * SR))
        gl.append(np.max(np.abs(X['exact'][i:i + 400] - X['exact_noghost'][i:i + 400])))
        tl.append(np.max(np.abs(X['exact_noghost'][i - 1600:i])))
    print('ghost peak %.4f (%.1f dB), main note tail peak just before it %.4f (%.1f dB), main note peak %.4f' % (np.mean(gl), 20 * np.log10(np.mean(gl)), np.mean(tl), 20 * np.log10(np.mean(tl)), np.abs(X['exact']).max()))
    E_g = np.sum((L['exact'] - L['exact_noghost']) ** 2); print('ghost energy re track: %.1f dB' % db(E_g / np.sum(L['exact'] ** 2)))
