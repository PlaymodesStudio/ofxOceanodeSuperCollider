"""ctltree.py TAG [path prefix]: the macros and panel controls of an ensemble (no primitive modules), with snapshot
ids, ranges, steps, saved values and list entries; for 2025 controls whose snapshot id also exists in PolyComb 10,
the PolyComb 10 control is shown after '<='."""
import sys, re
import labels

def main(tag, under=None, ref='p10'):
    e = labels.annotate(tag)
    refc = {}
    if ref and ref != tag:
        for m in labels.annotate(ref)['modules']:
            if 'snapshot_control_id' in m: refc[m['snapshot_control_id']] = m
    main_inst = None
    for m in e['modules']:
        p = m['hierarchy_path']
        if under and not p.startswith(under): continue
        dep = p.count('/') - 1
        t = m['type_name']
        if t in ('Macro', 'Stacked Macro', 'Instrument', 'Core Cell'):
            extra = ''
            if t == 'Core Cell':
                c = [c for c in e['cells'] if c['object_id'] == m['object_id']]
                extra = ' sha=' + c[0]['sha256'][:12] if c else ''
            print('%s%s  %s%s' % ('  ' * dep, p.rsplit('/', 1)[1], labels.describe(m), extra))
        elif 'snapshot_control_id' in m or t in ('Send', 'Receive', 'IC Send', 'IC Receive'):
            line = '%s%s  %s' % ('  ' * dep, p.rsplit('/', 1)[1], labels.describe(m))
            r = refc.get(m.get('snapshot_control_id'))
            if r is not None and p.startswith('/Instrument#143572'):
                cp = r.get('control_properties') or {}
                line += '   <= %s "%s" [%s .. %s step %s]' % (re.sub(r'#\d+', '', r['hierarchy_path'].split('/', 2)[2]), r.get('label'),
                                                             labels.fmt(cp.get('range_endpoint_1')), labels.fmt(cp.get('range_endpoint_2')), labels.fmt(cp.get('step_or_resolution')))
            print(line)

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
