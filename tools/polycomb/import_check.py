#!/usr/bin/env python3
"""The importer's numbers, checked and shown.

    import_check.py --ens17 PolyComb_1.7.ens --ens10 PolyComb_10_..._cristalls.ens [--state FILE.vstpreset ...]
                    [--show "SELECTED/0,2018/60"] [--decode-cache DIR]

1. What the ensemble plays: the importer and the PolycombBetaBox converter must agree.
     a. the 1.7 file as read here (ensemble_played.Ensemble.values17 / tables17) against legacy_presets.json, the
        values the PolycombBetaBox converter was verified with (another reading of the same file);
     b. every preset of today's file (SELECTED, Bank 2, 2018) played by its era here against the installed
        polycombBetaBox banks, control by control (Level / Output Gain aside: those banks hold the effect stages'
        level correction there).
2. For a sample of presets of each version (and the live states given): what the snapshot stores, what the
   ensemble plays (fader quantisation, neutral values), and the PolyCombBox controls written for it.
"""
import argparse
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ensemble_played as ep      # noqa: E402  (puts the PolycombBetaBox converter on the path)
import box_map                    # noqa: E402
import import_ensemble            # noqa: E402
import bank                       # noqa: E402
import conv_legacy17              # noqa: E402
import quant                      # noqa: E402

BETA_BANKS = pathlib.Path.home() / 'Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/nodeSnapshots/PolycombBetaBox/banks'
# what to show: (label, played key, PolyCombBox controls it lands in)
SHOW = [
    ('source', 'oscwave', ('Saw', 'Pulse', 'Tri', 'Sine', 'White', 'Dust', 'Impulse', 'FM_On')),
    ('PWm', 'oscpw', ('Pulse_Width',)),
    ('FM depth Hz', 'fmamp', ('FM_Amount', 'FM_Ratio')),
    ('PRE-CUT pitch', 'precut', ('Cutoff', 'Filter_Type')), ('PRE-CUT res', 'preres', ('Resonance',)),
    ('POST-CUT 0..1', 'cut', ('Post_Cutoff', 'Post_Type')), ('POST-CUT res', 'postres', ('Post_Resonance',)),
    ('resonator', 'combtype', ('Resonator_Model', 'Comb_Damp')), ('Feed', 'combfb', ('Comb_Feedback',)),
    ('Comb2 loop gain', 'combgain', ()), ('Color', 'color', ('Comb_Color',)), ('Mix', 'combmix', ('Comb_Mix',)),
    ('Sat Lvl dB', 'combsat', ('Comb_Sat_Level',)),
    ('Level', 'level', ('Osc_Amp', 'EQ_High', 'EQ_Low', 'Comp_Makeup')), ('Amp curve', 'ampcurve', ('Amp_Attack_Curve',)),
    ('attack s', 'attack', ('Amp_Attack',)), ('decay tc s', 'decay', ('Amp_Decay',)), ('sustain', 'sustain', ('Amp_Sustain',)),
    ('release tc s', 'release', ('Amp_Release',)),
    ('voices', 'voices', ()), ('Stereo', 'stereo', ('Placement', 'Speaker_Layout')),
    ('osc Tonal Mode', 'oscmode', ('Pitch_External', 'Osc_Map_Mode', 'Osc_Map_Interval', 'Osc_Map_Transpose')), ('osc step', 'oscstep', ()),
    ('osc trans', 'osctrans', ()), ('osc scale row', 'oscscale', ()), ('osc Rndm', 'oscrand', ('Osc_Map_Index_Random',)),
    ('reso Tonal Mode', 'combmode', ('Comb_Map_On', 'Comb_Mode', 'Comb_Map_Mode', 'Comb_Map_Interval', 'Comb_Map_Transpose')),
    ('reso step', 'combstep', ()), ('reso trans', 'combtrans', ()),
    ('osc det st', 'oscdet', ('Detune',)), ('reso det st', 'combdet', ('Comb_Detune',)),
    ('Global Pitch', 'gpitch', ()), ('Vib A', 'viba', ('Vib_Amount', 'Vib_Rate')),
    ('LFO 1 beats', 'lfo1beats', ('LFO1_Beats', 'LFO1_Model')), ('LFO 1 spread', 'lfo1spread', ('LFO1_Spread', 'LFO1_Phase')),
    ('LFO 1 smooth s', 'lfo1smooth', ('LFO1_Smooth',)), ('LFO 1 exp', 'lfo1exp', ('LFO1_Pow',)),
    ('LFO 2 beats', 'lfo2beats', ('LFO2_Beats', 'LFO2_Model')), ('LFO 2 spread', 'lfo2spread', ('LFO2_Spread',)),
    ('LFO 2 > osc pitch', 'osclfo2', ()), ('LFO 2 > POST-CUT', 'postmod2', ()),
    ('MONO 1 dest / amt', 'mono1dest', ('LFO3_Beats',)), ('MONO 1 amount', 'mono1amt', ()),
]


def short(x):
    if isinstance(x, list):
        if len(x) > 4 and max(x) - min(x) < 1e-9:
            return '%g (x%d)' % (round(x[0], 4), len(x))
        return '[' + ', '.join('%g' % round(v, 3) for v in x[:4]) + (' ...]' if len(x) > 4 else ']')
    if isinstance(x, bool):
        return str(x)
    return '%g' % round(x, 4) if isinstance(x, (int, float)) else str(x)


def quantised(ens, preset):
    """[(path, stored, played)] of the faders Reaktor's quantisation moves, for what the snapshot stores."""
    out = []
    for path, x in (preset.get('stored') or {}).items():
        if x is None or isinstance(x, str):
            continue
        if ens.structure == '1.7' or preset['era'] in ('A', "B'"):
            props = conv_legacy17.table().get(path)
            y = conv_legacy17.quantize(props, float(x)) if props else x
        else:
            props = quant.table().get(path)
            if not props or props['hi'] == props['lo']:
                continue
            y = quant.quantize(props, min(1.0, max(0.0, (x - props['lo']) / (props['hi'] - props['lo']))))
        if abs(y - x) > 1e-4 * max(1.0, abs(x)):
            out.append((path, x, y))
    return out


def show(ens, preset, schema, args):
    slot, rep = box_map.to_box(preset, schema, channels=args.channels, resonator_model=args.resonator_model)
    c, P = slot['controls'], preset['params']
    place = '%s/%s' % (preset['bank'], preset['slot']) if preset.get('bank') is not None else 'live state'
    print('\n== %s "%s"  era %s, %s' % (place, preset['name'], preset['era'], preset['source']))
    q = quantised(ens, preset)
    print('   fader quantisation moves %d of the stored values%s' % (len(q), ': ' + '; '.join('%s %s -> %s' % (p.rsplit('/', 1)[-1], short(a), short(b)) for p, a, b in sorted(q, key=lambda t: -abs(t[2] - t[1]) / max(1e-9, abs(t[1])))[:5]) if q else ''))
    print('   neutral values (not stored by the snapshot): %d%s' % (len(preset.get('neutral', [])), ': ' + ', '.join(p.rsplit('/', 1)[-1] for p in preset['neutral'][:6]) + (' ...' if len(preset['neutral']) > 6 else '') if preset.get('neutral') else ''))
    print('   %-20s %-12s  %s' % ('the ensemble', 'plays', 'PolyCombBox'))
    for label, key, boxes in SHOW:
        if key not in P:
            continue
        print('   %-20s %-12s  %s' % (label, short(P[key]), '   '.join('%s %s' % (k, short(c[k])) for k in boxes if k in c)))
    routes = [(i // 14, i % 14, x) for i, x in enumerate(slot['matrix']) if abs(x) > 1e-6]
    names = ['LFO 1', 'LFO 2', 'LFO 3', 'LFO 4'] + ['LFO %d' % k for k in range(5, 9)] + ['Env 1', 'Env 2', 'Env 3', 'Env 4', 'Velocity', 'Random'] + ['Ext %d' % k for k in range(1, 9)] + ['Voice', 'Delta']
    print('   routes: ' + ('; '.join('%s > %s %+.3g %s' % (names[s], box_map.TARGETS[t], x * box_map.SPAN[t], ('st' if box_map.SPAN[t] > 40 else '')) for s, t, x in routes) or 'none'))
    print('   voices: %d, pitches %s; oscillators %s | resonators %s' % (rep['voices'], rep['pitch_mode'], short([round(p, 2) for p in rep['osc']]), short([round(p, 2) for p in rep['comb']])))
    worst = max(abs(a - b) for a, b in zip(rep['osc'] + rep['comb'], rep['osc_box'] + rep['comb_box']))
    print('   furthest voice from the ensemble\'s pitch at rest: %.3f st; level after the voice %+.1f dB; Osc Amp %.3f' % (worst, rep['gain_dB'], rep['osc_amp']))
    if rep['limits']:
        print('   not as the ensemble: ' + ', '.join(sorted(rep['limits'])))
    if rep['clipped']:
        print('   out of range: ' + '; '.join('%s %s (%s)' % (x['control'], short(x['wanted']), short(x['used'])) for x in rep['clipped'][:4]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--ens17', type=pathlib.Path)
    ap.add_argument('--ens10', type=pathlib.Path)
    ap.add_argument('--state', type=pathlib.Path, action='append', default=[])
    ap.add_argument('--show', default='SELECTED/0,Bank 2/14,SELECTED/85,SELECTED/124,2018/0,2018/20,2018/36,2018/43,2018/60,2018/80,2018/90')
    ap.add_argument('--channels', type=int, default=2)
    ap.add_argument('--resonator-model', default='classic')
    ap.add_argument('--decode-cache', type=pathlib.Path)
    a = ap.parse_args()
    schema = import_ensemble.controls_from_source()
    ok = True
    if a.ens17:
        e17 = ep.Ensemble(a.ens17, cache=a.decode_cache)
        legacy, bad, count = conv_legacy17.presets(), 0, 0
        for s in e17.snapshots():
            ref = legacy['%s/%s' % (s['bank_name'], s['bank_slot'])]
            values, tables = e17.values17(s), e17.tables17(s)
            for path, x in ref['values'].items():
                count += 1
                y = values.get(path, 'missing')
                if y == 'missing' or (x is None) != (y is None) or (x is not None and abs(x - y) > 1e-6 * max(1, abs(x))):
                    bad += 1
            for k in ('osc', 'reso'):
                if [round(v, 5) for v in (ref['tables'] or {}).get(k, [])] != [round(v, 5) for v in tables.get(k, [])]:
                    bad += 1
        print('1a. %s: %d snapshots, %d stored values and 420 tables read here against legacy_presets.json: %d differences' % (a.ens17.name, len(e17.snapshots()), count, bad))
        ok = ok and bad == 0
    if a.ens10:
        e10 = ep.Ensemble(a.ens10, cache=a.decode_cache)
        total = diff = values = 0
        eras = {}
        for name in ('SELECTED', 'Bank 2', '2018'):
            installed = json.loads((BETA_BANKS / (name + '.json')).read_text())['slots']
            for p in e10.bank_presets(name):
                total += 1
                eras[p['era']] = eras.get(p['era'], 0) + 1
                slot = installed[p['slot']]
                for sc, x in p['params'].items():
                    if sc in ('level', 'outgain'):
                        continue
                    try:
                        key = bank.key_of(sc)
                    except Exception:
                        continue
                    values += 1
                    y = slot.get(key)
                    if y is None or abs(float(x) - float(y)) > 1e-4 * max(1, abs(float(x))):
                        diff += 1
        print('1b. %s: %d presets (%s), %d played values against the installed polycombBetaBox banks: %d differences'
              % (a.ens10.name, total, ', '.join('%s %d' % e for e in sorted(eras.items())), values, diff))
        ok = ok and diff == 0
        wanted = [w.strip() for w in a.show.split(',') if w.strip()]
        by = {}
        for name in ('SELECTED', 'Bank 2', '2018'):
            for s in e10.snapshots(name):
                by['%s/%s' % (name, s['bank_slot'])] = s
        print('\n2. stored -> played -> PolyCombBox (resonator model: %s)' % a.resonator_model)
        for w in wanted:
            if w in by:
                show(e10, e10.played(by[w]), schema, a)
        for state in a.state:
            show(e10, e10.state_preset(state, state.stem), schema, a)
    print('\n' + ('PASS: the importer plays what the PolycombBetaBox converter plays' if ok else 'FAIL'))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
