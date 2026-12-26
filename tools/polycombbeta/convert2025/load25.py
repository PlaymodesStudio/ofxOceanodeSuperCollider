"""The 28 presets of the planned bank "2020" (tools/polycombbeta/inventory: layout '2020'), read per instrument with the
2025 study's raw reader (study2025/snapraw.py), values by snapshot id in control units (Lists / Switches: entry id;
Receives: the Send's name; faders without a range: {'n': position}).

    presets() -> [dict(slot, name, origin, source, insts={instrument: {sid: value}}, receives_saved={sid: send})]

26 come from ~/Desktop/POLYCOMB_2025.ens (OCTOBER 2020 and Bank 3 "256_2", already decoded in study2025/presets25.json).
JUNGLIST and IRIDISCENCE (2020) are not in the 2025 file: they are read from ~/Documents/ENSEMBLES_REAKTOR/PolyComb_Morph2.ens
(OCTOBER 2020 35 / 37), whose Synth state holds every 2025 record with the same snapshot ids (checked: 373 of 373 records
equal for DESFASES-NOTCH, 371-373 for the others; its effect / Harmony states align with 2025's one place later, after an
extra 2-record instrument), so they are decoded with the 2025 ids and ranges.
"""
import json, os, sys, collections, pickle
HERE = os.path.dirname(os.path.abspath(__file__))
STUDY = os.path.join(os.path.dirname(HERE), 'study2025')
INV = os.path.join(os.path.dirname(HERE), 'inventory', 'inventory.json')
sys.path.insert(0, STUDY)
MORPH2 = os.path.expanduser('~/Documents/ENSEMBLES_REAKTOR/PolyComb_Morph2.ens')
INSTR = {143572: 'Synth', 338398: 'Compressor', 357079: 'delay2', 357822: 'reverb (Metaverb)', 359182: '3-Band EQ',
         360615: 'Vol', 413301: 'Tube 3X', 413373: 'SineShaper', 432691: 'Harmony', 516865: 'Brick 0-51'}
ORDER = [143572, 338398, 357079, 357822, 359182, 360615, 413301, 413373, 432691, 516865]
# the file's own Receive selections, for Receives no snapshot stores (study2025/audio p25_inst.net.txt)
SAVED_RECEIVES = {987: 'PolyLFO2', 1346: 'PolyLFO2', 1355: 'PolyLFO2', 158: 'PolyLFO3', 1344: 'PolyLFO1', 134: 'LFO1',
                  1325: 'PolyLFO1', 1738: 'PolyLFO2', 1979: 'PolyLFO1', 2656: 'PolyLFO2', 2714: 'PolyLFO2', 2718: 'LFO3',
                  1986: 'PolyLFO1', 1998: 'Tremolo', 2430: 'LFO1', 2432: 'LFO2', 2434: 'PolyLFO1', 2436: 'PolyLFO2',
                  2441: 'PolyLFO2', 2632: 'LFO1', 2707: 'LFO1', 2739: 'LFO3', 2533: 'PolyLFO1', 2534: 'PolyLFO2'}


def layout():
    return json.load(open(INV))['layout']['2020']


def _from_presets25():
    P = json.load(open(os.path.join(STUDY, 'presets25.json')))
    by = collections.defaultdict(dict)
    for p in P:
        if p['file'] != 'p25': continue
        if p['bank'] == 'OCTOBER 2020' or (p['bank'] == 'Bank 3' and p['name'] == '256_2'):
            by[(p['bank'], p['slot'], p['name'])][p['instrument']] = {int(k): v for k, v in p['values'].items()}
    return by


def _from_morph2(names, slots):
    """{name: {instrument: {sid: value}}} of OCTOBER 2020 presets of PolyComb_Morph2, decoded with the 2025 tables"""
    import snapraw, extract25
    sends = extract25.send_ids('p25', 143572)
    d = open(MORPH2, 'rb').read()
    banks, conts, entries, sts = snapraw._meta(d)
    groups = [g for g in snapraw._runs(d) if len(g) >= 2]
    out = {}
    for name, want in zip(names, slots):
        runs = []
        for g in groups:
            off = g[0][0]
            ent = [x for x in entries if x[0] < off < x[1]]
            ent = ent[-1] if ent else None
            bank = [b for b in banks if b[0] < off]; bank = bank[-1] if bank else None
            cont = [c for c in conts if c[0] < off and (ent is None or c[0] > ent[0])]
            cont = cont[-1][1] if cont and ent is not None else None
            if bank and bank[1] == 'OCTOBER 2020' and cont == name and ent and bank[2].get(ent[2]) == want:
                runs.append(g)
        # Morph2's states: Synth, (2-record instrument), Compressor .. Brick = 2025's order one place later
        assert len(runs) == 11, (name, len(runs))
        seq = [runs[0]] + runs[2:]
        insts = {}
        for root, g in zip(ORDER, seq):
            st = dict(instrument=root, records=[(r[3], r[1], r[2], r[4]) for r in g])
            vals = snapraw.values('p25', st)
            v = {}
            for sid, x in vals.items():
                if not x['stored'] or x['path'] is None: continue
                val = x['v']
                if x['type'] == 'Receive' and val is not None: val = sends.get(val, val)
                elif isinstance(val, float): val = round(val, 6)
                elif val is None and x['n'] is not None: val = {'n': round(x['n'], 6)}
                v[sid] = val
            insts[INSTR[root]] = v
        out[name] = insts
    return out


def presets():
    lay = layout()
    inv = json.load(open(INV))['presets']
    p25 = _from_presets25()
    cache = os.path.join('/private/tmp/claude-501/s/082639364471/scratchpad/p2025', 'morph2.pkl')
    if os.path.exists(cache): m2 = pickle.load(open(cache, 'rb'))
    else:
        m2 = _from_morph2(['JUNGLIST', 'IRIDISCENCE'], [34, 36]); os.makedirs(os.path.dirname(cache), exist_ok=True)
        pickle.dump(m2, open(cache, 'wb'))
    out = []
    for row in lay:
        pr = inv[row['preset']]
        origin = pr['origin']
        fname, place = origin.split(', ', 1)
        bank, slot = place.rsplit(' ', 1)
        src = {}
        if fname == 'PolyComb_Morph2' or row['name'] in ('JUNGLIST',):
            raw = 'JUNGLIST' if row['name'] == 'JUNGLIST' else 'IRIDISCENCE'
            src = m2[raw]; source = 'PolyComb_Morph2.ens, OCTOBER 2020 %s (decoded with the POLYCOMB_2025 tables)' % ('35' if raw == 'JUNGLIST' else '37')
        else:
            raw_name = list(pr['names'])[0]
            hit = [v for (b, s, n), v in p25.items() if n == raw_name and (b == 'OCTOBER 2020' or n == '256_2')]
            assert len(hit) == 1, (row['name'], raw_name, len(hit))
            src = hit[0]
            k = [(b, s) for (b, s, n) in p25 if n == raw_name][0]
            source = 'POLYCOMB_2025.ens, %s %d' % (k[0], k[1] + 1)
        out.append(dict(slot=row['slot'], name=row['name'], origin=origin, source=source, note=row.get('note', ''), insts=src))
    return out


if __name__ == '__main__':
    for p in presets():
        print(p['slot'], p['name'], '|', p['source'], '|', {k: len(v) for k, v in p['insts'].items()})
