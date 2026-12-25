#!/usr/bin/env python3
"""Does the decoder give each snapshot its OWN values? An independent check on the raw bytes.

    check_raw.py EXTRACT.json [ENS]

For every snapshot: the region of the file from its UTF-16 name (the DSIN header regex, extract.raw_names) to the
next snapshot's name. A stored scalar record is `snapshot id (u32), size 40 (u32), payload`, the stored word among
the payload's u32s. Counts, per snapshot, how many of the decoder's stored records are found in the snapshot's own
region with the same word, and how many only elsewhere. Prints the snapshots where the decoder's name differs from
the raw name and where values are not found in their own region."""
import json, struct, sys, bisect, collections

d = json.load(open(sys.argv[1]))
ens = sys.argv[2] if len(sys.argv) > 2 else d['meta']['path']
b = open(ens, 'rb').read()
raw = d['raw_names']
offs = [o for o, n in raw]
bad, checked, names_off = [], 0, []
for s in d['snapshots']:
    cno = int(s['container_name_offset'], 16) if s.get('container_name_offset') else int(s['offset'], 16) - 1200
    k = bisect.bisect_left(offs, cno)
    if k >= len(offs):
        continue
    start = offs[k]
    end = offs[k + 1] if k + 1 < len(offs) else len(b)
    rname = raw[k][1]
    if rname != s['name']:
        names_off.append((s['bank'], s['slot'], s['name'], rname))
    region = b[start:end]
    own = other = 0
    for p in s['params']:
        lid, tc, rawv, val, size = p[1], p[3], p[4], p[5], p[6]
        if val is None or size != 40 or rawv is None:
            continue
        pat = struct.pack('<II', lid, 40)
        found = False
        i = region.find(pat)
        while i >= 0:
            words = struct.unpack_from('<10I', region, i + 8) if i + 48 <= len(region) else ()
            if rawv in words:
                found = True
                break
            i = region.find(pat, i + 1)
        own += found
        other += not found
    checked += 1
    if other > max(2, 0.05 * (own + other)):
        bad.append((s['bank'], s['slot'], s['name'], rname, own, other))
print('%s: %d snapshots checked, %d with values not in their own region, %d decoded names differ from raw names'
      % (d['meta']['path'].split('/')[-1], checked, len(bad), len(names_off)))
for x in bad[:20]:
    print('  values elsewhere:', x)
c = collections.Counter((a, n) for a, sl, n, r in names_off)
for (bank, n), m in c.most_common(10):
    print('  name differs: bank %r decoded %r x%d, e.g. raw %r' % (bank, n, m, next(r for a, sl, nn, r in names_off if a == bank and nn == n)))
