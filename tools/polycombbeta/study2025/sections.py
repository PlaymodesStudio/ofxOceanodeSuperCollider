"""sections.py: POLYCOMB_2025's Synth instrument section by section against PolyComb 10.

Per section (first level under the instrument; under Synth the second): its snapshot controls (panel controls,
Receives, Snap Values), how many have PolyComb 10's snapshot id with the same label and type (and of those, how many
changed range or step), how many carry a PolyComb 10 control's values (copy-pasted, from oldmatch_p10.json), how many
are new; and its Core cells: identical (canonical hash, audio_corecmp) to a PolyComb 10 cell or not.
Writes sections25.json, prints a table and the range / step changes."""
import json, os, collections

HERE = os.path.dirname(os.path.abspath(__file__))


def section(path):
    p = path.split('/')[2:]
    if not p: return '(instrument)'
    if p[0] == 'Synth' and len(p) > 2: return 'Synth/' + p[1]
    return p[0] if len(p) > 1 else '(top level)'


def main():
    C = json.load(open(os.path.join(HERE, 'controls25.json')))['Synth']
    cells = json.load(open(os.path.join(HERE, 'audio_cells.json')))
    out = collections.OrderedDict()
    for r in C:
        s = out.setdefault(section(r['path']), dict(controls=0, receives=0, same_sid=0, same_sid_changed=[], carries=0, new=0,
                                                    new_list=[], cells_same=[], cells_new=[]))
        if r['type'] == 'Receive': s['receives'] += 1; continue
        if r['type'] == 'Snap Value': continue
        s['controls'] += 1
        if r.get('p10_same_sid'):
            s['same_sid'] += 1
            q = r['p10_same_sid']
            if q['range_changed'] or q['step_changed']:
                s['same_sid_changed'].append('%s "%s" sid %d: [%s..%s/%s] -> [%s..%s/%s]' % (
                    r['path'].split('/')[-1], r['label'], r['sid'], q['lo'], q['hi'], q['step'], r['lo'], r['hi'], r['step']))
        elif r.get('carries_p10'):
            s['carries'] += 1
        else:
            s['new'] += 1; s['new_list'].append('%s(%d)' % (r['label'], r['sid']))
    skip = ('Display', 'MDspl', 'MS Area', 'gui', 'mpx', 'iterator', 'trg limit', 'display')
    for c in cells:
        if any(k in c['path'] for k in skip) or not c['path'].startswith('/Instrument/'): continue
        sec = section(c['path'] + '/x')
        if sec not in out: continue
        p10 = [i for t, i in c['same_as'] if t == 'p10']
        (out[sec]['cells_same'] if p10 else out[sec]['cells_new']).append('%s %d%s' % (c['name'] or 'cell', c['id'], (' = p10 %d' % p10[0]) if p10 else ''))
    json.dump(out, open(os.path.join(HERE, 'sections25.json'), 'w'), indent=1)
    print('%-40s %4s %4s %4s %4s %4s | cells same / new' % ('section', 'ctl', 'rcv', 'sid=', 'copy', 'new'))
    for k, s in out.items():
        print('%-40s %4d %4d %4d %4d %4d | %d / %d' % (k[:40], s['controls'], s['receives'], s['same_sid'], s['carries'], s['new'],
                                                    len(s['cells_same']), len(s['cells_new'])))
    print('\nrange / step changes of controls with PolyComb 10 snapshot ids:')
    for k, s in out.items():
        for x in s['same_sid_changed']: print('  %s: %s' % (k, x))


if __name__ == '__main__':
    main()
