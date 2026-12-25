#!/usr/bin/env python3
"""The six SANTI_1 sounds in beta_render.py's scenario (\\modon 3, the shared LFO synths, 45 s): a candidate against the
current build by seeds (compare.equiv), with the null (current vs current, other seeds).

    santi_stats.py optA|B+C|... [--seeds 6]
"""
import sys, json, argparse
from multiprocessing import Pool
import numpy as np


def job(a):
    label, name, seed = a
    sys.argv = ['x']
    import santi, compare as C, os
    santi.WORK = santi.h.WORK / 'santi' / str(os.getpid()); santi.WORK.mkdir(parents=True, exist_ok=True)
    snap = dict(santi.snaps())[name]
    n = santi.P.prepare([(name, snap)], 16, 60.0)[0]['voices']
    santi.configure(santi.resolve(label, n))
    x, pr = santi.audio(name, snap, seed)
    return C.analyse(x)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('cand'); ap.add_argument('--seeds', type=int, default=6); a = ap.parse_args()
    sys.argv = ['x']
    import santi, compare as C
    santi.init()
    seeds = [1234, 5678, 9012, 3456, 7890, 1111, 2222, 3333][:a.seeds]
    xs = [s + 77 for s in seeds]
    names = [n for n, _ in santi.snaps()]
    jobs = [(l, n, s) for n in names for l, ss in (('current', seeds), (a.cand, seeds), ('current', xs)) for s in ss]
    jobs = list(dict.fromkeys(jobs))
    with Pool(10) as p: r = p.map(job, jobs)
    R = dict(zip(jobs, r))
    out = {}
    for n in names:
        A = [R[('current', n, s)] for s in seeds]; B = [R[(a.cand, n, s)] for s in seeds]; A2 = [R[('current', n, s)] for s in xs]
        e = C.equiv(A, B); e0 = C.equiv(A, A2)
        f, f0 = C.equiv_flags(e), C.equiv_flags(e0)
        print('%-14s %s' % (n, 'OK' if not f else 'OUT: ' + '; '.join(f)))
        print('      ' + '  '.join('%s: ' % seg + ' '.join('%s %s' % (k, v[0]) for k, v in r.items() if v) for seg, r in e.items()))
        print('      null: %s' % ('; '.join(f0) or 'nothing flagged'), flush=True)
        out[n] = dict(equiv=e, null=e0, flags=f, null_flags=f0)
    json.dump(out, open('santi_stats_%s.json' % a.cand.replace('+', ''), 'w'), indent=1)
