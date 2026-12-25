"""oct_vs_older.py FILE.ens [...]: compare the OCTOBER 2020 snapshots of POLYCOMB_2025 with the same-named ones of another
ensemble of the same line (newlfo6, Morph2, Astral ...) WITHOUT decoding that file: raw snapshot records are matched by
their local id (the control's snapshot id), which survives as long as the control was not re-created. Instrument states
are told apart by their record-id sets, taken from POLYCOMB_2025's instruments.

Prints, per preset and instrument: records in both, how many hold the same raw word, how many are stored only in the
2025 file (controls the other file's snapshot lacks), only in the other. Writes oct_vs_older.json."""
import json, os, sys, collections
import snapraw, extract25

HERE = os.path.dirname(os.path.abspath(__file__))


def states_raw(path, sids):
    d = open(path, 'rb').read()
    banks, conts, entries, sts = snapraw._meta(d)
    out = []
    for g in snapraw._runs(d):
        off = g[0][0]
        ent = [x for x in entries if x[0] < off < x[1]]
        ent = ent[-1] if ent else None
        if ent is None: continue
        bank = [b for b in banks if b[0] < off]
        bank = bank[-1] if bank else None
        if not bank or bank[1] != 'OCTOBER 2020': continue
        ids = [r[3] for r in g]
        best, bs = None, 0
        for root, ss in sids.items():
            hit = sum(1 for i in ids if i in ss)
            if hit > bs: best, bs = root, hit
        if best is None or bs < 0.6 * len(set(ids)) or (len(g) < 2 and best != 360615): continue
        used = [o['instrument'] for o in out if o['entry'] == ent[0]]
        if best in used and best in (413301, 516865):
            best = 516865 if best == 413301 else 413301
        cont = [c for c in conts if ent[0] < c[0] < off]
        out.append(dict(entry=ent[0], instrument=best, name=cont[-1][1] if cont else None,
                        rec={r[3]: (r[1], r[4]) for r in g}))
    return out


def main():
    sids = snapraw.sidmap('p25')
    mine = collections.defaultdict(dict)
    for s in snapraw.states('p25'):
        if s['bank'] == 'OCTOBER 2020':
            mine[s['container']][s['instrument']] = {r[0]: (r[1], r[3]) for r in s['records']}
    result = {}
    for path in sys.argv[1:]:
        other = states_raw(path, sids)
        res = {}
        for o in other:
            a = mine.get(o['name'], {}).get(o['instrument'])
            if a is None: continue
            b = o['rec']
            both = [i for i in a if i in b and a[i][0] != 32 and b[i][0] != 32]
            eq = sum(1 for i in both if a[i] == b[i])
            only_a = [i for i in a if a[i][0] != 32 and (i not in b or b[i][0] == 32)]
            only_b = [i for i in b if b[i][0] != 32 and (i not in a or a[i][0] == 32)]
            diff = [i for i in both if a[i] != b[i]]
            res.setdefault(o['name'], {})[extract25.INSTR_NAMES.get(o['instrument'], o['instrument'])] = dict(
                both=len(both), equal=eq, only_2025=only_a[:40], n_only_2025=len(only_a), only_other=only_b[:40],
                n_only_other=len(only_b), differ=diff[:40])
        result[path] = res
        print('==', path, len(res), 'presets matched')
        for name, per in res.items():
            syn = per.get('Synth', {}); har = per.get('Harmony', {})
            fx = sum(1 for k, v in per.items() if k not in ('Synth', 'Harmony') and v['both'] == v['equal'] and not v['n_only_2025'])
            print('  %-24s Synth %3d/%3d eq, +%d only2025 %s, -%d | Harmony %2d/%2d eq +%d -%d | fx instruments identical %d/%d' % (
                name, syn.get('equal', 0), syn.get('both', 0), syn.get('n_only_2025', 0),
                [extract25.clean(snapraw.sidmap('p25')[143572][i]['hierarchy_path']).split('/')[-2] + ':' + str(snapraw.sidmap('p25')[143572][i].get('label')) for i in syn.get('differ', [])][:6],
                syn.get('n_only_other', 0), har.get('equal', 0), har.get('both', 0), har.get('n_only_2025', 0), har.get('n_only_other', 0),
                fx, len(per) - 2))
    json.dump(result, open(os.path.join(HERE, 'oct_vs_older.json'), 'w'), indent=0)


if __name__ == '__main__':
    main()
