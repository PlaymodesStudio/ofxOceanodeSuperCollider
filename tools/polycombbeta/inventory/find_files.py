#!/usr/bin/env python3
"""List the candidate ensembles: size, allocated bytes, local or online-only placeholder, date, sha1 (local only).

    find_files.py PATHS.txt OUT.json

PATHS.txt: one path per line (from `mdfind -name polycomb`, `find <Drive>/PROJECTES -iname '*.ens'`, relatives).
A file counts as local when its allocated blocks cover >= 90 % of its size (Google Drive / Dropbox placeholders
allocate 0); placeholders are never opened, so nothing is downloaded."""
import hashlib, json, os, sys, time

out = []
for p in [l.rstrip('\n') for l in open(sys.argv[1]) if l.strip()]:
    if not os.path.exists(p):
        continue
    st = os.stat(p)
    alloc = st.st_blocks * 512
    local = alloc >= st.st_size * 0.9
    h = None
    if local and p.endswith(('.ens', '.ssf')):
        hs = hashlib.sha1()
        with open(p, 'rb') as f:
            for chunk in iter(lambda: f.read(1 << 24), b''):
                hs.update(chunk)
        h = hs.hexdigest()
    out.append(dict(path=p, size=st.st_size, alloc=alloc, local=local,
                    mtime=time.strftime('%Y-%m-%d %H:%M', time.localtime(st.st_mtime)), sha1=h))
json.dump(out, open(sys.argv[2], 'w'), indent=1)
for r in out:
    print(r['size'], 'local' if r['local'] else 'PLACEHOLDER', r['mtime'], (r['sha1'] or '-')[:10],
          r['path'].replace(os.path.expanduser('~/'), '~/'))
