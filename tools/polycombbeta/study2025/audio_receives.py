"""audio_receives.py [TAG]: every Send and Receive of an ensemble, read from the raw records.

Receive: snapshot id = u32 at offset 210 - 10000; the Send selected when the file was saved and the Sends it may
select are in the record's tail: ... selected-id, 0xffffffff ..., then a count and the list of Send ids.
Send: its own id is the first u32 after its label block (found by matching the ids listed in the Receives).
    receives(tag) -> {receive object id: {sid, label, selected (Send label), selected_id, choices [Send labels], path}}
Writes audio_receives.json (the 2025 synth instrument's routing table) when run."""
import json, os, re, struct, sys
import labels

HERE = os.path.dirname(os.path.abspath(__file__))


def _rec(d, m):
    off = int(m['offset'], 16)
    return d[off:off + m['record_size']]


def sends(tag):
    """{send id: module} per instrument: {instrument object id: {send id: label}}"""
    e = labels.annotate(tag); d = open(labels.ens.ENSEMBLES[tag], 'rb').read()
    rec_lists = {}
    out = {}
    # the id lists of the Receives: count N, then N ids, then N x (2, id, 0)
    for m in e['modules']:
        if m['type_name'] != 'Receive': continue
        seg = _rec(d, m); inst = m['hierarchy_path'].split('/')[1]
        lst = _choices(seg)
        if lst: rec_lists.setdefault(inst, set()).update(lst[1])
    for m in e['modules']:
        if m['type_name'] != 'Send': continue
        seg = _rec(d, m); inst = m['hierarchy_path'].split('/')[1]
        ids = rec_lists.get(inst, set())
        # the Send's own id: u32 right after its label string and one zero word... take the first hit after offset 180
        lab = (m.get('label') or '').encode()
        k = seg.find(struct.pack('<I', len(lab)) + lab, 150) if lab else -1
        own = None
        if k >= 0:
            p = k + 4 + len(lab)
            for q in range(p, min(p + 40, len(seg) - 4)):
                v = struct.unpack_from('<I', seg, q)[0]
                if v in ids: own = v; break
        out.setdefault(inst, {})[own] = m
    return out


def _choices(seg):
    """(selected id, [ids]) from a Receive record."""
    k = seg.find(b'[\x08\x00\x00\x00KOutPort')
    if k < 0: return None
    # walk back: the tail before the port is N x (2, id, 0) ... preceded by N ids preceded by N
    best = None
    for start in range(400, k - 8):
        n = struct.unpack_from('<I', seg, start)[0]
        if not 1 <= n <= 64: continue
        end = start + 4 + 4 * n
        if end + 4 > k: continue
        ids = list(struct.unpack_from('<%dI' % n, seg, start + 4))
        if struct.unpack_from('<I', seg, end)[0] != n: continue
        ok = True
        for j in range(n):
            a, b, c = struct.unpack_from('<III', seg, end + 4 + 12 * j) if end + 16 + 12 * j <= len(seg) else (0, 0, 1)
            if b != ids[j]: ok = False; break
        if ok: best = ids; break
    if best is None: return None
    return (None, best)


def receives(tag):
    e = labels.annotate(tag); d = open(labels.ens.ENSEMBLES[tag], 'rb').read()
    snd = sends(tag)
    out = {}
    for m in e['modules']:
        if m['type_name'] != 'Receive': continue
        seg = _rec(d, m); inst = m['hierarchy_path'].split('/')[1]
        names = {k: v.get('label') for k, v in snd.get(inst, {}).items()}
        ch = _choices(seg)
        sel = None
        # the selected Send: the last u32 that is a Send id before a 0xffffffff word in the first 300 bytes
        for q in range(240, 300):
            if seg[q + 4:q + 8] == b'\xff\xff\xff\xff':
                v = struct.unpack_from('<I', seg, q)[0]
                if v in names or v == 0: sel = v; break
        out[m['object_id']] = dict(sid=struct.unpack_from('<I', seg, 210)[0] - 10000, label=m.get('label'), selected_id=sel,
                                   selected=names.get(sel) if sel else None,
                                   choices=[names.get(x, '?%d' % x) for x in (ch[1] if ch else [])],
                                   choice_ids=ch[1] if ch else [], path=re.sub(r'#\d+', '', m['hierarchy_path']))
    return out


if __name__ == '__main__':
    tag = sys.argv[1] if len(sys.argv) > 1 else 'p25'
    for inst, s in sends(tag).items():
        print(inst, {k: v.get('label') for k, v in s.items()})
    for rid, r in receives(tag).items():
        print(rid, r['sid'], repr(r['label']), 'selected', r['selected_id'], r['selected'], '| choices', len(r['choices']), r['path'][-60:])
