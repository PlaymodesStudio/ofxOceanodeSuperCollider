#!/usr/bin/env python3.14
"""Writes the PolyComb 10 banks SELECTED, Bank 2 and 2018 as polycombBetaBox snapshot banks.

    convert.py [--out <banks folder>] [--policy neutral|file] [--only <bank>] [--report <file.json>]

Every snapshot of those banks is converted by its era (betasnap.convert_full; convert/legacy_presets.json "eras") and
lands in the slot it has in the ensemble's bank, under its own name:
    A  (210: Bank 2, SELECTED 1-82) and B' (46: SELECTED 83-128): the OLD ensemble's values (PolyComb 1.7; for B' PolyComb 6
       read with the 1.7 structure) through conv_legacy17 (voice, modulators, 1.7 pitch law) and conv_fx17 (the 1.7
       effects as the Box's effect keys; its level correction goes into the instrument's Level; the tempo-synced delay
       as Echo Beats for 80 BPM)
    B, C (44 of bank 2018, made with PolyComb 6 / 7): conv_legacy67: the old files' values for what those versions
       had of their own (comb macro, colour, LFO 1 before the saturator, DELTA, RingMod, the Scales&Chords sequencer
       and the old voice index, SubOSC, Volume), today's snapshot for the rest; Compressor / Delay through conv_fx17,
       Micro Space as the Box's reverb
    D  (52 of bank 2018): today's snapshot through conv_pitch, conv_mod, conv_audio, then by the version each preset
       was saved with (conv_legacy67.era_d: PolyComb 8: 29, PolyComb 9 / 10 "quad": 14, today's file: 9)
Each slot's importNote names its source. Default folder: the application's bin/data/nodeSnapshots/PolycombBetaBox/banks.
The report lists per preset the era, the source, what has no counterpart, the controls that took a neutral value (era D
path) and, per bank, any value the bank writer had to clamp.
"""
import argparse, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.dirname(HERE))
import common, bank, betasnap  # noqa: E402
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'pitchdesign'))
import mapbanks  # noqa: E402   (the pitch map: the converters' older pitch controls -> map settings, as the node migrates them)

APP_BANKS = os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/nodeSnapshots/PolycombBetaBox/banks')


def slot_of(index, policy):
    full = betasnap.convert_full(index, policy)
    reader, used = full['reader'], full['used']
    # the effect stages' level correction (their mix laws against 1.7's, make-up that did not fit): see place_gain
    params, fx, short = betasnap.place_gain(full['params'], full['fx'], full['gain_dB'])
    if short:
        full['notes'].append('level: %+.1f dB of the effects\' level correction found no place (Level is at its end)' % short)
    controls, unknown = {}, []
    legacy = {c['sc']: c['key'] for c in bank.legacy_pitch_controls()}
    older = {legacy[sc]: value for sc, value in params.items() if sc in legacy}
    for sc, value in params.items():
        if sc in legacy: continue
        try:
            controls[bank.key_of(sc)] = value
        except Exception:
            unknown.append(sc)      # a converter output the SynthDef (as generated into the node's table) does not have
    for key, value in fx.items():
        controls[bank.key_of(key)] = value      # the Box's effect keys as they are (the On switches are booleans)
    # the converters write the older pitch controls: the pitch map's settings instead (Global Pitch Knob into Transpose)
    controls = mapbanks.migrate_slot(dict(controls, **older))
    s = reader.s
    place = '%s %d' % (s['bank'], (s['slot'] or 0) + 1)
    note = '%s, %s' % (full['source'].split(' (')[0], place)
    if full['era'] == "B'":
        note += ' (1.7 structure)'
    if full['era'] == 'D' and 'saved with' in full['source']:
        note += ' (%s)' % full['source'].split('(')[1].rstrip(')')
    if full['pending']:
        note += ' (pending legacy %s)' % full['pending'].split()[-1]
    return ({'name': s['name'], 'importNote': note, 'controls': controls},
            {'index': index, 'name': s['name'], 'era': full['era'], 'source': full['source'],
             'pending': ('legacy %s' % full['pending'].split()[-1]) if full['pending'] else None,
             'gain_dB': full['gain_dB'], 'gain_unplaced_dB': short,
             'fx_on': [k[:-3] for k in ('Comp_On', 'EQ_On', 'Echo_On', 'Reverb_On') if fx.get(k)],
             'notes': full['notes'], 'neutral': sorted(set(reader.used_neutral)), 'unknown': unknown, 'parts': used})


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', default=APP_BANKS); ap.add_argument('--policy', default='neutral', choices=('neutral', 'file'))
    ap.add_argument('--only'); ap.add_argument('--report')
    a = ap.parse_args()
    snaps = common.snapshots(); report = {}
    os.makedirs(a.out, exist_ok=True)
    for name in common.BANKS:
        if a.only and a.only != name: continue
        slots = [None] * 128; rows = []
        for index, s in enumerate(snaps):
            if s['bank'] != name: continue
            slot, row = slot_of(index, a.policy)
            pos = s['slot'] if s['slot'] is not None else len(rows)
            slots[pos] = slot; rows.append(row)
        while slots and slots[-1] is None: slots.pop()
        path, problems = bank.write_bank(name, slots, a.out)
        report[name] = {'presets': rows, 'problems': problems}
        eras = {}
        for r in rows:
            eras[r['era']] = eras.get(r['era'], 0) + 1
        print('%-9s %3d presets -> %s   eras: %s%s' % (name, len(rows), path, ', '.join('%s %d' % e for e in sorted(eras.items())),
                                                        '   (%d values clamped)' % len(problems) if problems else ''))
        for line in problems:
            print('   clamped:', line)
        pending = [r["name"] for r in rows if r["pending"]]
        if pending: print('   pending legacy 6/7: %d presets' % len(pending))
        unknown = sorted({u for r in rows for u in r['unknown']})
        if unknown: print('   converter outputs without a control in the node table:', unknown)
    if a.report: json.dump(report, open(a.report, 'w'), indent=1)


if __name__ == '__main__':
    main()
