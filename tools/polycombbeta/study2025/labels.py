"""Panel labels, port names and List entries read from the raw .ens records (the extractor's JSON has no Fader labels).

    annotate(tag) -> the ens.load(tag) dict; every module gets 'label', 'ports_in', 'ports_out', and Lists 'entries'
                     [(label, value, id)], Switches 'entries' = the names of their inputs (id = position, 1-based).
    dump(tag)     -> a text tree: path, type, label, snapshot id, range / step, the file's saved value
"""
import os, pickle, struct, sys
import ens

SKIP = {'KSModul', 'KInPort', 'KOutPort', '[', ']', '][', '[]'}
CONTROLS = ('Fader', 'Knob', 'Button', 'List', 'Switch', 'XY', 'Text', 'Multi Text', 'Lamp', 'Meter', 'Receive', 'Send',
            'IC Send', 'IC Receive', 'Snap Value', 'Snap Value Array', 'Mouse Area', 'Multi Display', 'Poly Display')


def lps(seg):
    out, i, n = [], 0, len(seg)
    while i < n - 4:
        L = struct.unpack_from('<I', seg, i)[0]
        if 1 <= L <= 300 and i + 4 + L <= n and all(32 <= c < 127 for c in seg[i + 4:i + 4 + L]):
            out.append((i, seg[i + 4:i + 4 + L].decode())); i += 4 + L
        else:
            i += 1
    return out


def list_entries(seg):
    """A List's entries: ']' 1 3 count, then count x (string, float32 value, u32 id)."""
    k = seg.find(b']\x01\x00\x00\x00\x03\x00\x00\x00')
    while k >= 0:
        try:
            i = k + 9; n = struct.unpack_from('<I', seg, i)[0]; i += 4; out = []
            if 0 < n < 500:
                for _ in range(n):
                    L = struct.unpack_from('<I', seg, i)[0]; i += 4
                    if L > 200: raise ValueError
                    s = seg[i:i + L].decode('latin1'); i += L
                    v, ident = struct.unpack_from('<fI', seg, i); i += 8
                    out.append((s, round(v, 6), ident))
                return out
        except (struct.error, ValueError):
            pass
        k = seg.find(b']\x01\x00\x00\x00\x03\x00\x00\x00', k + 1)
    return None


def annotate(tag, rebuild=False):
    pk = os.path.join(ens.SCRATCH, 'cache', tag + '.lab.pkl')
    if os.path.exists(pk) and not rebuild:
        return pickle.load(open(pk, 'rb'))
    e = ens.load(tag)
    d = open(ens.ENSEMBLES[tag], 'rb').read()
    mods = sorted(e['modules'], key=lambda m: int(m['offset'], 16))
    offs = [int(m['offset'], 16) for m in mods]
    for k, m in enumerate(mods):
        seg = d[offs[k]:offs[k + 1] if k + 1 < len(offs) else offs[k] + 6000]
        m['record_size'] = len(seg)
        ss = lps(seg)
        marks = [(o, s) for o, s in ss if s in ('KInPort', 'KOutPort')]
        first = marks[0][0] if marks else len(seg)
        t = m['type_name']
        names = [(o, s) for o, s in ss if s not in SKIP]
        pin, pout = [], []
        for o, kind in marks:
            nm = [s for oo, s in names if o + 30 <= oo <= o + 48]
            (pin if kind == 'KInPort' else pout).append(nm[0] if nm else '')
        m['ports_in'], m['ports_out'] = pin, pout
        head = [(o, s) for o, s in names if o < first]
        label = None
        if t in ('Macro', 'Stacked Macro', 'Instrument', 'Core Cell'):
            label = m.get('name')
        elif t in ('In', 'Out', 'Constant'):
            c = [s for o, s in head if 160 <= o <= 180]
            label = c[0] if c else None
        elif t in ('Send', 'IC Send'):
            c = [s for o, s in head if 190 <= o <= 210 and len(s) > 1] or [s for o, s in head if o >= 190]
            label = c[0] if c else None
        else:
            c = [s for o, s in head if o >= 400] or [s for o, s in head if o >= 300 and len(s) > 1]
            label = c[0] if c else None
        m['label'] = m.get('instance_label') or label
        m['strings'] = [s for o, s in head if o >= 150 and len(s) > 1][:12]
        if t == 'List':
            m['entries'] = list_entries(seg)
        elif t == 'Switch':
            m['entries'] = [(nm, i, i + 1) for i, nm in enumerate(pin)]
    os.makedirs(os.path.dirname(pk), exist_ok=True)
    pickle.dump(e, open(pk, 'wb'), protocol=4)
    return e


def fmt(v):
    return ('%.6g' % v) if isinstance(v, float) else str(v)


def describe(m):
    cp = m.get('control_properties') or {}
    bits = [m['type_name']]
    if m.get('label'): bits.append('"%s"' % m['label'])
    if 'snapshot_control_id' in m: bits.append('sid=%s' % m['snapshot_control_id'])
    if cp: bits.append('[%s .. %s step %s]' % (fmt(cp.get('range_endpoint_1')), fmt(cp.get('range_endpoint_2')), fmt(cp.get('step_or_resolution'))))
    if 'saved_control_value' in m: bits.append('= %s' % fmt(m['saved_control_value']))
    elif 'saved_control_raw_u32' in m: bits.append('raw=%s' % m['saved_control_raw_u32'])
    if 'constant_value' in m: bits.append('const %s' % fmt(m['constant_value']))
    if m.get('entries'): bits.append('{%s}' % ', '.join('%s:%s' % (x[2], x[0]) for x in m['entries']))
    if m['type_name'] in ('Macro', 'Stacked Macro', 'Core Cell') and (m.get('ports_in') or m.get('ports_out')):
        bits.append('in(%s) out(%s)' % (','.join(m['ports_in']), ','.join(m['ports_out'])))
    return ' '.join(bits)


def dump(tag, out=sys.stdout, under=None, maxdepth=99):
    e = annotate(tag)
    for m in e['modules']:
        p = m['hierarchy_path']
        if under and not p.startswith(under): continue
        dep = p.count('/') - 1
        if dep > maxdepth: continue
        out.write('%s%s  %s\n' % ('  ' * dep, p.rsplit('/', 1)[1], describe(m)))


if __name__ == '__main__':
    for t in sys.argv[1:]:
        annotate(t, rebuild=True)
        with open(os.path.join(ens.SCRATCH, t + '.tree.txt'), 'w') as f:
            dump(t, f)
        print(t, 'done')
