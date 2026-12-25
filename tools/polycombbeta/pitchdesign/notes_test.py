#!/usr/bin/env python3
"""Proofs 1a / 1b of DESIGN.md 5.1: the node's pitch model (scPolycombBetaPitch.h: migrate -> pitchArrays -> notes,
run natively with the app's compiler flags) against the ensembles' laws (tools/polycomb/ensemble_pitch.notes, the
Python reading of the SynthDef's PITCH block), every voice of every bank preset, for the random index draws
u = 0, 1, 0.37 and a scattered one (ensemble_pitch.even_draw). Pass: every voice within 1e-4 semitone.

    python3 notes_test.py [--banks DIR] [--new]

--banks: the bank folder (default: the app's nodeSnapshots/PolycombBetaBox/banks).
(Default: the presets as saved before the pitch map, census.BANKS; and, when the app's banks hold map settings, those
against them: old file against new file.)
--new DIR: a folder of the same banks rewritten with the pitch map (mapbanks.py): its notes, from the map settings,
         against the laws read from the --banks files (old file against new file).
"""
import argparse, json, math, pathlib, sys
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parents[1] / 'polycomb'))
import census, pitchlib
import ensemble_pitch as ep

TOL = 1e-4


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--banks'); ap.add_argument('--new')
    a = ap.parse_args()
    if a.banks: census.BANKS = pathlib.Path(a.banks)
    ps = census.presets()
    news = None
    if not a.new and not a.banks and census.BANKS != census.APP_BANKS:
        print('banks: %s (as saved before the pitch map); the app\'s (map settings): %s' % (census.BANKS, census.APP_BANKS))
        main_new = str(census.APP_BANKS)
        a.new = main_new
    if a.new:
        import mapbanks
        news = mapbanks.presets(a.new)
        assert [(p['bank'], p['slot']) for p in news] == [(p['bank'], p['slot']) for p in ps], 'the two folders differ in slots'
    jobs, refs, where = [], [], []
    for k, p in enumerate(ps):
        P = p['P']; n = int(round(P['voices']))
        for name, u in (('u=0', [0.0] * n), ('u=1', [1.0] * n), ('u=0.37', [0.37] * n), ('scattered', ep.even_draw(n, 7))):
            uu = (u + [0.5] * 24)[:24]
            jobs.append((P, 'ulist', uu + uu) if news is None else (news[k]['P'], 'ulist', uu + uu, {'map': news[k]['M']}))
            refs.append(ep.notes(P, n, u)); where.append((p, name))
    got = pitchlib.notes(jobs)
    worst, bad, perpreset = 0.0, [], {}
    for (p, name), r, g in zip(where, refs, got):
        key = '%s/%d' % (p['bank'], p['slot'])
        d = 0.0
        for s in ('osc', 'comb'):
            if len(r[s]) != len(g[s]): d = float('inf'); break
            d = max(d, max(abs(x - y) for x, y in zip(r[s], g[s])))
        worst = max(worst, d)
        perpreset[key] = max(perpreset.get(key, 0.0), d)
        if d > TOL: bad.append((key, p['name'], name, d))
    passing = sum(1 for v in perpreset.values() if v <= TOL)
    print('presets %d, draws %d: %d presets within %g st; largest difference %.3g st' % (len(perpreset), len(jobs), passing, TOL, worst))
    for b in bad[:20]: print('  DIFFERS', b)
    return 0 if not bad else 1


if __name__ == '__main__':
    sys.exit(main())
