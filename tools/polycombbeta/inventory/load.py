#!/usr/bin/env python3
"""Stage 1 of the inventory: read the compact extracts (extract.py) into one table of snapshots.

    load.py FILES.json XDIR OUT.pkl

A snapshot's values are keyed by its record's SNAPSHOT ID (the extractor's local_module_object_id): Reaktor keeps a
control's snapshot id when an instrument is copied, re-saved or rebuilt, while module ids and paths change (the
2019+ ensembles have new module ids and new macro names; 4osc_sonificator's snapshots decode without paths at all).
Checked: same bank / slot / name pairs agree on 97-99.9 % of their shared snapshot ids (PolyComb 10 vs 1.7, vs 2025,
vs newlfo, vs 4osc_sonificator).
Stored = the record has a value (the extractor's None = "not stored by this snapshot").
"""
import json, glob, os, re, sys, pickle, collections

def strip(p):
    return re.sub(r'#\d+', '', p) if p else p


def align_raw(snaps, raw):
    """{snapshot index: raw UTF-16 name} by byte position: the raw name sits ~36 bytes after container_name_offset."""
    offs = [o for o, n in raw]
    out = {}
    import bisect
    for s in snaps:
        cno = s.get('container_name_offset')
        base = int(cno, 16) if cno else int(s['offset'], 16) - 1200
        k = bisect.bisect_left(offs, base)
        if k < len(offs) and offs[k] - base < 400 and (not s.get('offset') or offs[k] < int(s['offset'], 16)):
            out[s['i']] = raw[k][1]
    return out


def main():
    files = json.load(open(sys.argv[1]))
    copies = collections.defaultdict(list)
    for r in files:
        if r['sha1']:
            copies[r['sha1']].append(r)
    table, fileinfo = [], {}
    for f in sorted(glob.glob(os.path.join(sys.argv[2], 'x_*.json'))):
        if f.endswith('.decode.json') or os.path.exists(f + '.lock'):
            print('still extracting, skipped:', f)
            continue
        d = json.load(open(f))
        m = d['meta']
        if not d.get('snapshots') and 'decode_error' in m:
            print('decode error', m['path'])
        cps = copies.get(m['sha1'], [])
        fid = m['sha1'][:10]
        sids = collections.Counter()
        labels = collections.defaultdict(collections.Counter)
        raw = align_raw(d.get('snapshots', []), d.get('raw_names', []))
        ctls = d.get('controls', {})
        for s in d.get('snapshots', []):
            stored, allsids = {}, []
            for rec in s['params']:
                path, lid, mid, tc, rawv, val, size, tname = rec[:8]
                ilabel = rec[8] if len(rec) > 8 else None
                if lid is None:
                    continue
                sig = None
                if path:
                    labels[lid][strip(path).split('/', 2)[-1] + (' "%s"' % ilabel if ilabel else '')] += 1
                    c = ctls.get(path) or {}
                    rnd = lambda x: None if x is None else round(x, 4)
                    sig = (tname, ilabel, rnd(c.get('lo')), rnd(c.get('hi')), rnd(c.get('step')))
                allsids.append((lid, sig))
                if val is not None and tc in (1, 2) and size == 40:
                    stored[lid] = (rawv, val, tc, path, sig)
            table.append(dict(file=fid, i=s['i'], bank=s['bank'], bank_index=s.get('bank_index'), slot=s['slot'],
                              name=s.get('container_name') or s['name'], dec_name=s['name'], raw_name=raw.get(s['i']),
                              instrument=s.get('instrument'), scope=s.get('scope'), mapping=s.get('mapping'),
                              offset=s.get('offset'), stored=stored, sids=allsids,
                              compound=sum(1 for p in s['params'] if p[3] not in (1, 2) and p[5] is not None)))
        fileinfo[fid] = dict(sha1=m['sha1'], name=os.path.basename(m['path']), size=m['size'],
                             paths=[c['path'] for c in cps] or [m['path']],
                             mtimes=sorted(c['mtime'] for c in cps) or [m['mtime']],
                             instruments=d.get('instruments'), io=d.get('io'), n_controls=len(d.get('controls', {})),
                             macros=sorted(set(strip(x) for x in d.get('macros', []) if x)),
                             controls={p: c for p, c in d.get('controls', {}).items()},
                             labels={k: v.most_common(1)[0][0] for k, v in labels.items()},
                             n_raw=len(d.get('raw_names', [])), n_snap=len(d.get('snapshots', [])),
                             unaligned=[s['i'] for s in d.get('snapshots', []) if s['i'] not in raw],
                             raw_names=d.get('raw_names', []))
        print('%-60s %4d snapshots, %d raw-aligned' % (fileinfo[fid]['name'][:60], fileinfo[fid]['n_snap'], len(raw)))
    pickle.dump(dict(table=table, files=fileinfo), open(sys.argv[3], 'wb'))


if __name__ == '__main__':
    main()
