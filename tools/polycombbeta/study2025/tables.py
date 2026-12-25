"""tables.py: the saved contents of the Harmony instrument's Event Tables ("scales") in POLYCOMB_2025.

The Event Table record holds its size (u32 columns, u32 rows: Chords 7 x 115, Scales 12 x 65, User 12 x 1) and, when
the table is saved with the ensemble, rows x columns float32 values just before the first KInPort tag. Writes
harmony_tables.json: {table id: {"rows", "cols", "values": [[...] per row], "row_names": list entries by value}}."""
import json, os, struct, sys
import labels, ens

HERE = os.path.dirname(os.path.abspath(__file__))
TABLES = {'Chords': (439721, 439725), 'Scales': (439830, 439834), 'User': (439925, None),
          'Chords 2': (440828, 439725), 'Scales 2': (440938, 439834), 'User 2': (441034, None),
          'Chords 3': (441112, 439725), 'Scales 3': (441222, 439834), 'User 3': (441318, None),
          'Chords 4': (441396, 439725), 'Scales 4': (441506, 439834), 'User 4': (441602, None)}


def read(tag='p25'):
    e = labels.annotate(tag)
    d = open(ens.ENSEMBLES[tag], 'rb').read()
    out = {}
    for name, (tid, lid) in TABLES.items():
        m = e['byid'][tid]
        o = int(m['offset'], 16); seg = d[o:o + m['record_size']]
        # header: u32 columns, u32 rows (found at +637 in all three); data: rows x columns float32 at header + 112,
        # row-major, ending 5 bytes before the first KInPort tag. Reaktor reads row = the List's value (0-based rows).
        best = None
        for k in range(636, 700):
            cols, rows = struct.unpack_from('<II', seg, k)
            if not (1 <= cols <= 32 and 1 <= rows <= 256): continue
            s0 = k + 112; n = cols * rows
            if s0 + 4 * n > seg.find(b'KInPort'): continue
            vals = struct.unpack_from('<%df' % n, seg, s0)
            if all(v == int(v) and -48 <= v <= 48 for v in vals) and abs(seg.find(b'KInPort') - (s0 + 4 * n) - 5) <= 8:
                best = (k, cols, rows, s0, vals); break
        if not best:
            out[name] = None; continue
        k, cols, rows, s, vals = best
        rn = None
        if lid:
            ents = e['byid'][lid]['entries']
            rn = {int(v): lab for lab, v, i in ents}
        out[name] = dict(table_id=tid, cols=cols, rows=rows, offset_in_record=s,
                         values=[list(vals[r * cols:(r + 1) * cols]) for r in range(rows)],
                         row_names=[rn.get(r) if rn else None for r in range(rows)])
    return out


if __name__ == '__main__':
    t = read()
    json.dump(t, open(os.path.join(HERE, 'harmony_tables.json'), 'w'), indent=0)
    for name, x in t.items():
        if not x: print(name, 'not found'); continue
        base = name.split()[0]
        if base != name and t.get(base) and x['values'] == t[base]['values']:
            print(name, x['cols'], 'x', x['rows'], '= slot 1'); continue
        print(name, x['cols'], 'x', x['rows'])
        for r, row in enumerate(x['values'][:200]):
            print('  %3d %-14s %s' % (r, x['row_names'][r], ' '.join('%g' % v for v in row)))
