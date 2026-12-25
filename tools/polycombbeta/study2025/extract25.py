"""extract25.py: compact extracts of POLYCOMB_2025 (and _8ch) for the study, read with snapraw.py (not the extractor's
snapshot mapping, which is wrong for this multi-instrument file: see snapraw.py).

Writes, next to this script:
  controls25.json   every snapshot-stored control of every instrument: snapshot id, module id, path, label, type,
                    range / step, entries (label, value, id), the file's saved value; for the Synth instrument also the
                    PolyComb 10 control with the same snapshot id (if label and type agree) and, from oldmatch_p10.json,
                    the PolyComb 10 control whose values it carries in the old banks (copy-pasted controls)
  sends25.json      the Send each Receive id stands for (Receives store their chosen Send per snapshot)
  presets25.json    every snapshot of both files: bank, slot, name, inner name, instrument, stored / empty counts and
                    {sid: value} (control units; List / Switch: entry id; Receive: Send name)
Run: python3.14 extract25.py"""
import json, os, re, struct, collections
import ens, labels, snapraw

HERE = os.path.dirname(os.path.abspath(__file__))
SYNTH, HARMONY = 143572, 432691
INSTR_NAMES = {143572: 'Synth', 338398: 'Compressor', 357079: 'delay2', 357822: 'reverb (Metaverb)', 359182: '3-Band EQ',
               360615: 'Vol', 413301: 'Tube 3X', 413373: 'SineShaper', 432691: 'Harmony', 516865: 'Brick 0-51'}


def clean(p):
    return re.sub(r'#\d+', '', p or '')


def send_ids(tag, inst):
    """Receive records list the instrument's Sends by a numeric id (13 ids in the Synth: 191 .. 241). Ids are given
    in creation order, as object ids are, so the k-th smallest id is the Send with the k-th smallest object id.
    Checked on the receives that can only take one source (nvoices, chsize, root)."""
    e = labels.annotate(tag); d = open(ens.ENSEMBLES[tag], 'rb').read()
    sends = sorted(m['object_id'] for m in e['modules'] if m['type_name'] == 'Send' and
                   m['hierarchy_path'].startswith('/Instrument#%d' % inst))
    ids = None
    for m in e['modules']:
        if m['type_name'] != 'Receive' or not m['hierarchy_path'].startswith('/Instrument#%d' % inst): continue
        o = int(m['offset'], 16); seg = d[o:o + m['record_size']]
        k = seg.find(b']\x03\x00\x00\x00\x01\x00\x00\x00\x03\x00\x00\x00')
        if k < 0: continue
        n = struct.unpack_from('<I', seg, k + 17)[0]
        cand = list(struct.unpack_from('<%dI' % n, seg, k + 21)) if 0 < n < 64 else None
        if cand and len(cand) == len(sends):
            ids = cand; break
    if not ids: return {}
    return {i: e['byid'][s].get('label') for i, s in zip(sorted(ids), sends)}


def controls(tag='p25'):
    sm = snapraw.sidmap(tag)
    p10 = snapraw.sidmap('p10').get(5, {})
    om = {}
    pth = os.path.join(HERE, 'oldmatch_p10.json')
    if os.path.exists(pth):
        for r in json.load(open(pth))['rows']:
            if r['compared'] >= 30 and r['equal_raw'] >= 0.95 * r['compared']:
                om[r['sid']] = dict(p10_sid=r['best_ref_sid'], p10_path=r['best_ref_path'], p10_label=r['best_ref_label'],
                                    equal_raw=r['equal_raw'], equal_value=r['equal_value'], compared=r['compared'])
    out = {}
    for inst, ss in sm.items():
        rows = []
        for sid, m in sorted(ss.items()):
            cp = m.get('control_properties') or {}
            r = dict(sid=sid, id=m['object_id'], path=clean(m['hierarchy_path']), label=m.get('label'), type=m['type_name'],
                     lo=cp.get('range_endpoint_1'), hi=cp.get('range_endpoint_2'), step=cp.get('step_or_resolution'),
                     saved=m.get('saved_control_value'),
                     entries=[list(x) for x in m['entries']] if m.get('entries') else None)
            if inst == SYNTH:
                q = p10.get(sid)
                if q is not None and q.get('label') == m.get('label') and q['type_name'] == m['type_name']:
                    qp = q.get('control_properties') or {}
                    r['p10_same_sid'] = dict(path=clean(q['hierarchy_path']), lo=qp.get('range_endpoint_1'),
                                             hi=qp.get('range_endpoint_2'), step=qp.get('step_or_resolution'),
                                             range_changed=(qp.get('range_endpoint_1'), qp.get('range_endpoint_2')) != (r['lo'], r['hi']),
                                             step_changed=qp.get('step_or_resolution') != r['step'])
                if sid in om: r['carries_p10'] = om[sid]
            rows.append(r)
        out[INSTR_NAMES.get(inst, str(inst))] = rows
    return out


def preset_rows(tag, sends):
    out = []
    for s in snapraw.states(tag):
        vals = snapraw.values(tag, s)
        v = {}
        for sid, x in vals.items():
            if not x['stored']: continue
            val = x['v']
            if x['type'] == 'Receive' and val is not None:
                val = sends.get(val, val)
            elif isinstance(val, float):
                val = round(val, 6)
            elif val is None and x['n'] is not None:
                val = {'n': round(x['n'], 6)}      # a fader without a range in the file: its 0..1 position
            v[str(sid)] = val
        out.append(dict(file=tag, bank=s['bank'], slot=s['bank_slot'], name=s['container'] or s['inner'], inner=s['inner'],
                        instrument=INSTR_NAMES.get(s['instrument'], s['instrument']), scope=s['scope'],
                        records=len(s['records']), stored=len(v), values=v))
    return out


def main():
    sends = send_ids('p25', SYNTH)
    # check: the one-source receives must read their own Send in every OCTOBER 2020 preset
    sm = snapraw.sidmap('p25')[SYNTH]
    check = collections.Counter()
    for s in snapraw.states('p25'):
        if s['instrument'] != SYNTH: continue
        for rec in s['records']:
            m = sm.get(rec[0])
            if m and m['type_name'] == 'Receive' and m.get('label') in ('nvoices', 'chsize', 'root') and rec[1] == 40:
                check[(m['label'], sends.get(rec[3]))] += 1
    json.dump(dict(_doc=send_ids.__doc__, synth={str(k): v for k, v in sends.items()},
                   check={'%s <- %s' % k: n for k, n in check.items()}), open(os.path.join(HERE, 'sends25.json'), 'w'), indent=1)
    print('sends', sends); print('check', dict(check))
    c = controls('p25')
    json.dump(c, open(os.path.join(HERE, 'controls25.json'), 'w'), indent=0)
    print('controls', {k: len(v) for k, v in c.items()})
    rows = preset_rows('p25', sends) + preset_rows('p25_8ch', sends)
    json.dump(rows, open(os.path.join(HERE, 'presets25.json'), 'w'), separators=(',', ':'))
    print('preset states', len(rows))


if __name__ == '__main__':
    main()
