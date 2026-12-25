"""audio_cells.py: every Core cell of the 2025 file with its canonical hash (audio_corecmp) and the cells of the
older ensembles that compute the same thing. Writes audio_cells.json."""
import json, os, re, collections
import ens, audio_corecmp as ac

HERE = os.path.dirname(os.path.abspath(__file__))
OTHERS = ('p10', 'p9', 'p8', 'p7', 'p6', 'p17')


def rows(tag):
    out = []
    for c in ens.load(tag)['cells']:
        s = (c.get('core_document') or {}).get('structure')
        if not s: continue
        out.append(dict(id=c['object_id'], path=re.sub(r'#\d+', '', c['hierarchy_path']), name=(s.get('properties') or {}).get('name'),
                        modules=ac.count(s), strict=ac.h(ac.canon(s)), loose=ac.h(ac.loose_canon(s))))
    return out


def main():
    idx = collections.defaultdict(list)
    for t in OTHERS + ('p25_8ch',):
        for r in rows(t): idx[r['strict']].append((t, r['id'], r['path']))
    table = rows('p25')
    for r in table:
        r['same_as'] = [(t, i) for t, i, p in idx.get(r['strict'], [])]
    json.dump(table, open(os.path.join(HERE, 'audio_cells.json'), 'w'), indent=1)
    for r in table:
        if any(x in r['path'] for x in ('Display', 'MDspl', 'MS Area', 'gui', 'mpx', 'iterator', 'trg limit')): continue
        tw = collections.OrderedDict()
        for t, i in r['same_as']: tw.setdefault(t, []).append(i)
        print('%6d %-78s %-16s %5d %s  %s' % (r['id'], r['path'][-78:], (r['name'] or '')[:16], r['modules'], r['strict'], ' '.join('%s:%s' % (t, '/'.join(map(str, v[:3]))) for t, v in tw.items()) or '(none)'))


if __name__ == '__main__':
    main()
