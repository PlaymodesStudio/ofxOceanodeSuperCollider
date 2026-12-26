#!/usr/bin/env python3
"""The pitch map's fold-aways, proof: a sound loads with them (scPolycombBetaBox::complete -> scPolycombBetaPitch.h
foldKeyStart(): the resonators' random key that is never drawn joins Shift) and must play the same notes, bit for bit.

    python3 fold_test.py BANKS_FOLDER [LIBRARY_FOLDER]

For every slot (bank files, snapshot_*.json of a library): the pitch model's notes (pitch_native, the node's C++) of the
slot as saved against the slot folded ("fold"), both sets, every sounding voice:
  at rest   the static draws, random index u = 0 / 0.37 / 0.5 / 1, played notes 60 / 48 / 67
  drawn     six sets of random draws (each voice's index and octave, the oscillators' key, the transpose, the step each
            set is on); the resonators' key: its start value on the saved side (it is never drawn), 0 on the folded side
Exit 0 when no note differs in any bit.
"""
import json, os, pathlib, random, sys
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(HERE.parent))
import pitchlib, mapbanks


def slots_of(banks, library=None):
    out = []
    for f in sorted(pathlib.Path(banks).glob('*.json')):
        for i, s in enumerate(json.load(open(f)).get('slots', [])):
            if isinstance(s, dict): out.append(('%s/%d' % (f.stem, i), s))
    if library:
        for f in sorted(pathlib.Path(library).glob('snapshot_*.json')):
            s = json.load(open(f))
            if isinstance(s, dict): out.append(('library/' + f.stem, s))
    return out


def main():
    if len(sys.argv) < 2:
        print(__doc__); return 2
    slots = [(r, s) for r, s in slots_of(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None) if s.get(mapbanks.MARKER) == mapbanks.VERSION]
    sound, _ = mapbanks._tables()
    mapkeys = {f[0] for f in mapbanks.fields()}
    vkeys = {f[0] for f in mapbanks.vector_fields()}
    default = {f[0]: f[4] for f in mapbanks.fields()}
    _, folded = mapbanks.fold_slots([s for _, s in slots])
    folded = set(folded)
    rnd = random.Random(7)

    def rec(i, s, extra, fold):
        L = ['begin %d' % i]
        for c in sound:
            v = s.get(c['key'], c['def'])
            if isinstance(v, (bool, int, float)): L.append('c %s %.9g' % (c['sc'], float(v)))
        L += ['n %s %.9g' % (k, float(v)) for k, v in s.items() if k in mapkeys]
        L += ['nv %s %s' % (k, ' '.join('%.9g' % x for x in v)) for k, v in s.items() if k in vkeys]
        return L + (['fold'] if fold else []) + extra + ['end']

    saved, fold, where = [], [], []
    for i, (rid, s) in enumerate(slots):
        start = float(s.get('Comb_Map_Key_Start', default['Comb_Map_Key_Start']))
        for played in (60, 48, 67):
            for u in (0.0, 0.37, 0.5, 1.0):
                ex = ['played %d' % played, 'static %g' % u]
                saved += rec(i, s, ex, False); fold += rec(i, s, ex, True); where.append((rid, 'rest'))
        for _ in range(6):
            us = [rnd.random() for _ in range(48)]; octs = [float(rnd.randint(-2, 3)) for _ in range(48)]
            ko, tr = float(rnd.randint(-3, 3)), float(rnd.choice([-6, -3, 0, 3, 6]))
            kc = start if i in folded else float(rnd.randint(-3, 3))
            so, sc = rnd.randint(0, 3), rnd.randint(0, 3)
            d = lambda k: 'draws ' + ' '.join('%.9g' % x for x in us + octs + [ko, k, tr]) + ' %d %d' % (so, sc)
            saved += rec(i, s, ['played 60', d(kc)], False); fold += rec(i, s, ['played 60', d(0.0 if i in folded else kc)], True)
            where.append((rid, 'drawn'))
    notes = lambda lines: [l for l in pitchlib.run('\n'.join(lines) + '\n').split('\n') if l.startswith('notes ')]
    A, B = notes(saved), notes(fold)
    assert len(A) == len(B) == len(where)
    bad = [where[k] for k in range(len(A)) if A[k] != B[k]]
    print('slots %d, folded %d; records %d (at rest %d): %d differ in any bit'
          % (len(slots), len(folded), len(A), sum(1 for w in where if w[1] == 'rest'), len(bad)))
    for b in bad[:20]: print('  DIFFERS', b)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
