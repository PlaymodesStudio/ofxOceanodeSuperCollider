"""oct_names_elsewhere.py: in which other PolyComb ensembles on this disk do the 35 OCTOBER 2020 preset names (and the
bank name) appear? Names of ensemble snapshots are stored as UTF-16 (DSIN containers), so a plain text search misses
them. Name presence only: whether the values are the same is the inventory's job (tools/polycombbeta/inventory).
Writes oct_names_elsewhere.json."""
import json, os, re, sys
import snapraw

HERE = os.path.dirname(os.path.abspath(__file__))
FILES = [l.strip() for l in open(sys.argv[1])] if len(sys.argv) > 1 else []


def main():
    names = [s['container'] for s in snapraw.states('p25') if s['bank'] == 'OCTOBER 2020' and s['instrument'] == 143572]
    out = {}
    for f in FILES:
        if not os.path.exists(f) or 'POLYCOMB_2025' in f: continue
        d = open(f, 'rb').read()
        if 'OCTOBER 2020'.encode('utf-16le') not in d: continue
        # a DSIN container name is u32 length (characters) + UTF-16LE text: match whole names only
        hit = [n for n in names if (len(n).to_bytes(4, 'little') + n.encode('utf-16le')) in d]
        out[f] = dict(mtime=os.path.getmtime(f), present=hit, missing=[n for n in names if n not in hit])
    json.dump(dict(names=names, files=out), open(os.path.join(HERE, 'oct_names_elsewhere.json'), 'w'), indent=1)
    import time
    for f, x in sorted(out.items(), key=lambda kv: kv[1]['mtime']):
        print('%s %-60s %2d/35 missing: %s' % (time.strftime('%Y-%m-%d', time.localtime(x['mtime'])), f[-60:], len(x['present']), ', '.join(x['missing'])))


if __name__ == '__main__':
    main()
