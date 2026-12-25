#!/usr/bin/env python3
"""Renders a preset on the current build (PolycombBetaBox2, one synth) and on a candidate (Option A: N PCBVoice2 +
PCBOut2; or another single-synth build / UGen plugin), and compares them by statistics (santi1/analyze.metrics, the
SANTI_1 REPORT 5.2 measures). Also the CPU of each render. Scenario: 20 s, 2 ch, 120 BPM, drone (gate open),
Pitch 57, Pitch 52 at 10 s (a new note: the per-note draws), \\modon 0. Seeds: the server's generator.
"""
import json, math, sys, pathlib, os
import numpy as np
import h
import analyze

DUR, CHANGE = 20.0, 10.0
SEGS = ((2.0, 10.0), (11.0, 20.0))
ID = 1000


def single_events(defname, c, note=57.0, note2=52.0):
    args = [defname, ID, 1, 0, 'out', 0, 'gate', 1.0, 'pitch', note, 'bpm', 120.0] + h.args_of(c, ('gate', 'pitch', 'out', 'bpm'))
    return [(0.05, [h.msg('/s_new', *args)]), (CHANGE, [h.msg('/n_set', ID, 'pitch', note2)]), (DUR, [h.msg('/c_set', 0, 0)])]


def voices_events(c, note=57.0, note2=52.0, vdef='PCBVoice2', odef='PCBOut2', cseed=0.0, nv=None):
    n = int(round(c.get('voices', 24))) if nv is None else nv
    ms = []
    for v in range(1, n + 1):
        args = [vdef, ID + v, 1, 0, 'vi', float(v), 'vbus', 16.0, 'cseed', cseed, 'gate', 1.0, 'pitch', note, 'bpm', 120.0] + h.args_of(c, ('gate', 'pitch', 'out', 'bpm'))
        ms.append(h.msg('/s_new', *args))
    ms.append(h.msg('/s_new', odef, ID + 100, 1, 0, 'vbus', 16.0, 'out', 0.0, 'panlaw', float(c.get('panlaw', 0))))
    ev = [(0.05, ms)]
    ev.append((CHANGE, [h.msg('/n_set', ID + v, 'pitch', note2) for v in range(1, n + 1)]))
    ev.append((DUR, [h.msg('/c_set', 0, 0)]))
    return ev


def render(kind, c, seed, defs, analog=None, keep=True, **kw):
    ev = single_events(kw.get('defname', 'PolycombBetaBox2'), c) if kind == 'single' else voices_events(c, cseed=float(seed % 97), **{k: v for k, v in kw.items() if k != 'defname'})
    return h.nrt(ev, defs, 2, analog, tag='cmp_%s_%d_%d' % (kind, seed, os.getpid()), keep=keep, seed=seed)


def cpu_of(kind, c, defs, analog=None, reps=3, **kw):
    """% of one core for the render (minus an empty render with the same definitions loaded)"""
    best, best_e = 1e9, 1e9
    for _ in range(reps):
        _, e, _ = h.nrt([(DUR, [h.msg('/c_set', 0, 0)])], defs, 2, analog, tag='cpe', keep=False)
        ev = single_events(kw.get('defname', 'PolycombBetaBox2'), c) if kind == 'single' else voices_events(c, **{k: v for k, v in kw.items() if k != 'defname'})
        _, t, _ = h.nrt(ev, defs, 2, analog, tag='cpc', keep=False)
        best, best_e = min(best, t), min(best_e, e)
    return 100 * (best - best_e) / DUR


def summary(ms):
    """the compared numbers of one metrics dict"""
    out = {}
    for seg, d in ms.items():
        out[seg] = dict(level=d['level'], bands=d['bands'], peaks=sorted(p for p, _ in d['peaks'][:8]), chroma=d['chroma'],
                        env_std=d['env']['std'], cent_mean=d['centroid'].get('mean', 0), cent_std=d['centroid'].get('std', 0),
                        am=[d['am'].get(k, 0) for k in ('0.05-0.5', '0.5-2', '2-8', '8-30')] if d['am'] else [0, 0, 0, 0],
                        lr_std=d.get('stereo', {}).get('lr_std', 0), corr=d.get('stereo', {}).get('corr', 0))
    return out


def analyse(x):
    """summary of a render, plus the level of the mono sum per segment (independent of where the voices are panned)"""
    out = summary(analyze.metrics(x, analyze.SR, SEGS))
    for a, b in SEGS:
        seg = '%g-%g' % (a, b)
        m = x[int(a * 44100):int(b * 44100)].astype('float64').mean(1)
        if seg in out: out[seg]['mono'] = round(float(10 * np.log10((m ** 2).mean() + 1e-30)), 2)
    return out


def diff(a, b):
    """worst differences between two lists of summaries (seed runs), means over the runs"""
    res = {}
    for seg in a[0]:
        A = [x[seg] for x in a]; B = [x[seg] for x in b]
        m = lambda L, k: float(np.mean([x[k] for x in L]))
        ba = np.mean([x['bands'] for x in A], 0); bb = np.mean([x['bands'] for x in B], 0)
        lvl = max(ba.max(), bb.max())
        band = float(max((abs(p - q) for p, q in zip(ba, bb) if max(p, q) > lvl - 40), default=0))
        ch = float(np.corrcoef(np.mean([x['chroma'] for x in A], 0), np.mean([x['chroma'] for x in B], 0))[0, 1])
        pa, pb = A[0]['peaks'], B[0]['peaks']
        pk = float(np.mean([min(abs(p - q) for q in pb) for p in pa])) if pa and pb else 0
        am = float(np.max(np.abs(np.mean([x['am'] for x in A], 0) - np.mean([x['am'] for x in B], 0))))
        cs = m(A, 'cent_std'), m(B, 'cent_std')
        res[seg] = dict(level=round(m(B, 'level') - m(A, 'level'), 2), mono=round(m(B, 'mono') - m(A, 'mono'), 2), band=round(band, 2), chroma=round(ch, 3), peaks=round(pk, 2),
                        env=round(m(B, 'env_std') - m(A, 'env_std'), 2), cent=round(m(B, 'cent_mean') - m(A, 'cent_mean'), 2),
                        cent_std=round(cs[1] / max(cs[0], 1e-6) - 1, 2), am=round(am, 3), lr_std=round(m(B, 'lr_std') - m(A, 'lr_std'), 2))
    return res


TOL = dict(mono=0.5, level=1.0, band=1.5, chroma=0.95, peaks=0.1, env=0.5, cent=0.5, cent_std=0.25, am=0.05, lr_std=0.5)


def verdict(d):
    bad = []
    for seg, x in d.items():
        for k, t in TOL.items():
            v = x[k]
            if (k == 'chroma' and v < t) or (k != 'chroma' and abs(v) > t): bad.append('%s %s %s' % (seg, k, v))
    return bad


# ── equivalence by seeds: a measure differs only when the difference is larger than its tolerance AND than what
#    the seeds explain (3 standard errors of the difference of the two means) ──
ETOL = dict(level=0.5, mono=0.5, band=1.5, env_std=0.5, cent_mean=0.5, cent_std=0.25, am=0.05, lr_std=0.5)


def equiv(A, B):
    """A, B: lists of analyse() results (seed runs). Returns {seg: {measure: (delta, se, flag)}} plus chroma / peaks"""
    out = {}
    for seg in A[0]:
        a = [x[seg] for x in A]; b = [x[seg] for x in B]
        r = {}
        def one(key, va, vb, tol, rel=False):
            va, vb = np.asarray(va, float), np.asarray(vb, float)
            d = vb.mean() - va.mean()
            se = math.sqrt(va.var(ddof=1) / len(va) + vb.var(ddof=1) / len(vb)) if len(va) > 1 else 0.0
            if rel:
                base = max(abs(va.mean()), 1e-6); d, se = d / base, se / base
            r[key] = (round(float(d), 3), round(float(se), 3), bool(abs(d) > tol and abs(d) > 3 * se))
        one('level', [x['level'] for x in a], [x['level'] for x in b], ETOL['level'])
        one('mono', [x['mono'] for x in a], [x['mono'] for x in b], ETOL['mono'])
        bands_a = np.array([x['bands'] for x in a]); bands_b = np.array([x['bands'] for x in b])
        top = max(bands_a.mean(0).max(), bands_b.mean(0).max())
        worst = None
        for k in range(bands_a.shape[1]):
            if max(bands_a[:, k].mean(), bands_b[:, k].mean()) < top - 40: continue
            one('_b', bands_a[:, k], bands_b[:, k], ETOL['band'])
            if worst is None or (r['_b'][2], abs(r['_b'][0])) > (worst[2], abs(worst[0])): worst = r['_b']
        r.pop('_b', None); r['band'] = worst
        one('env_std', [x['env_std'] for x in a], [x['env_std'] for x in b], ETOL['env_std'])
        one('cent_mean', [x['cent_mean'] for x in a], [x['cent_mean'] for x in b], ETOL['cent_mean'])
        one('cent_std', [x['cent_std'] for x in a], [x['cent_std'] for x in b], ETOL['cent_std'], rel=True)
        am_a = np.array([x['am'] for x in a]); am_b = np.array([x['am'] for x in b]); worst = None
        for k in range(4):
            one('_a', am_a[:, k], am_b[:, k], ETOL['am'])
            if worst is None or (r['_a'][2], abs(r['_a'][0])) > (worst[2], abs(worst[0])): worst = r['_a']
        r.pop('_a', None); r['am'] = worst
        one('lr_std', [x['lr_std'] for x in a], [x['lr_std'] for x in b], ETOL['lr_std'])
        # chroma: the means' correlation against the current build's own halves
        ca = np.array([x['chroma'] for x in a]); cb = np.array([x['chroma'] for x in b])
        cab = float(np.corrcoef(ca.mean(0), cb.mean(0))[0, 1])
        h = len(ca) // 2
        caa = float(np.corrcoef(ca[:h].mean(0), ca[h:].mean(0))[0, 1]) if h else 1.0
        r['chroma'] = (round(cab, 3), round(caa, 3), bool(cab < min(0.95, caa - 0.05)))
        # pitches: only where the current build's strongest pitches do not move with the seed
        pa = [x['peaks'] for x in a]
        fixed = all(min(abs(p - q) for q in pa[j]) <= 0.1 for j in range(1, len(pa)) for p in pa[0])
        if fixed:
            pk = float(np.mean([min(abs(p - q) for q in b[0]['peaks']) for p in pa[0]]))
            r['peaks'] = (round(pk, 2), 0.0, bool(pk > 0.1))
        else:
            r['peaks'] = ('random', 0.0, False)
        out[seg] = r
    return out


def equiv_flags(e):
    return ['%s %s %s' % (seg, k, v[0]) for seg, r in e.items() for k, v in r.items() if v and v[2]]
