"""snapraw.py: an independent reader of the snapshot records of a Reaktor .ens, per INSTRUMENT.

Why: the extractor maps a snapshot record's local id (= the control's snapshot id inside its instrument) through
snapshot ids that are unique in the WHOLE file. POLYCOMB_2025 has ten instruments whose snapshot ids overlap (8, 9, 11,
12, 21, 128 ... exist in the Synth and in Compressor / delay2 / Tube / Harmony), so the extractor
  - drops the Synth's records whose id exists in another instrument too (Cut, Res, Shape, post Res / Cut, Pitch ...),
  - maps a Synth record onto ANOTHER instrument's control where only that one has the id,
  - reads only the first instrument state of an ensemble snapshot (OCTOBER 2020 stores ten: Synth, Compressor, delay2,
    reverb, 3-Band EQ, Vol, Tube 3X, SineShaper, Harmony, Brick), and names it by its inner name (TEST-CHANS).
This reader walks the raw records itself:

  states(tag) -> list of dicts, file order:
     offset, instrument (top-level instrument object id), inner (the state's own name, may be None),
     bank, bank_slot, container (the Unicode preset name of an ensemble snapshot / instrument preset),
     scope ('ensemble' / 'instrument' / None), entry (offset of the DSIN entry holding it, ensemble snapshots),
     records: [(local_id, size, type_code, raw_u32 or None)]
  values(tag, state) -> {sid: dict(path, label, type, v (control units / entry id), n (normalized), stored)}

A record of 32 bytes is an empty state: the control did not exist when the snapshot was stored (or holds nothing).
Integer records (type 1) are entry ids for Lists / Switches (1-based), as in the PolyComb 10 converter.
"""
import os, re, struct, sys, json, pickle, collections
import ens, labels

PAT = re.compile(b'\x09\x00\x00\x00\x02\x00\x00\x00', re.S)


def _runs(d):
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    recs = []
    for m in PAT.finditer(d):
        c = m.start() - 4
        if c < 4: continue
        sz = u(c)
        if 32 <= sz <= 1 << 20 and sz % 4 == 0 and c + sz + 8 <= len(d):
            recs.append((c, sz, u(c + 12), u(c - 4), u(c + 36) if sz == 40 else None))
    groups, grp, prev = [], [], None
    for r in recs:
        if prev and r[0] == prev[0] + prev[1] + 8: grp.append(r)
        else:
            if grp: groups.append(grp)
            grp = [r]
        prev = r
    if grp: groups.append(grp)
    return groups


def _meta(d):
    """DSIN metadata as the extractor reads it: bank names + slot tables, entries (uuid), container names, states."""
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    banks, conts, entries, states = [], [], [], []
    for m in re.finditer(b'DSIN', d):
        b = m.start()
        if b + 124 <= len(d):
            tag, size = u(b + 4), u(b + 8)
            if tag in (101, 109) and size >= 112 and u(b + 12) == 0 and u(b + 16) == 1 and d[b + 20:b + 24] == b'hsin':
                end = b + size + 12
                if tag == 101: entries.append((b, end, d[b + 32:b + 48].hex()))
                elif d[b + 76:b + 80] == b'DSIN' and u(b + 120) <= 1:
                    states.append((b, end, 'ensemble' if u(b + 120) == 1 else 'instrument'))
        for delta in (20, 32):
            if b + delta + 4 > len(d): continue
            L = u(b + delta)
            if not (2 <= L <= 512): continue
            s, e = b + delta + 4, b + delta + 4 + 2 * L
            try:
                name = d[s:e].decode('utf-16le')
            except UnicodeDecodeError:
                continue
            if not name.isprintable(): continue
            if delta == 20:
                slots = {}
                if e + 12 <= len(d) and u(e) == 1 and u(e + 4) == 1 and u(e + 8) <= 128:
                    for k in range(u(e + 8)):
                        row = e + 12 + k * 20
                        slots[d[row + 4:row + 20].hex()] = u(row)
                banks.append((b, name, slots))
            else:
                conts.append((b, name))
    return banks, conts, entries, states


def _inner_name(d, start):
    """The state's own name: u32 length, utf-8 name, 9 2 9 ..., 108 bytes before the first record (or 116)."""
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    for back in (108, 116):
        ne = start - back       # name end
        if ne < 8 or d[ne:ne + 12] != b'\x09\x00\x00\x00\x02\x00\x00\x00\x09\x00\x00\x00': continue
        for L in range(1, 513):
            o = ne - 4 - L
            if o < 0: break
            if u(o) == L:
                try:
                    return d[o + 4:ne].decode('utf-8')
                except UnicodeDecodeError:
                    return None
    return None


def _instr_sids(tag):
    """{instrument id: {snapshot id: module}}. Panel controls carry the id (extractor: u32 at +0xd2 minus 10000);
    Receives (whose chosen Send is snapshot state) at +0xd2 too, Snap Values at +0x59: read here from the raw record."""
    e = labels.annotate(tag)
    d = open(ens.ENSEMBLES[tag], 'rb').read()
    out = collections.defaultdict(dict)
    for m in e['modules']:
        root = int(m['hierarchy_path'].split('/')[1].split('#')[1])
        if 'snapshot_control_id' in m:
            out[root][m['snapshot_control_id']] = m
        elif m['type_name'] in ('Receive', 'Snap Value', 'Snap Value Array'):
            o = int(m['offset'], 16)
            for k in ((0xd2,) if m['type_name'] == 'Receive' else (0x59, 0xd2)):
                ref = struct.unpack_from('<I', d, o + k)[0]
                if 10000 < ref < 1000000:
                    m = dict(m); m['snapshot_control_id'] = ref - 10000; m['sid_source'] = 'raw+%#x' % k
                    out[root][ref - 10000] = m
                    break
    return out


def states(tag, rebuild=False):
    pk = os.path.join(ens.SCRATCH, 'cache', tag + '.states.pkl')
    if os.path.exists(pk) and not rebuild:
        return pickle.load(open(pk, 'rb'))
    d = open(ens.ENSEMBLES[tag], 'rb').read()
    sids = _instr_sids(tag)
    banks, conts, entries, sts = _meta(d)
    out = []
    ens_entries = set()
    for x in entries:
        if any(st[0] > x[0] and st[1] <= x[1] and st[2] == 'ensemble' for st in sts): ens_entries.add(x[0])
    for g in _runs(d):
        ids = [r[3] for r in g]
        if len(g) < 1: continue
        # instrument: the one whose snapshot-id set holds the most of the run's ids (ties: the smaller set)
        off = g[0][0]
        ent = [x for x in entries if x[0] < off < x[1]]
        ent = ent[-1] if ent else None
        if len(g) < 2 and not (ent and ent[0] in ens_entries and any(len(ss) == 1 and ids[0] in ss for ss in sids.values())):
            continue        # lone records: table / UI data, not a state (except a one-control instrument: Vol)
        best, bs, ties = None, (0, 0), []
        for root, ss in sids.items():
            hit = sum(1 for i in ids if i in ss)
            sc = (hit, -len(ss))
            if hit and sc > bs: best, bs, ties = root, sc, [root]
            elif hit and sc == bs: ties.append(root)
        if best is None or bs[0] < max(1, 0.6 * len(set(ids))): continue
        if len(ties) > 1 and ent:
            # instruments with the same snapshot-id set (Tube 3X / Brick): the entry stores them in instrument order
            used = [o['instrument'] for o in out if o['entry'] == ent[0]]
            free = [r for r in sorted(ties) if r not in used]
            best = free[0] if free else best
        bank = [b for b in banks if b[0] < off]
        bank = bank[-1] if bank else None
        st = [x for x in sts if x[0] < off < x[1]]
        st = st[-1] if st else None
        cont = [c for c in conts if c[0] < off and (ent is None or c[0] > ent[0])]
        cont = cont[-1][1] if cont and (ent is not None) else None
        out.append(dict(offset=off, instrument=best, inner=_inner_name(d, off), bank=bank[1] if bank else None,
                        bank_offset=bank[0] if bank else None,
                        bank_slot=(bank[2].get(ent[2]) if bank and ent else None), container=cont,
                        scope=st[2] if st else None, entry=ent[0] if ent else None,
                        records=[(r[3], r[1], r[2], r[4]) for r in g]))
    os.makedirs(os.path.dirname(pk), exist_ok=True)
    pickle.dump(out, open(pk, 'wb'), protocol=4)
    return out


_SIDS = {}


def sidmap(tag):
    if tag not in _SIDS: _SIDS[tag] = _instr_sids(tag)
    return _SIDS[tag]


def control_value(m, rec):
    """(value in the control's units or entry id, normalized or None, stored?)"""
    lid, size, tc, raw = rec
    if size != 40 or raw is None:
        return None, None, False
    if tc == 1:
        v = struct.unpack('<i', struct.pack('<I', raw))[0]
        return v, None, True
    if tc == 2:
        n = struct.unpack('<f', struct.pack('<I', raw))[0]
        cp = (m or {}).get('control_properties') or {}
        lo, hi = cp.get('range_endpoint_1'), cp.get('range_endpoint_2')
        t = (m or {}).get('type_name')
        if lo is None or hi is None:
            return None, n, True
        if t == 'Button':
            return (hi if n >= 0.5 else lo), n, True
        return lo + n * (hi - lo), n, True
    return None, None, True


def values(tag, st):
    sm = sidmap(tag).get(st['instrument'], {})
    out = {}
    for rec in st['records']:
        m = sm.get(rec[0])
        v, n, stored = control_value(m, rec)
        out[rec[0]] = dict(path=re.sub(r'#\d+', '', m['hierarchy_path']) if m else None,
                           id=m['object_id'] if m else None, label=(m or {}).get('label'), type=(m or {}).get('type_name'),
                           v=v, n=n, stored=stored, size=rec[1])
    return out


if __name__ == '__main__':
    for t in sys.argv[1:]:
        S = states(t, rebuild=True)
        c = collections.Counter((s['instrument'], s['bank'], s['scope']) for s in S)
        print(t, len(S), 'states')
        for k, n in c.items(): print('  ', k, n)
