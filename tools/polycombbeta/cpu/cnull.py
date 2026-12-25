#!/usr/bin/env python3
"""Option C is bit-identical: every preset of the banks (or a sample), the current build + installed OceanodeAnalog
against the build with the two unused comb circuits taken out (what an idle switch in the UGens gives) + the scratch
OceanodeAnalog with the per-sample pow / tan / cos / sin hoisted to once per block. Seeded, sample for sample.

    cnull.py [--all]
"""
import sys
from multiprocessing import Pool
import numpy as np
import h, compare as C, stats_generic as S

PRUNE = {0: 'color+legacy', 1: 'comb2in+legacy', 2: 'color+comb2in'}

def job(key):
    import prof
    p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
    c = p['controls']
    a, _, _ = C.render('single', c, 1234, [S.BASE])
    b, _, pr = C.render('single', c, 1234, [prof.get(PRUNE[int(c.get('combtype', 0))])], analog=h.HERE / 'plugC/hoist')
    m = min(len(a), len(b))
    return float(np.abs(a[:m] - b[:m]).max()), float(np.abs(a).max()), pr

if __name__ == '__main__':
    import prof
    for v in PRUNE.values(): prof.get(v)
    keys = [(p['bank'], p['slot']) for p in h.presets()] if '--all' in sys.argv else [(p['bank'], p['slot']) for p in S.sample()] + [('Santi', i) for i in range(6)]
    with Pool(12) as pool: r = pool.map(job, keys)
    nz = [(k, d, pk) for k, (d, pk, _) in zip(keys, r) if d != 0]
    print('%d presets rendered (20 s, 2 ch, seeded); %d differ; silent: %d' % (len(keys), len(nz), sum(1 for d, pk, _ in r if pk == 0)))
    for k, d, pk in nz[:20]: print('   ', k, d, pk)
