#!/usr/bin/env python3.14
"""Writes polycombBetaBox's bank "2020" (the 28 presets the inventory's layout gives it: OCTOBER 2020 of PolyComb newlfo6 /
Morph2 / POLYCOMB_2025, SAPIENS_MELODRAMA, 256_2) converted from POLYCOMB_2025 by conv25.py.

    build2020.py [--out FOLDER] [--report FILE.json]

256_2 (POLYCOMB_2025 Bank 3 6) is an instrument snapshot: it stores no Harmony or effect state, so it plays through
whatever the ensemble holds; it takes those of its sibling OCTOBER 2020 4 "256" (the inventory: near of it).
The slots are written by bank.write_bank (sound, map, effects), then the shared modulation's keys (LFO_Version 2) are
added to each slot, as lfobanks.py writes them, and the file is checked with bank.check_bank.
"""
import argparse, json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.dirname(HERE))
import bank, load25, pitch25, conv25

OUT = '/private/tmp/claude-501/s/082639364471/scratchpad/p2025/banks'


def presets():
    P = load25.presets()
    sib = load25._from_presets25()
    s256 = [v for (b, s, n), v in sib.items() if b == 'OCTOBER 2020' and n == '256'][0]
    for p in P:
        if p['name'] == '256_2':
            for k, v in s256.items():
                if k != 'Synth': p['insts'][k] = v
            p['note'] = 'Harmony and effects of OCTOBER 2020 4 "256" (256_2 stores none)'
        p['H'] = pitch25.harmony(p['insts']['Harmony'])
    return P


def build(out=OUT):
    rows, slots, mods = [], [], []
    for p in presets():
        r = conv25.convert(p)
        note = 'POLYCOMB 2025 conversion: %s' % p['source']
        if p.get('note'): note += '; ' + p['note']
        if r['gaps']: note += '. Gaps: ' + '; '.join(r['gaps'])
        slots.append({'name': p['name'], 'importNote': note, 'controls': r['controls']})
        mods.append(r['mod'])
        rows.append(dict(slot=p['slot'], name=p['name'], source=p['source'], notes=r['notes'], gaps=r['gaps'], nv=r['nv']))
    path, problems = bank.write_bank('2020', slots, out)
    b = json.load(open(path))
    for i, m in enumerate(mods):
        b['slots'][i].update(m)
    with open(path, 'w') as f:
        json.dump(b, f, indent=4); f.write('\n')
    return path, problems, bank.check_bank(path), rows


if __name__ == '__main__':
    ap = argparse.ArgumentParser(); ap.add_argument('--out', default=OUT); ap.add_argument('--report')
    a = ap.parse_args()
    path, problems, check, rows = build(a.out)
    print(path, len(rows), 'presets;', 'clamped:', problems, '; check:', check or 'clean')
    if a.report: json.dump(rows, open(a.report, 'w'), indent=1)
