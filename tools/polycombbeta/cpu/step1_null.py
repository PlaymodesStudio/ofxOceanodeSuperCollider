#!/usr/bin/env python3
"""Step 1 (Option C, implemented): the build before (its defs + its OceanodeAnalog) against the new one (the .scd with the
comb circuits' active inputs + the new OceanodeAnalog: active inputs, lazy lines, hoisted pow / tan / cos / sin,
OnePoleGate). Every preset of the installed banks, seeded, 20 s, 2 ch (compare.py's scenario: a second note at 10 s),
sample for sample.

    step1_null.py BEFORE_DEF BEFORE_PLUGIN_DIR NEW_DEF NEW_PLUGIN_DIR [--sample]
"""
import sys
from multiprocessing import Pool
import numpy as np
import h, compare as C, stats_generic as S

A_DEF, A_PLUG, B_DEF, B_PLUG = sys.argv[1:5]


def job(key):
    p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
    c = p['controls']
    a, _, pa = C.render('single', c, 1234, [A_DEF], analog=A_PLUG)
    b, _, pb = C.render('single', c, 1234, [B_DEF], analog=B_PLUG)
    m = min(len(a), len(b))
    bits = int(np.sum(a[:m].view('<u4') != b[:m].view('<u4')))
    return float(np.abs(a[:m] - b[:m]).max()), float(np.abs(a).max()), bits, len(a), len(b), pa + pb


if __name__ == '__main__':
    keys = [(p['bank'], p['slot']) for p in h.presets()]
    if '--sample' in sys.argv: keys = [(p['bank'], p['slot']) for p in S.sample()] + [('Santi', i) for i in range(6)]
    with Pool(12) as pool: r = pool.map(job, keys)
    nz = [(k, x) for k, x in zip(keys, r) if x[0] != 0 or x[2] != 0 or x[3] != x[4]]
    probs = sorted({q for x in r for q in x[5]})
    print('%d presets rendered (20 s, 2 ch, seeded, a second note at 10 s); %d differ (any bit); silent: %d; frames %d' %
          (len(keys), len(nz), sum(1 for x in r if x[1] == 0), r[0][3]))
    bycomb = {}
    for k in keys:
        p = [x for x in h.presets() if (x['bank'], x['slot']) == k][0]
        ct = int(p['controls'].get('combtype', 0)); bycomb[ct] = bycomb.get(ct, 0) + 1
    print('comb types covered:', bycomb)
    for k, x in nz[:20]: print('   ', k, x[:5])
    if probs: print('scsynth messages:', probs[:10])
