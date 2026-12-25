"""macrofp.py: fingerprint of a primary macro (sorted multiset of module type, label, constant, control range and
internal wiring by type) to tell whether two macros of different files compute the same thing.
    python3.14 macrofp.py TAG:MACRO_ID TAG:MACRO_ID ...   prints the fingerprint hash and size of each, and the diff
    of the first against the others."""
import sys, hashlib, collections, re
import labels


def fp(tag, mid):
    e = labels.annotate(tag)
    kids = collections.defaultdict(list)
    for m in e['modules']: kids[m['parent']].append(m)
    sub = []
    def walk(i):
        for k in kids[i]:
            sub.append(k); walk(k['object_id'])
    walk(mid)
    ids = {m['object_id'] for m in sub} | {mid}
    def tok(m):
        cp = m.get('control_properties') or {}
        return (m['type_name'], m.get('label') if m['type_name'] not in ('Macro', 'Core Cell') else '',
                round(m['constant_value'], 6) if isinstance(m.get('constant_value'), float) else m.get('constant_value'),
                tuple(round(v, 6) if isinstance(v, float) else v for v in (cp.get('range_endpoint_1'), cp.get('range_endpoint_2'), cp.get('step_or_resolution'))))
    byid = {m['object_id']: m for m in sub}
    mods = collections.Counter(tok(m) for m in sub)
    wires = collections.Counter()
    for c in e['conns']:
        s, t = c['source_object_id'], c['target_object_id']
        if s in byid and t in byid:
            wires[(tok(byid[s])[0], c['source_output_index'], tok(byid[t])[0], c['target_input_index'])] += 1
    h = hashlib.sha256(repr((sorted(mods.items(), key=repr), sorted(wires.items(), key=repr))).encode()).hexdigest()[:12]
    return h, mods, wires


if __name__ == '__main__':
    res = []
    for a in sys.argv[1:]:
        t, i = a.split(':'); res.append((a,) + fp(t, int(i)))
    for a, h, m, w in res:
        print(a, h, 'modules', sum(m.values()), 'wires', sum(w.values()))
    a0 = res[0]
    for a, h, m, w in res[1:]:
        print('--', a0[0], 'vs', a, 'modules only first:', dict(a0[2] - m), ' only second:', dict(m - a0[2]))
        print('   wires only first:', sum((a0[3] - w).values()), ' only second:', sum((w - a0[3]).values()))
