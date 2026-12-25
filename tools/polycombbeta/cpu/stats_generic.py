#!/usr/bin/env python3
"""Does a candidate sound like the current build? A sample of bank presets (Selected / Classic / 2018, voice counts 8..24,
the three comb types), compare.py's scenario, 3 server seeds per side, compared by statistics (compare.diff, the
SANTI_1 5.2 measures); the same numbers for the current build against itself with other seeds (what seeds alone move).

    stats_generic.py optA|B|C [--seeds 3] [--jobs 8]
"""
import argparse, json, sys
from multiprocessing import Pool
import numpy as np
import h, compare as C

BASE = h.INSTALLED_BETA / 'PolycombBetaBox2.scsyndef'


def sample():
    ps = [p for p in h.presets() if p['bank'] in ('Selected', 'Classic', '2018') and p['controls'].get('sublevel', 0) <= 0]
    want = [('Selected', 0), ('Selected', 25), ('Selected', 60), ('Selected', 100), ('Classic', 2), ('Classic', 40), ('Classic', 90)]
    out = [p for p in ps if (p['bank'], p['slot']) in want]
    seen = set()
    for p in ps:                                   # 2018: one per (voices, comb type)
        if p['bank'] != '2018': continue
        k = (int(round(p['controls'].get('voices', 24))), int(p['controls'].get('combtype', 0)))
        if k in seen: continue
        seen.add(k); out.append(p)
    return out


def job(args):
    kind, key, seed = args
    import prof, opta
    p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
    c = p['controls']
    n = int(round(c.get('voices', 24)))
    if kind == 'current':
        x, _, pr = C.render('single', c, seed, [BASE])
    elif kind == 'optA':
        v, o = opta.build()
        x, _, pr = C.render('voices', c, seed, [v, o])
    elif kind == 'B':
        nv = min(k for k in (4, 8, 12, 16, 24) if k >= n)
        x, _, pr = C.render('single', c, seed, [prof.get('nv%d' % nv) if nv < 24 else BASE])
    return C.analyse(x), pr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cand')
    ap.add_argument('--seeds', type=int, default=3)
    ap.add_argument('--jobs', type=int, default=8)
    ap.add_argument('--only', default='', help='bank/slot,... (a subset of the sample)')
    ap.add_argument('--tag', default='')
    a = ap.parse_args()
    seeds = [1234, 5678, 9012, 3456, 7890, 1111, 2222, 3333, 4444, 5555, 6666, 7777, 8888, 9999, 1212, 2323][:a.seeds]
    S = sample()
    if a.only: S = [p for p in S if '%s/%d' % (p['bank'], p['slot']) in a.only.split(',')]
    keys = [(p['bank'], p['slot']) for p in S]
    import opta, prof
    opta.build()
    for nv in (4, 8, 12, 16): prof.get('nv%d' % nv)
    xseeds = [s + 77 for s in seeds]          # a second set of seeds for the current build: the null (current vs current)
    jobs = [(k, key, s) for key in keys for k in ('current', a.cand) for s in seeds] + [('current', key, s) for key in keys for s in xseeds]
    with Pool(a.jobs) as pool:
        res = pool.map(job, jobs)
    R = dict(zip(jobs, res))
    out = {}
    nbad = 0
    for p, key in zip(S, keys):
        A = [R[('current', key, s)][0] for s in seeds]; B = [R[(a.cand, key, s)][0] for s in seeds]
        A2 = [R[('current', key, s)][0] for s in xseeds]
        d = C.equiv(A, B); ceil = C.equiv(A, A2)
        bad = C.equiv_flags(d); badc = C.equiv_flags(ceil)
        c = p['controls']
        print('%-9s %3d %-22s v%2d comb%d  %s' % (key[0], key[1], p['name'][:22], round(c.get('voices', 24)), c.get('combtype', 0),
                                                  'OK' if not bad else 'OUT: ' + '; '.join(bad)), flush=True)
        print('      ' + '  '.join('%s: ' % seg + ' '.join('%s %s' % (k, v[0]) for k, v in r.items() if v) for seg, r in d.items()))
        print('      null (current vs current, other seeds): %s' % ('; '.join(badc) or 'nothing flagged'))
        nbad += bool(bad)
        out['%s/%d' % key] = dict(name=p['name'], diff=d, ceiling=ceil, verdict=bad, ceiling_verdict=badc)
    json.dump(out, open(h.HERE / ('stats_%s%s.json' % (a.cand, a.tag)), 'w'), indent=1)
    nnull = sum(bool(v['ceiling_verdict']) for v in out.values())
    print('%d of %d presets flagged (candidate vs current); the null (current vs current, other seeds) flags %d' % (nbad, len(S), nnull))


if __name__ == '__main__':
    main()
