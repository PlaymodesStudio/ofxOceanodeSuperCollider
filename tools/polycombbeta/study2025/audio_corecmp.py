"""audio_corecmp.py: canonical comparison of decoded Core cells across ensembles.

The extractor's hashes (`sha256` of the record, `decoded_sha256` of the document) never match across files, even for
the same library cell: they cover object ids, positions and text. `canon(structure)` keeps only what computes:
module types in index order, their numeric properties (and the port index of macro pins), inner structures, and
the wires (module index + pin, quick constants by value, buses by their raw words). Names, comments, positions,
colours and checksums are ignored. Two things Reaktor 6 adds when it saves a Reaktor 5 cell are normalised away, or
no cell of the 2025 file (saved by Reaktor 6, signature 0x22f300) could equal one of the PolyComb 10 file
(0x228d00): the root macro "legacy R5 SR for AudioCell" (dropped), and the sample-rate clock / rate, which the old
file wires as scoped buses and the new one as built-in buses (all become SR). Pin modules keep only
their port index.
    strict(tag, cell id)  -> hash of the canonical form (equal = the same computation, module for module)
    loose(tag, cell id)   -> hash of the sorted multiset of (type, numeric properties) and wire count per structure
                             (equal but strict different = the same parts in another order)
    diff(tagA, idA, tagB, idB) -> lines naming the sub-structures that differ and how
Run: audio_corecmp.py tagA idA tagB idB   |   audio_corecmp.py --table   (the 2025 vs PolyComb 10 pairs)"""
import hashlib, json, sys
import ens

SKIP_STRING = True


def _cells(tag):
    return {c['object_id']: c for c in ens.load(tag)['cells']}


def structure(tag, cid):
    return _cells(tag)[cid]['core_document'].get('structure')


def is_pin(m):
    return 'Pin' in (m.get('type_name') or '') or 'Pin' in (m.get('implementation_class') or '')


def is_legacy_sr(m):
    return (sname(m) or '').startswith('legacy R5 SR')


def props(m):
    out = []
    pin = is_pin(m)
    for p in (m.get('properties') or {}).get('properties', []):
        vt = p.get('value_type')
        if pin and p['property_id'] != 9: continue
        if vt in ('integer', 'float64', 'float32', 'float', 'boolean'):
            v = p.get('value')
            if isinstance(v, float): v = round(v, 9)
            out.append((p['property_id'], v))
    return tuple(sorted(out, key=lambda x: (x[0], str(x[1]))))


def endpoint(e, remap=None):
    k = e['kind']
    if k == 'module_pin':
        i = e['module_index']
        return ('m', remap[i] if remap else i, e['pin_index'])
    if k == 'quick_constant': return ('c', round(e['value'], 9))
    w = tuple(e.get('raw_words') or ())
    # the sample-rate clock and rate: one token (the old file numbers its scoped buses per cell, so clock and rate
    # cannot be told apart there; the pin a wire reaches says which it is, and that pin is compared)
    if k == 'legacy_or_builtin_bus' and len(w) > 3 and w[3] == 1381171456: return ('SR',)
    if k == 'scoped_bus' and len(w) == 5 and w[2:4] == (1, 2): return ('SR',)
    return (k, w)


def kept(s):
    """(modules kept, {old index: new index}) without the legacy sample-rate macro."""
    keep = [m for m in s['modules'] if not is_legacy_sr(m)]
    remap = {}
    n = 0
    for i, m in enumerate(s['modules']):
        if is_legacy_sr(m): remap[i] = -1
        else: remap[i] = n; n += 1
    return keep, remap


def wires(s, remap):
    out = []
    for c in s['connections']:
        a, b = endpoint(c['source'], remap), endpoint(c['target'], remap)
        if (a[0] == 'm' and a[1] == -1) or (b[0] == 'm' and b[1] == -1): continue
        out.append((a, b))
    return sorted(out, key=repr)


def canon(s):
    if s is None: return None
    keep, remap = kept(s)
    mods = tuple((m.get('type_name') or m.get('implementation_class'), m.get('flavor'), props(m),
                  canon(m.get('inner_structure')) if m.get('inner_structure') else None) for m in keep)
    return (mods, tuple(wires(s, remap)))


def loose_canon(s):
    if s is None: return None
    keep, remap = kept(s)
    mods = tuple(sorted(((m.get('type_name') or m.get('implementation_class') or ''), str(m.get('flavor')), str(props(m)),
                         str(loose_canon(m.get('inner_structure'))) if m.get('inner_structure') else '') for m in keep))
    return (mods, len(wires(s, remap)))


def h(x):
    return hashlib.sha256(repr(x).encode()).hexdigest()[:12]


def strict(tag, cid): return h(canon(structure(tag, cid)))
def loose(tag, cid): return h(loose_canon(structure(tag, cid)))


def count(s):
    return sum(1 + (count(m['inner_structure']) if m.get('inner_structure') else 0) for m in s['modules'] if not is_legacy_sr(m))


def sname(m):
    s = m.get('inner_structure')
    return (s and (s.get('properties') or {}).get('name')) or m.get('name') or ''


def diff(sa, sb, path='root', out=None, limit=40):
    out = [] if out is None else out
    if len(out) >= limit: return out
    if canon(sa) == canon(sb): return out
    (ma, ra), (mb, rb) = kept(sa), kept(sb)
    ta = [(m.get('type_name'), m.get('flavor')) for m in ma]; tb = [(m.get('type_name'), m.get('flavor')) for m in mb]
    if ta != tb:
        from collections import Counter
        ca, cb = Counter(t for t, f in ta), Counter(t for t, f in tb)
        out.append('%s: modules differ: %d vs %d; only A %s; only B %s' % (path, len(ma), len(mb), dict(ca - cb), dict(cb - ca)))
        return out
    for i, (x, y) in enumerate(zip(ma, mb)):
        if props(x) != props(y):
            out.append('%s/m%d %s "%s": properties %s vs %s' % (path, i, x.get('type_name'), sname(x), [p for p in props(x) if p not in props(y)], [p for p in props(y) if p not in props(x)]))
        if x.get('inner_structure') and y.get('inner_structure'):
            diff(x['inner_structure'], y['inner_structure'], '%s/m%d(%s)' % (path, i, sname(x)), out, limit)
    wa, wb = wires(sa, ra), wires(sb, rb)
    if wa != wb:
        out.append('%s: wires differ: only A %s ; only B %s' % (path, [w for w in wa if w not in wb][:8], [w for w in wb if w not in wa][:8]))
    return out


PAIRS = [   # (what, 2025 cell, PolyComb 10 cell)
    ('Osc 4-Wave (SawFM / Pulse / Triangle / Sine)', 143609, 15394),
    ('Osc FM sine', 143614, 15414),
    ('Osc Digital Noise', 143627, 15419),
    ('Osc geiger pulse (Impulse)', 143649, 38413),
    ('Osc Saw', 532592, 54356),
    ('Osc click (Impulse on gate)', 172915, 38413),
    ('Osc BLsaw', 523671, 54356),
    ('Comb2 delay', 464025, 70907),
    ('Comb2 cell', 464047, 70929),
    ('RingMod detune draw', 362448, 40087),
    ('POLY LFO1 MultiWave', 317257, 6679),
    ('POLY LFO2 MultiWave', 455832, 7052),
    ('POLY LFO3 MultiWave vs p10 POLY LFO1', 532698, 6679),
    ('mono LFO1', 455497, 22710),
    ('mono LFO2', 491011, 24531),
    ('mono LFO3 vs p10 MONO LFO1', 491100, 22710),
]


def table():
    rows = []
    for what, a, b in PAIRS:
        sa, sb = structure('p25', a), structure('p10', b)
        same = canon(sa) == canon(sb)
        row = dict(what=what, p25=a, p10=b, p25_modules=count(sa), p10_modules=count(sb), strict_equal=same,
                   loose_equal=loose_canon(sa) == loose_canon(sb), diff=[] if same else diff(sa, sb)[:12])
        rows.append(row)
    return rows


if __name__ == '__main__':
    if sys.argv[1:2] == ['--table']:
        for r in table():
            print('%-46s %6d vs %-6d modules %4d / %-4d  %s' % (r['what'], r['p25'], r['p10'], r['p25_modules'], r['p10_modules'],
                  'EQUAL' if r['strict_equal'] else ('same parts, other order' if r['loose_equal'] else 'DIFFERENT')))
            for d in r['diff']: print('      ', d[:300])
    else:
        ta, a, tb, b = sys.argv[1], int(sys.argv[2]), sys.argv[3], int(sys.argv[4])
        sa, sb = structure(ta, a), structure(tb, b)
        print('strict', strict(ta, a), strict(tb, b), 'loose', loose(ta, a), loose(tb, b), 'modules', count(sa), count(sb))
        for d in diff(sa, sb): print(d[:400])
