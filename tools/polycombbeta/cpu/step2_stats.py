#!/usr/bin/env python3
"""Step 2 (Option A as built) against step 1 (the single synth), with every random draw on: by statistics, seed against
seed (compare.equiv: a measure is flagged when it differs by more than its tolerance AND by more than 3 standard errors
of the seeds), with the null (step 1 against step 1 with other seeds: what seeds alone move).

  generic   a sample of the banks across eras, voice counts, comb types and SubOSC (compare.py's scenario, \\modon 0)
  santi     the six SANTI_1 sounds (santi.py's scenario: 45 s, \\modon 3, the shared LFO synths)

    step2_stats.py generic|santi SINGLE_DIR PARTS_DIR PLUGIN_DIR [--seeds 6] [--n 48]
"""
import argparse, json, sys
from multiprocessing import Pool
import numpy as np
import h, compare as C, realA

def _args():
    ap = argparse.ArgumentParser()
    ap.add_argument('what', choices=['generic', 'santi'])
    ap.add_argument('single'); ap.add_argument('parts'); ap.add_argument('plugin')
    ap.add_argument('--seeds', type=int, default=6)
    ap.add_argument('--n', type=int, default=48)
    ap.add_argument('--jobs', type=int, default=12)
    ap.add_argument('--keys', default='', help='bank/slot,... instead of the sample')
    ap.add_argument('--tag', default='')
    return ap.parse_args()


A = _args() if len(sys.argv) > 4 else None     # (module level: the pool's processes are spawned and parse it too)


def generic_sample(n):
    """per bank a share of n (Selected 30 %, Classic 20 %, 2018 38 %, Factory the rest), each bank's presets taken from
    its strata (voices band, comb type, SubOSC) in turn"""
    band = lambda v: 0 if v <= 8 else 1 if v <= 16 else 2 if v < 24 else 3
    quota = {'Selected': round(0.3 * n), 'Classic': round(0.2 * n), '2018': round(0.38 * n)}
    quota['Factory'] = n - sum(quota.values())
    out = []
    for bank, q in quota.items():
        strata = {}
        for p in h.presets():
            if p['bank'] != bank: continue
            c = p['controls']
            strata.setdefault((band(int(round(c.get('voices', 24)))), int(c.get('combtype', 0)), c.get('sublevel', 0) > 0), []).append(p)
        got = []
        for rnd in range(200):
            for k in sorted(strata):
                if rnd < len(strata[k]) and len(got) < q: got.append(strata[k][rnd])
            if len(got) >= q: break
        out += got
    return out


def gjob(a):
    kind, key, seed = a
    p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
    c = p['controls']
    single, parts, plug = A.single, A.parts, A.plugin
    import os
    for attempt in range(3):
        tag = 's%s_%s_%d_%d_%d_%d' % (kind[0], key[0], key[1], seed, os.getpid(), attempt)
        if kind == 'current':
            x, _, pr = h.nrt(C.single_events('PolycombBetaBox2', c), [single + '/PolycombBetaBox2.scsyndef'], 2, plug, tag=tag, seed=seed)
        else:
            x, _, pr = h.nrt(realA.translate(C.single_events('PolycombBetaBox2', c), 2, C.ID), realA.defs(parts, 2), 2, plug, tag=tag, seed=seed)
        if x is not None and len(x) > 20 * 44100 - 4096: break
        print('render failed, again:', kind, key, seed, pr, flush=True)
    return C.analyse(x), pr


def sjob(a):
    kind, name, seed = a
    sys.argv = ['x']
    import os, santi, preset_null_test as P
    santi.WORK = santi.h.WORK / 'santi' / str(os.getpid()); santi.WORK.mkdir(parents=True, exist_ok=True)
    if not getattr(P, '_parts_patched', False):
        orig = P.render
        def render(events, defs, folders, out, channels, work):
            if P._parts is None: return orig(events, defs, folders, out, channels, work)
            ev = realA.translate(events, 2, 6900)
            defs = [d for d in defs if d != 'PolycombBetaBox2'] + ['PolycombBetaShared', 'PolycombBetaVoice2', 'PolycombBetaOut2']
            return orig(ev, defs, [P._parts] + list(folders), out, channels, work)
        P.render = render; santi.B.P.render = render; P._parts_patched = True
    santi.VOICES = None
    santi.set_build(A.single, A.plugin)
    P._parts = A.parts if kind == 'A' else None
    snap = dict(santi.snaps())[name]
    for attempt in range(3):
        x, pr = santi.audio(name, snap, seed)
        if x is not None and len(x) > 45 * 44100 - 4096: break
        print('render failed, again:', kind, name, seed, len(x) if x is not None else None, pr, flush=True)
    return C.analyse(x), pr


def report(names, R, seeds, xseeds, label):
    out, nbad, nnull = {}, 0, 0
    for nm in names:
        Acur = [R[('current', nm, s)][0] for s in seeds]; B = [R[('A', nm, s)][0] for s in seeds]
        A2 = [R[('current', nm, s)][0] for s in xseeds]
        e = C.equiv(Acur, B); e0 = C.equiv(Acur, A2)
        f, f0 = C.equiv_flags(e), C.equiv_flags(e0)
        nbad += bool(f); nnull += bool(f0)
        print('%-24s %s' % (label(nm)[:24], 'OK' if not f else 'OUT: ' + '; '.join(f)))
        print('      ' + '  '.join('%s: ' % seg + ' '.join('%s %s' % (k, v[0]) for k, v in r.items() if v) for seg, r in e.items()))
        print('      null (step 1 vs step 1, other seeds): %s' % ('; '.join(f0) or 'nothing flagged'), flush=True)
        out[str(nm)] = dict(equiv=e, null=e0, flags=f, null_flags=f0)
    print('%d of %d flagged (A vs step 1); the null flags %d' % (nbad, len(names), nnull))
    return out


def main():
    seeds = [1234, 5678, 9012, 3456, 7890, 1111, 2222, 3333, 4444, 5555, 6666, 7777][:A.seeds]
    xseeds = [s + 77 for s in seeds]
    if A.what == 'generic':
        S = generic_sample(A.n)
        keys = [(p['bank'], p['slot']) for p in S]
        if A.keys: keys = [(k.split('/')[0], int(k.split('/')[1])) for k in A.keys.split(',')]
        jobs = [(k, key, s) for key in keys for k, ss in (('current', seeds), ('A', seeds), ('current', xseeds)) for s in ss]
        with Pool(A.jobs) as pool: res = pool.map(gjob, jobs)
        R = dict(zip(jobs, res))
        probs = sorted({q for _, pr in res for q in pr})
        if probs: print('scsynth messages:', probs[:5])
        def label(k):
            p = [x for x in h.presets() if (x['bank'], x['slot']) == k][0]; c = p['controls']
            return '%s/%d v%d c%d%s %s' % (k[0], k[1], round(c.get('voices', 24)), c.get('combtype', 0), ' sub' if c.get('sublevel', 0) > 0 else '', p['name'])
        out = report(keys, R, seeds, xseeds, label)
    else:
        argv, sys.argv = sys.argv, ['x']
        import santi
        santi.init()
        sys.argv = argv          # (the pool's spawned processes read the arguments from it)
        names = [n for n, _ in santi.snaps()]
        if A.keys: names = [n for n in names if n in A.keys.split(',')]
        jobs = [(k, n, s) for n in names for k, ss in (('current', seeds), ('A', seeds), ('current', xseeds)) for s in ss]
        with Pool(min(A.jobs, 10)) as pool: res = pool.map(sjob, jobs)
        R = dict(zip(jobs, res))
        out = report(names, R, seeds, xseeds, str)
    json.dump(out, open(h.HERE / ('step2_stats_%s%s.json' % (A.what, A.tag)), 'w'), indent=1, default=str)


if __name__ == '__main__':
    main()
