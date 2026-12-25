"""oldmatch.py: for the controls the OLD banks of POLYCOMB_2025 store (SELECTED, Bank 2, 2018 ...), find the control of
an older ensemble that holds the same value in the same-named snapshot of the same bank / slot.

    python3.14 oldmatch.py [ref=p10] -> writes oldmatch_<ref>.json and prints a table

A match is counted on the stored value in the control's own units (fader: lo + n (hi - lo); list / switch: entry id;
button: on / off) and on the raw normalized word. Pairs = snapshots stored in both with the same bank, slot and name."""
import json, os, re, sys, struct, collections
import snapraw

HERE = os.path.dirname(os.path.abspath(__file__))
SYN = {'p25': 143572, 'p25_8ch': 143572}


def synth_states(tag):
    inst = SYN.get(tag, 5)
    return [s for s in snapraw.states(tag) if s['instrument'] == inst and s['scope'] != 'ensemble' or (s['instrument'] == inst and s['bank'] == 'OCTOBER 2020')]


def table(tag, s):
    return snapraw.values(tag, s)


def key(s):
    return (s['bank'], s['bank_slot'], (s['container'] or s['inner'] or '').strip().lower())


def main(ref='p10', tag='p25'):
    A = {key(s): s for s in synth_states(tag) if s['bank'] != 'OCTOBER 2020'}
    B = {key(s): s for s in synth_states(ref)}
    pairs = [(A[k], B[k]) for k in A if k in B]
    print(tag, len(A), ref, len(B), 'pairs', len(pairs))
    TA = [table(tag, a) for a, b in pairs]
    TB = [table(ref, b) for a, b in pairs]
    sidsA = sorted({i for t in TA for i, x in t.items() if x['stored'] and x['path']})
    sidsB = sorted({i for t in TB for i, x in t.items() if x['stored'] and x['path']})
    rows = []
    for i in sidsA:
        best = []
        for j in sidsB:
            n = eqv = eqr = 0
            for ta, tb, (a, b) in zip(TA, TB, pairs):
                xa, xb = ta.get(i), tb.get(j)
                if not (xa and xb and xa['stored'] and xb['stored']): continue
                n += 1
                if xa['v'] is not None and xb['v'] is not None and abs(xa['v'] - xb['v']) <= 1e-4 * max(1, abs(xb['v'])): eqv += 1
                ra = [r for r in a['records'] if r[0] == i][0][3]; rb = [r for r in b['records'] if r[0] == j][0][3]
                if ra == rb: eqr += 1
            if n: best.append((eqv, eqr, n, j))
        best.sort(reverse=True)
        xa = next(t[i] for t in TA if i in t)
        nA = sum(1 for t in TA if t.get(i, {}).get('stored'))
        top = best[0] if best else None
        same_sid = next((b for b in best if b[3] == i), None)
        xb = next((t[top[3]] for t in TB if top and top[3] in t), None) if top else None
        rows.append(dict(sid=i, path=xa['path'], label=xa['label'], stored_in=nA,
                         best_ref_sid=top[3] if top else None, best_ref_path=xb['path'] if xb else None,
                         best_ref_label=xb['label'] if xb else None,
                         equal_value=top[0] if top else 0, equal_raw=top[1] if top else 0, compared=top[2] if top else 0,
                         same_sid=dict(equal_value=same_sid[0], equal_raw=same_sid[1], compared=same_sid[2]) if same_sid else None))
    json.dump(dict(tag=tag, ref=ref, pairs=len(pairs), rows=rows), open(os.path.join(HERE, 'oldmatch_%s.json' % ref), 'w'), indent=1)
    for r in rows:
        print('%5d %-62s stored %3d | best %s %-52s value %3d raw %3d / %3d %s' % (
            r['sid'], (r['path'] or '')[12:][-62:], r['stored_in'], r['best_ref_sid'], (r['best_ref_path'] or '')[12:][-52:],
            r['equal_value'], r['equal_raw'], r['compared'],
            ('same sid: v%d r%d/%d' % (r['same_sid']['equal_value'], r['same_sid']['equal_raw'], r['same_sid']['compared'])) if r['same_sid'] and r['same_sid']['compared'] and r['best_ref_sid'] != r['sid'] else ''))


if __name__ == '__main__':
    main(*(sys.argv[1:] or ['p10']))
