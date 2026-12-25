#!/usr/bin/env python3
"""Independent raw reader of every snapshot STATE of a Reaktor .ens (no extractor values used).

    raw.py FILE.ens EXTRACT.json OUT.pkl

Why: the extractor reads only the first instrument state of an ensemble snapshot, and in multi-instrument ensembles
it maps overlapping snapshot ids onto the wrong instrument (study2025/REPORT.md section 0). Its record words are
right (checked: POLYCOMB_2025, 403 of 403 Synth states identical to this reader), but states it does not report
are lost. This reader is study2025/snapraw.py made generic:

  - a state = a run of contiguous snapshot records `size u32, 9, 2, type, ..., local id`; a 40-byte record holds the
    stored word at +36 (fader: normalized float32 bits; list / switch: entry id), a 32-byte record = not stored;
  - DSIN metadata (bank names + slot tables by entry uuid, ensemble / instrument scope, Unicode container names);
  - the preset name = the UTF-16 name after the DSIN header (extract.NAME_RE), the last one before the state
    (the decoder's KNOWN BUG puts placeholder names on whole banks; the raw name is the true one);
  - the instrument of a state: the top-level instrument whose snapshot ids (from the extract's records that carry a
    path) hold most of the run's ids.
OUT: dict(meta, states=[dict(offset, entry, bank, slot, cont, scope, inner, raw_name, instrument, rec={sid: (size,
type, word)})], inst_sids={instrument: [sids]}).
"""
import collections, hashlib, json, os, pickle, re, struct, sys, bisect

PAT = re.compile(b'\x09\x00\x00\x00\x02\x00\x00\x00', re.S)
NAME_RE = re.compile(rb'DSINl.{15}DSIN.{32}((?:[\x20-\x7e]\x00){2,60})', re.S)


def runs(d):
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    recs = []
    for m in PAT.finditer(d):
        c = m.start() - 4
        if c < 4:
            continue
        sz = u(c)
        if 32 <= sz <= 1 << 20 and sz % 4 == 0 and c + sz + 8 <= len(d):
            recs.append((c, sz, u(c + 12), u(c - 4), u(c + 36) if sz == 40 else None))
    groups, grp, prev = [], [], None
    for r in recs:
        if prev and r[0] == prev[0] + prev[1] + 8:
            grp.append(r)
        else:
            if grp:
                groups.append(grp)
            grp = [r]
        prev = r
    if grp:
        groups.append(grp)
    return groups


def meta(d):
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    banks, conts, entries, states = [], [], [], []
    for m in re.finditer(b'DSIN', d):
        b = m.start()
        if b + 124 <= len(d):
            tag, size = u(b + 4), u(b + 8)
            if tag in (101, 109) and size >= 112 and u(b + 12) == 0 and u(b + 16) == 1 and d[b + 20:b + 24] == b'hsin':
                end = b + size + 12
                if tag == 101:
                    entries.append((b, end, d[b + 32:b + 48].hex()))
                elif d[b + 76:b + 80] == b'DSIN' and u(b + 120) <= 1:
                    states.append((b, end, 'ensemble' if u(b + 120) == 1 else 'instrument'))
        for delta in (20, 32):
            if b + delta + 4 > len(d):
                continue
            L = u(b + delta)
            if not (2 <= L <= 512):
                continue
            s, e = b + delta + 4, b + delta + 4 + 2 * L
            try:
                name = d[s:e].decode('utf-16le')
            except UnicodeDecodeError:
                continue
            if not name.isprintable():
                continue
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


def inner_name(d, start):
    u = lambda o: struct.unpack_from('<I', d, o)[0]
    for back in (108, 116):
        ne = start - back
        if ne < 8 or d[ne:ne + 12] != b'\x09\x00\x00\x00\x02\x00\x00\x00\x09\x00\x00\x00':
            continue
        for L in range(1, 513):
            o = ne - 4 - L
            if o < 0:
                break
            if u(o) == L:
                try:
                    return d[o + 4:ne].decode('utf-8')
                except UnicodeDecodeError:
                    return None
    return None


def inst_sids_from_extract(x):
    c = collections.defaultdict(collections.Counter)
    for s in x.get('snapshots', []):
        for p in s['params']:
            if p[0] and p[1] is not None:
                c[p[1]][p[0].split('/')[1]] += 1
    out = collections.defaultdict(set)
    for sid, cc in c.items():
        for inst in cc:
            out[inst].add(sid)
    return {k: v for k, v in out.items()}


def main():
    src, xj, outp = sys.argv[1:4]
    d = open(src, 'rb').read()
    x = json.load(open(xj))
    IS = inst_sids_from_extract(x)
    banks, conts, entries, sts = meta(d)
    names = [(m.start(1), m.group(1).decode('utf-16-le')) for m in NAME_RE.finditer(d)]
    noffs = [o for o, n in names]
    eoffs = [e[0] for e in entries]
    soffs = [s[0] for s in sts]
    boffs = [b[0] for b in banks]
    coffs = [c[0] for c in conts]
    out = []
    for g in runs(d):
        off = g[0][0]
        ids = [r[3] for r in g]
        k = bisect.bisect_right(eoffs, off) - 1
        ent = entries[k] if k >= 0 and entries[k][0] < off < entries[k][1] else None
        if len(g) < 2 and ent is None:
            continue
        best, bs = None, (0, 0)
        for inst, ss in IS.items():
            hit = sum(1 for i in ids if i in ss)
            sc = (hit, -len(ss))
            if hit and sc > bs:
                best, bs = inst, sc
        k = bisect.bisect_right(boffs, off) - 1
        bank = banks[k] if k >= 0 else None
        k = bisect.bisect_right(soffs, off) - 1
        st = sts[k] if k >= 0 and sts[k][0] < off < sts[k][1] else None
        k = bisect.bisect_right(coffs, off) - 1
        cont = conts[k][1] if k >= 0 and ent is not None and conts[k][0] > ent[0] else None
        k = bisect.bisect_right(noffs, off) - 1
        rn = names[k] if k >= 0 else None
        out.append(dict(offset=off, entry=ent[0] if ent else None, entry_uuid=ent[2] if ent else None,
                        bank=bank[1] if bank else None, bank_offset=bank[0] if bank else None,
                        slot=(bank[2].get(ent[2]) if bank and ent else None), cont=cont,
                        scope=st[2] if st else None, inner=inner_name(d, off),
                        raw_name=rn[1] if rn else None, raw_name_offset=rn[0] if rn else None,
                        instrument=best, hit=bs[0], n=len(g),
                        rec={r[3]: (r[1], r[2], r[4]) for r in g}))
    st = os.stat(src)
    pickle.dump(dict(meta=dict(path=src, size=st.st_size, sha1=hashlib.sha1(d).hexdigest()), states=out,
                     inst_sids={k: sorted(v) for k, v in IS.items()}, names=names,
                     banks=[(b[0], b[1], len(b[2])) for b in banks]),
                open(outp, 'wb'), protocol=4)
    c = collections.Counter((s['instrument'], s['scope']) for s in out if s['n'] >= 20)
    print(os.path.basename(src), len(out), 'states;', ', '.join('%s/%s:%d' % (a, b, n) for (a, b), n in c.most_common(6)))


if __name__ == '__main__':
    main()
