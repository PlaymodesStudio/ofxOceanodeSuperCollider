#!/usr/bin/env python3
"""Option A's structure, sample for sample: the presets with every random draw switched off (detunes, random index /
octave / key / transpose, pan place, tremolos and pitch sines, LFO rate / phase randomness, Random / Brown LFO waves
-> Sine, random post filter, noise sources -> Saw), rendered on the current build and on Option A; the difference in
dB below the peak. What remains are the per-voice draws themselves, which are the same UGens in both builds.

    derand.py [optA|B]
"""
import sys, json
from multiprocessing import Pool
import numpy as np
import h, compare as C, stats_generic as S


def derandomize(c):
    c = dict(c)
    for k in ('oscdet', 'combdet', 'detune', 'stereo', 'pretrem', 'posttrem', 'oscvib', 'combvib', 'lfo1rnd', 'lfo2rnd', 'lfo1phrand',
              'lfo2phrand', 'postrnd', 'ringdet', 'tremrand'):
        c[k] = 0.0
    for k in ('lfo1wave', 'lfo2wave', 'mono1wave', 'mono2wave'):
        if c.get(k, 0) >= 4.5: c[k] = 4.0
    if c.get('oscwave', 0) in (5.0, 6.0, 9.0, 10.0, 11.0): c['oscwave'] = 0.0      # (SuperSaw: random start phases)
    ps = list(c['pset'])
    for base in (0, 32):
        for i in (3, 12, 17, 20, 26): ps[base + i] = 0.0
    c['pset'] = ps
    c['pmot'] = [0.0] * 8
    return c


def job(a):
    kind, key = a
    import prof, opta
    p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
    c = derandomize(p['controls'])
    n = int(round(c.get('voices', 24)))
    if kind == 'current': x, _, pr = C.render('single', c, 1234, [S.BASE])
    elif kind == 'optA':
        v, o = opta.build(); x, _, pr = C.render('voices', c, 1234, [v, o])
    else:
        nv = min(k for k in (4, 8, 12, 16, 24) if k >= n)
        x, _, pr = C.render('single', c, 1234, [prof.get('nv%d' % nv) if nv < 24 else S.BASE])
    return x


if __name__ == '__main__':
    cand = sys.argv[1] if len(sys.argv) > 1 else 'optA'
    keys = [(p['bank'], p['slot']) for p in S.sample()] + [('Santi', i) for i in range(6)]
    jobs = [(k, key) for key in keys for k in ('current', cand)]
    with Pool(12) as pool: r = pool.map(job, jobs)
    R = dict(zip(jobs, r))
    worst = -999
    for key in keys:
        a, b = R[('current', key)], R[(cand, key)]
        m = min(len(a), len(b)); a, b = a[:m], b[:m]
        pk = np.abs(a).max()
        d = np.abs(a - b).max()
        db = 20 * np.log10(d / pk + 1e-30) if pk > 0 else float('nan')
        rms = 20 * np.log10(np.sqrt(((a - b) ** 2).mean()) / (np.sqrt((a ** 2).mean()) + 1e-30) + 1e-30)
        worst = max(worst, rms)
        name = [p['name'] for p in h.presets() if (p['bank'], p['slot']) == key][0]
        print('%-9s %3d %-22s peak %.3f  largest difference %7.1f dB below the peak, difference rms %7.1f dB re signal' % (key[0], key[1], name[:22], pk, db, rms), flush=True)
    print('worst difference rms: %.1f dB' % worst)
