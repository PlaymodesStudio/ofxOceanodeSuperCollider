#!/usr/bin/env python3
"""Extract every downloaded, distinct (by sha1) PolyComb ensemble listed in files.json.

    run_extract.py FILES.json OUTDIR [CACHE_MAP.json]

FILES.json: [{path, size, alloc, local, mtime, sha1}] (find_files.py). Files that are online-only placeholders
(local false) are skipped and never read. CACHE_MAP: {sha1: existing decode JSON} to skip decoding.
Writes OUTDIR/x_<sha1[:10]>.json per distinct file. Checks free disk space before each decode."""
import json, os, shutil, subprocess, sys, pathlib
HERE = pathlib.Path(__file__).resolve().parent
files = json.load(open(sys.argv[1]))
outdir = pathlib.Path(sys.argv[2]); outdir.mkdir(parents=True, exist_ok=True)
cmap = json.load(open(sys.argv[3])) if len(sys.argv) > 3 and not sys.argv[3].startswith('--') else {}
seen = set()
for r in sorted(files, key=lambda r: r['size'], reverse='--reverse' in sys.argv):
    if not r['local'] or not r['path'].endswith('.ens') or r['sha1'] in seen:
        continue
    seen.add(r['sha1'])
    out = outdir / ('x_%s.json' % r['sha1'][:10])
    if out.exists():
        continue
    try:                                    # several workers may run at once: one lock file per output
        os.close(os.open(str(out) + '.lock', os.O_CREAT | os.O_EXCL))
    except FileExistsError:
        continue
    free = shutil.disk_usage(str(outdir)).free
    if free < 20e9:
        sys.exit('less than 20 GB free: stop')
    cmd = [sys.executable, str(HERE / 'extract.py'), r['path'], str(out)]
    if r['sha1'] in cmap and os.path.exists(cmap[r['sha1']]):
        cmd += ['--decoded', cmap[r['sha1']]]
    subprocess.run(cmd)
    os.remove(str(out) + '.lock')
