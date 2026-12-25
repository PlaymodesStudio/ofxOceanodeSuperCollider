#!/usr/bin/env python3
"""Polyphony of each top-level instrument, read from the raw .ens (no decode).

    voices.py FILES.json XDIR OUT.json

An instrument's module record starts `[ 7 "KSModul" 1 0 <u16 record version> 0 9 <u32 object id> 0x1d ...`; its
polyphony is the u32 at +1777 (record version 0x228d: PolyComb 1.7, 10) or +1799 (0x22f3: POLYCOMB_2025), as the
2025 study measured (study2025/REPORT.md section 3; P10 24, P9 32, P16 16, 2025 24). For other record versions
the offset moves with the record's name lengths: it is found as the second of two `1, x, 1` patterns 48 / 60
bytes apart (checked: P10 24, P9 32, P16 16, 2025 24 at the measured offsets)."""
import json, os, re, struct, sys

files = json.load(open(sys.argv[1]))
out = {}
seen = set()
for r in files:
    if not r['local'] or not r['sha1'] or r['sha1'] in seen or not r['path'].endswith('.ens'):
        continue
    seen.add(r['sha1'])
    xp = os.path.join(sys.argv[2], 'x_%s.json' % r['sha1'][:10])
    if not os.path.exists(xp):
        continue
    x = json.load(open(xp))
    insts = [int(i['path'].split('#')[1]) for i in (x.get('instruments') or [])]
    d = open(r['path'], 'rb').read()
    res = {}
    for oid in insts:
        pat = re.compile(re.escape(b'[\x07\x00\x00\x00KSModul\x01\x00\x00\x00\x00') + b'(...)' +
                         re.escape(b'\x09\x00\x00\x00' + struct.pack('<I', oid)), re.S)
        m = pat.search(d)
        if not m:
            res[oid] = None
            continue
        o, ver = m.start(), struct.unpack('<H', m.group(1)[:2])[0]
        u = lambda k: struct.unpack_from('<I', d, o + k)[0]
        # pattern (u32 1, x, 1) twice: the second, 48 bytes (record 0x228d) or 60 bytes (0x22ef / 0x22f2 / 0x22f3)
        # after the first, is the polyphony (+1777 / +1799 in P10 / 2025 whose names are the same length)
        cand = [k for k in range(1650, 1900) if u(k - 4) == 1 and 1 <= u(k) <= 128 and u(k + 4) == 1]
        v = None
        for a in range(len(cand) - 1):
            if cand[a + 1] - cand[a] in (48, 60) and u(cand[a]) == 1:
                v = (u(cand[a + 1]), cand[a + 1])
                break
        res[oid] = dict(voices=v[0] if v else None, offset=v[1] if v else None, version=hex(ver))
    out[r['sha1'][:10]] = dict(name=os.path.basename(r['path']), instruments=res)
    print(os.path.basename(r['path'])[:50].ljust(50), {k: (v or {}).get('voices') for k, v in res.items() if v and v['voices']})
json.dump(out, open(sys.argv[3], 'w'), indent=1)
