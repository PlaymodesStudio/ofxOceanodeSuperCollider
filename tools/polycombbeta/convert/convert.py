#!/usr/bin/env python3.14
"""Writes polycombBetaBox's preset banks Selected, Classic and 2018 (the layout the user approved on 2026-12-25:
tools/polycombbeta/inventory/REPORT.md section 9; BANKS.md).

    convert.py [--out <banks folder>] [--policy neutral|file] [--only <bank>] [--report <file.json>]

Selected = the PolyComb 10 bank SELECTED, Classic = its Bank 2, 2018 = its 2018 (slots 1-96) and, in slots 97-111, the
presets added from other ensemble files (added_presets.json, built by extract_added.py). The slots of SELECTED / Bank 2
that hold a preset another slot already has are left empty (REMOVED: the inventory's table T6; the first occurrence
stays), every other slot keeps its number. Every snapshot is converted by its era (betasnap.convert_snapshot;
convert/legacy_presets.json "eras") under its own name (an added preset under the name the inventory gave it):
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
    added (2018 97-111): by the version that made each one, through the same paths: B' (5, PolyComb 6 Bank 1 / 3 read
       with the 1.7 structure), B (1, PolyComb 6), C (1, PolyComb 7), D (8, PolyComb_16osc_sonificator: its own
       snapshot, "pc16": the oscillator's slots advance, 16 voices, its DELTA / SubOSC / Compressor / Delay / Micro
       Space / Volume through conv_legacy67.older_modules)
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
# (bank file, PolyComb 10 bank, slots left empty (1-based): the same preset as an earlier slot, inventory table T6)
LAYOUT = (('Selected', 'SELECTED', (57,)),                                # horney = Selected 19
          ('Classic', 'Bank 2', (6, 14, 72, 80, 109, 118, 123, 128)),     # = Selected 50, 45, 39, 42, 31, 41, 29, 7
          ('2018', '2018', ()))


def slot_of(index, policy):
    return slot_from(betasnap.convert_full(index, policy), index)


def slot_from(full, index, name=None, place=None):
    """A converted preset (betasnap.convert_full / convert_snapshot) as a bank slot and its report row. name / place:
    the slot's name and the source's bank and slot (default: the snapshot's own)."""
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
    name = name or s['name']
    place = place or '%s %d' % (s['bank'], (s['slot'] or 0) + 1)
    note = '%s, %s' % (full['source'].split(' (')[0], place)
    if full['era'] == "B'":
        note += ' (1.7 structure)'
    if full['era'] == 'D' and 'saved with' in full['source']:
        note += ' (%s)' % full['source'].split('(')[1].rstrip(')')
    if full['pending']:
        note += ' (pending legacy %s)' % full['pending'].split()[-1]
    return ({'name': name, 'importNote': note, 'controls': controls},
            {'index': index, 'name': name, 'era': full['era'], 'source': full['source'],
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
    added, readers = common.added(), common.added_snapshots()
    os.makedirs(a.out, exist_ok=True)
    for name, source_bank, removed in LAYOUT:
        if a.only and a.only != name: continue
        slots = [None] * 128; rows = []
        for index, s in enumerate(snaps):
            if s['bank'] != source_bank: continue
            pos = s['slot'] if s['slot'] is not None else len(rows)
            if pos + 1 in removed: continue
            slot, row = slot_of(index, a.policy)
            slots[pos] = slot; rows.append(row)
        for key, lay in (added.get('layout') or {}).items():
            if key.split('/')[0] != source_bank: continue
            pos = int(key.split('/')[1])
            if slots[pos] is not None:
                raise ValueError('added preset %s: slot %d of %s is taken' % (key, pos + 1, name))
            full = betasnap.convert_snapshot(readers[key], a.policy)
            slot, row = slot_from(full, key, lay['name'], '%s %d' % (lay['bank'], lay['slot']))
            row['added'] = lay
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
