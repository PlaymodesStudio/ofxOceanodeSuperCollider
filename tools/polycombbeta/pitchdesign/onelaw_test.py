#!/usr/bin/env python3
"""The single law, proof (a): every voice's note at rest, the older law (version-1 model, scPolycombBetaPitchV1.h)
against the single law (scPolycombBetaPitch.h), both sets, every voice that sounds, the random index u = 0, 0.37,
0.5, 1, the played note 60 (and, reported apart, 48 / 67), the start values of the other draws (frozen) or their most likely value.

    python3 onelaw_test.py --old OLD_BANKS --new NEW_BANKS [--patches DIR] [--tol 1e-4]

--old: the bank files before the single law (version-1 maps); --new: the same banks rewritten by mapbanks.py (the
new side is read from those files, so the converter's output is what is tested). --patches: copies of saved patches
(*.json with a "polycombBetaBox" sound): there the new side is the node's migration (the same C++ function).
Prints per file the presets, the largest difference and the voices that differ in any bit; exit 0 when nothing is
above the tolerance.
"""
import argparse, json, os, pathlib, sys
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent))
import pitchlib, mapbanks

US = (0.0, 0.37, 0.5, 1.0)


def run(records):
    out = {}
    for line in pitchlib.run('\n'.join(records) + '\n').split('\n'):
        w = line.split()
        if w and w[0] == 'compare': out[w[1]] = (float(w[2]), int(w[3]), int(w[4]), float(w[5]), int(w[6]))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--old', required=True); ap.add_argument('--new'); ap.add_argument('--patches'); ap.add_argument('--tol', type=float, default=1e-4)
    a = ap.parse_args()
    sound, legacy = mapbanks._tables()
    newkeys = {f[0] for f in mapbanks.fields()}
    vkeys = {f[0] for f in mapbanks.vector_fields()}
    records, where = [], {}
    cmp = 'compare ' + ' '.join('%g' % u for u in US)
    for name in sorted(os.listdir(a.old)):
        if not name.endswith('.json'): continue
        old = json.load(open(os.path.join(a.old, name)))['slots']
        new = json.load(open(os.path.join(a.new, name)))['slots'] if a.new else [None] * len(old)
        for i, (s, t) in enumerate(zip(old, new)):
            if not isinstance(s, dict): continue
            rid = '%s/%d' % (name[:-5], i)
            rec = mapbanks._record(rid, s, sound, legacy)
            if t is not None:
                assert t.get('Pitch_Map_Version') == 2, rid
                rec += ['n %s %.9g' % (k, float(v)) for k, v in t.items() if k in newkeys]
                rec += ['nv %s %s' % (k, ' '.join('%.9g' % x for x in v)) for k, v in t.items() if k in vkeys]
            records += rec + [cmp, 'end']
            where[rid] = s.get('name', '')
    if a.patches:
        for name in sorted(os.listdir(a.patches)):
            if not name.endswith('.json'): continue
            s = json.load(open(os.path.join(a.patches, name)))['polycombBetaBox']
            rid = 'patch:' + name
            records += mapbanks._record(rid, s, sound, legacy) + [cmp, 'end']
            where[rid] = 'version %s' % s.get('Pitch_Map_Version')
    res = run(records)
    worst, bad, differ = 0.0, [], 0
    other = []
    for rid, (d, nd, n, do, ndo) in res.items():
        worst = max(worst, d); differ += nd > 0
        if d > a.tol: bad.append((rid, where[rid], d, nd, n))
        if do > a.tol: other.append((rid, where[rid], do, ndo))
    print('presets %d: largest difference %.3g st; %d presets with a voice that differs in any bit; %d above %g st'
          % (len(res), worst, differ, len(bad), a.tol))
    for rid, (d, nd, n, do, ndo) in res.items():
        if nd: print('  bits %-28s %-26s largest %.3g st, %d of %d notes' % (rid, where[rid][:26], d, nd, n))
    for b in bad: print('  DIFFERS', b)
    print('at the played notes 48 / 67 (the played note counted twice by Scales&Chords 6 and the like): %d presets above %g st'
          % (len(other), a.tol))
    for o in other: print('  played note: %-24s %-26s largest %.3g st, %d notes' % (o[0], o[1][:26], o[2], o[3]))
    return 0 if not bad else 1


if __name__ == '__main__':
    sys.exit(main())
