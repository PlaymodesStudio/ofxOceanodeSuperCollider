#!/bin/sh
# The whole inventory, in order (python3.14 + numpy). Reads the .ens files, never writes them.
#   run_all.sh PATHS.txt WORKDIR
# PATHS.txt: candidate files, one per line (mdfind -name polycomb, find <Drive>/PROJECTES -iname '*.ens', relatives).
# Each decode is hundreds of MB and deleted at once (extract.py); about 25 min for the 58 files, ~1 GB in WORKDIR.
# The decoder hangs on "PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27).ens":
# kill that ReaktorPatchExtractor process after a few minutes; extract.py then writes an empty extract and the raw
# reader still reads every state of it.
set -e
H=$(cd "$(dirname "$0")" && pwd)
W=$2
mkdir -p "$W/x" "$W/raw" "$W/out"
python3.14 "$H/find_files.py" "$1" "$W/files.json"
python3.14 "$H/run_extract.py" "$W/files.json" "$W/x"                 # compact extract per distinct file
python3.14 - "$W" "$H" <<'EOF'
import json, os, subprocess, sys
W, H = sys.argv[1], sys.argv[2]
stub = os.path.join(W, 'raw', 'x_ssf_stub.json')
json.dump({'meta': {}, 'snapshots': []}, open(stub, 'w'))
seen = set()
for r in json.load(open(os.path.join(W, 'files.json'))):
    if not r['local'] or not r['sha1'] or r['sha1'] in seen:
        continue
    seen.add(r['sha1'])
    x = os.path.join(W, 'x', 'x_%s.json' % r['sha1'][:10])
    if r['path'].endswith('.ssf'):
        x = stub
    if os.path.exists(x):
        subprocess.run([sys.executable, os.path.join(H, 'raw.py'), r['path'], x,
                        os.path.join(W, 'raw', 'raw_%s.pkl' % r['sha1'][:10])], check=True)
EOF
python3.14 "$H/voices.py" "$W/files.json" "$W/x" "$W/voices.json"
python3.14 "$H/load2.py" "$W/files.json" "$W/x" "$W/raw" "$W/table.pkl"
python3.14 "$H/analyze2.py" "$W/table.pkl" "$W/an.pkl"
python3.14 "$H/families.py" "$W/an.pkl" "$W/voices.json" "$W/fam.pkl"
python3.14 "$H/report.py" "$W/an.pkl" "$W/fam.pkl" "$W/files.json" "$H/../convert/legacy_presets.json" "$W/out"
