#!/usr/bin/env python3
"""Step 2 (Option A as built) against step 1 (the single synth with Option C), sample for sample with every random
draw switched off (derand.py's derandomize): what is left is float rounding (the voice sum, the order of the adds).
compare.py's scenario: 20 s, 2 ch, drone, Pitch 57 -> 52 at 10 s, \\modon 0.

    step2_derand.py SINGLE_DEF PARTS_DIR PLUGIN_DIR [--sample]
"""
import sys, json
from multiprocessing import Pool
import numpy as np
import h, compare as C, stats_generic as S, realA
from derand import derandomize

SINGLE, PARTS, PLUG = sys.argv[1:4]


def job(key):
    p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
    c = derandomize(p['controls'])
    a, _, pa = h.nrt(C.single_events('PolycombBetaBox2', c), [SINGLE], 2, PLUG, tag='d2a_%s_%d' % key, seed=1234)
    ev = realA.translate(C.single_events('PolycombBetaBox2', c), 2, C.ID)
    b, _, pb = h.nrt(ev, realA.defs(PARTS, 2), 2, PLUG, tag='d2b_%s_%d' % key, seed=1234)
    m = min(len(a), len(b)); a, b = a[:m].astype('float64'), b[:m].astype('float64')
    pk = float(np.abs(a).max())
    d = float(np.abs(a - b).max())
    db = 20 * np.log10(d / pk + 1e-30) if pk > 0 else float('nan')
    rms = 20 * np.log10(np.sqrt(((a - b) ** 2).mean()) / (np.sqrt((a ** 2).mean()) + 1e-30) + 1e-30)
    return pk, db, rms, sorted(set(pa + pb))


if __name__ == '__main__':
    keys = [(p['bank'], p['slot']) for p in h.presets()]
    if '--sample' in sys.argv: keys = [(p['bank'], p['slot']) for p in S.sample()] + [('Santi', i) for i in range(6)]
    with Pool(12) as pool: r = pool.map(job, keys)
    res = {}
    for key, (pk, db, rms, pr) in zip(keys, r):
        p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
        c = p['controls']
        res['%s/%d' % key] = dict(name=p['name'], peak=pk, db=db, rms=rms, voices=c.get('voices', 24), comb=c.get('combtype', 0),
                                  sub=c.get('sublevel', 0), problems=pr)
    bad = {k: v for k, v in res.items() if not (v['db'] <= -120) or v['problems']}
    worst = max((v['db'] for v in res.values() if v['peak'] > 0), default=float('nan'))
    worst_rms = max((v['rms'] for v in res.values() if v['peak'] > 0), default=float('nan'))
    print('%d presets, draws off: worst largest difference %.1f dB below the peak, worst difference rms %.1f dB re signal; '
          'silent %d; above -120 dB or with scsynth messages: %d' % (len(res), worst, worst_rms, sum(v['peak'] == 0 for v in res.values()), len(bad)))
    for k, v in sorted(bad.items(), key=lambda kv: -kv[1]['db'] if kv[1]['db'] == kv[1]['db'] else 0)[:30]:
        print('   %-14s %-24s v%2d comb%d sub%.2f  %7.1f dB  rms %7.1f  %s' % (k, v['name'][:24], v['voices'], v['comb'], v['sub'], v['db'], v['rms'], v['problems'][:2]))
    json.dump(res, open(h.HERE / 'step2_derand.json', 'w'), indent=1)
