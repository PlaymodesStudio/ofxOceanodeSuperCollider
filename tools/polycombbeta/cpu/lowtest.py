#!/usr/bin/env python3
"""2018/50 LOW, 16 seeds: the current build, Option A, and the current single synth with Option A's hashed shared draws
(does the hash cause Option A's low-band difference?)"""
import sys, numpy as np
from multiprocessing import Pool
import h, compare as C, stats_generic as S
SEEDS = [1234, 5678, 9012, 3456, 7890, 1111, 2222, 3333, 4444, 5555, 6666, 7777, 8888, 9999, 1212, 2323]
KEY = tuple([sys.argv[1], int(sys.argv[2])]) if len(sys.argv) > 2 else ('2018', 50)

def job(a):
    kind, seed = a
    if kind != 'hash': return S.job((kind, KEY, seed))[0]
    p = [x for x in h.presets() if (x['bank'], x['slot']) == KEY][0]['controls']
    c = dict(p); c['cseed'] = float(seed % 97)
    x, _, _ = C.render('single', c, seed, [h.HERE / 'v/hashdraw/PolycombBetaBox/PolycombBetaBox2.scsyndef'])
    return C.analyse(x)

if __name__ == '__main__':
    jobs = [(k, s) for k in ('current', 'optA', 'hash') for s in SEEDS]
    with Pool(12) as p: r = p.map(job, jobs)
    for k in ('current', 'optA', 'hash'):
        R = [x for (kk, _), x in zip(jobs, r) if kk == k]
        for seg in ('2-10', '11-20'):
            b = np.array([x[seg]['bands'] for x in R])
            print('%-8s %s bands %s  mono %.2f' % (k, seg, np.round(b.mean(0), 1), np.mean([x[seg]['mono'] for x in R])))
