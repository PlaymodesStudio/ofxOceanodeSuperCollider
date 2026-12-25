#!/usr/bin/env python3
"""Step 1 at other channel counts: the build before against the new one, seeded, a sample of presets (stats_generic's
20 + the six Santi), sample for sample.   step1_null_ch.py BEFORE_DIR BEFORE_PLUGIN NEW_DIR NEW_PLUGIN CHANNELS..."""
import sys
from multiprocessing import Pool
import numpy as np
import h, compare as C, stats_generic as S
BD, BP, ND, NP = sys.argv[1:5]
def job(a):
    key, n = a
    c = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]['controls']
    name = 'PolycombBetaBox%d' % n
    x, _, p1 = h.nrt(C.single_events(name, c), ['%s/%s.scsyndef' % (BD, name)], n, BP, tag='n1_%s_%d_%d' % (key[0], key[1], n), seed=1234)
    y, _, p2 = h.nrt(C.single_events(name, c), ['%s/%s.scsyndef' % (ND, name)], n, NP, tag='n2_%s_%d_%d' % (key[0], key[1], n), seed=1234)
    return int(np.sum(x.view('<u4') != y.view('<u4'))) if x.shape == y.shape else -1, float(np.abs(x).max()), p1 + p2
if __name__ == '__main__':
    keys = [(p['bank'], p['slot']) for p in S.sample()] + [('Santi', i) for i in range(6)]
    for n in [int(v) for v in sys.argv[5:]]:
        with Pool(12) as pool: r = pool.map(job, [(k, n) for k in keys])
        print('%d channels: %d presets, %d differ (any bit), silent %d, messages %s' % (n, len(keys), sum(1 for d, _, _ in r if d != 0), sum(1 for _, pk, _ in r if pk == 0), sorted({q for _, _, p in r for q in p})[:3]))
