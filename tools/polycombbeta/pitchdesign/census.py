#!/usr/bin/env python3
"""Pitch census of the 352 polycombBetaBox bank presets, for DESIGN.md (sections 1 and 4).

    python3 census.py [--json out.json]

Reads the three converted banks in the app's data folder (SELECTED, Bank 2, 2018), fills every missing control with
the SynthDef default (scPolycombBetaBoxData.h), and for each preset and each pitch set (osc / comb):
  - which pitch law and which of its features it uses (the counts behind DESIGN.md's tables);
  - whether PolycombBox's map engine reproduces the notes today (box_map.fit_map: the "43 of 352" check);
  - whether the PROPOSED model (mapmodel.py: node geometry + law tables, synth motion) reproduces
    ensemble_pitch.notes() exactly, for several Rndm draws, cumulatively by extension.
Read-only: writes nothing unless --json is given.
"""
import argparse, json, math, os, pathlib, sys, collections

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools/polycomb'))
sys.path.insert(0, str(HERE))
import ensemble_pitch as ep      # noqa: E402
import mapmodel                  # noqa: E402

APP_BANKS = pathlib.Path(os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/nodeSnapshots/PolycombBetaBox/banks'))
# Since step 3 (2026-12-25) the app's banks hold the pitch map's settings; the presets as the older controls (what the
# laws of ensemble_pitch.py read) are the files saved before that, in the app's backup. notes_test.py --new compares the two.
OLD_BANKS = APP_BANKS.parents[2] / 'Supercollider/_backups/PolycombBetaBox-pitch-step3/banks'
BANKS = OLD_BANKS if (OLD_BANKS.exists() and 'Pitch_Map_Version' in (APP_BANKS / 'SELECTED.json').read_text()) else APP_BANKS
DATA = ROOT / 'src/nodes/boxSynths/polycombBetaBox/scPolycombBetaBoxData.h'
ERAS = json.loads((ROOT / 'tools/polycombbeta/convert/legacy_presets.json').read_text())['eras']


def controls():
    """the node's controls and the older pitch controls (legacyPitch: what an older sound's keys mean)"""
    text = DATA.read_text()
    out = []
    for name in ('controls', 'legacyPitch'):
        tag = name + ' = R"PCBETA('
        if tag in text:
            a = text.index(tag) + len(tag)
            out += json.loads(text[a:text.index(')PCBETA"', a)])
    return out


def presets():
    ctl = controls()
    key2sc = {c['key']: c['sc'] for c in ctl}
    defaults = {c['sc']: c['def'] for c in ctl}
    out = []
    for bank in ('SELECTED', 'Bank 2', '2018'):
        slots = json.loads((BANKS / (bank + '.json')).read_text())['slots']
        for i, s in enumerate(slots):
            if not isinstance(s, dict):
                continue
            P = dict(defaults)
            src = s.get('controls', s)
            for k, v in src.items():
                if k in key2sc and isinstance(v, (int, float)):
                    P[key2sc[k]] = float(v)
            era = ERAS.get('%s/%d' % (bank, i), '?')
            out.append(dict(bank=bank, slot=i, name=s.get('name', ''), era=era, P=P))
    return out


def same(a, b, tol=1e-4):
    return len(a) == len(b) and all(abs(x - y) <= tol for x, y in zip(a, b))


MODES = ["Sequence", "Harmonic", "Manual 1.7", "Scales 1.7", "Harmonic 1.7", "Scales Chords 6", "Sequence 7"]


def features(P, pre):
    g = P.get
    f = set()
    mode = int(round(g(pre + 'mode')))
    f.add('mode:' + MODES[mode])
    legacy = mode >= 2
    if mode in (0, 1):
        if int(round(g(pre + 'mapwave'))) != 0: f.add('wave:' + ['Saw', 'Triangle', 'Sinus'][int(round(g(pre + 'mapwave')))])
        if g(pre + 'rand') > 0: f.add('rndm')
        if g(pre + 'rand') > 0 and g(pre + 'randtick'): f.add('rndm on tick')
        if g(pre + 'inv'): f.add('invert')
        if abs(g(pre + 'maplen') - 1) > 1e-6: f.add('length!=1')
        if g(pre + 'mapq') > 0: f.add('index Q')
        if abs(g(pre + 'step') - round(g(pre + 'step'))) > 1e-6: f.add('fractional step')
    else:
        if int(round(g(pre + 'mapwave'))) == 1: f.add('circular 1.7')
        if abs(g(pre + 'mapbend') - 1) > 1e-6: f.add('bend')
        if abs(g(pre + 'step') - round(g(pre + 'step'))) > 1e-6: f.add('fractional step')
        if g(pre + 'step') < 0: f.add('negative step')
        if int(round(g('maplaw'))) > 0: f.add('index law ' + ['1.7', '6', '7'][int(round(g('maplaw')))])
        if pre == 'osc' and g('oscmaprept') > 1: f.add('rept')
    if mode in (0, 5, 6):
        if g(pre + 'seqsub') > 0: f.add('seq sub')
        row = int(round(g(pre + 'scale')))
        name = ep.table(row)[0]
        f.add('table:' + name.split(' ')[0])
        slots = int(round(g(pre + 'slots'))) if pre == 'comb' else int(round(g('oscslots')))
        if slots > 1: f.add('slots>1')
        octdrawn = g(pre + 'octstep') or slots > 1
        if g(pre + 'octrand') > 0 and octdrawn: f.add('random octave redrawn')
        if g(pre + 'octpoly') and g(pre + 'octrand') > 0 and octdrawn: f.add('octave poly')
        if pre == 'osc' and g('osckeyrand') > 0 and (g('osckeystep') or slots > 1): f.add('random key')
        if pre == 'comb' and g('combkeyrand') > 0 and (slots > 1 or mode == 5): f.add('random key')
        if pre == 'osc' and g('osctrrand') > 0 and (g('osctrstep') or slots > 1 or g('seqnotedraw')): f.add('random transpose')
        if g(pre + 'gliss') > 0.002: f.add('gliss')
    if mode == 1: f.add('harmonic (today)')
    if mode in (2, 3, 4) and g(pre + 'quant') > 0: f.add('pitch quantize')
    if g(pre + 'det') + g(pre + 'detrnd') > 0: f.add('detune')
    if mode == 0 and g(pre + 'dettick'): pass
    return f


def mono_pitch(P):
    out = set()
    for k in ('mono1', 'mono2'):
        if P[k + 'amt'] <= 0:
            continue
        d = int(round(P[k + 'dest']))
        if d in (4, 5, 6):
            out.add(['Transpose', 'Interval', 'Pitch'][d - 4])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--json')
    args = ap.parse_args()
    ps = presets()
    print('presets:', len(ps), collections.Counter(p['era'] for p in ps))
    feat = {'osc': collections.Counter(), 'comb': collections.Counter()}
    pair = collections.Counter()
    mono = collections.Counter()
    gtr = collections.Counter()
    rows = []
    for p in ps:
        P = p['P']
        fo, fc = features(P, 'osc'), features(P, 'comb')
        feat['osc'].update(fo); feat['comb'].update(fc)
        mo = MODES[int(round(P['oscmode']))]; mc = MODES[int(round(P['combmode']))]
        pair[(mo, mc)] += 1
        for m in mono_pitch(P): mono[m] += 1
        if P['gatetrns']: gtr['gate trans'] += 1
        if P['gtrans']: gtr['global trans != 0'] += 1
        if int(round(P['oscslots'])) > 1 and int(round(P['combslots'])) > 1:
            gtr['both clocks step (osc tick %g / comb tick %g)' % (P['osctick'], P['combtick'])] += 1
        elif int(round(P['oscslots'])) > 1:
            gtr['only osc clock steps'] += 1
        elif int(round(P['combslots'])) > 1:
            gtr['only comb clock steps'] += 1
        if int(round(P['seqnotedraw'])): gtr['seq note draw'] += 1
        rows.append(dict(bank=p['bank'], slot=p['slot'], name=p['name'], era=p['era'], osc=sorted(fo), comb=sorted(fc)))
    for pre in ('osc', 'comb'):
        print('\n== %s features ==' % pre)
        for k, v in sorted(feat[pre].items(), key=lambda kv: (-kv[1], kv[0])):
            print('  %4d  %s' % (v, k))
    print('\n== tonal mode pairs (osc, comb) ==')
    for k, v in pair.most_common():
        print('  %4d  %s / %s' % (v, k[0], k[1]))
    print('\n== mono LFO pitch destinations used (amount > 0) ==', dict(mono))
    print('== other ==')
    for k, v in sorted(gtr.items()):
        print('  %4d  %s' % (v, k))

    # ── today: PolycombBox's map engine (box_map.fit_map), as box_map.to_box uses it (no Rndm draw, LFO 2 at rest) ──
    import box_map
    fits = 0
    fit_osc = fit_comb = 0
    for p in ps:
        P = p['P']; g = P.get
        n = int(round(g('voices')))
        loose = any(int(round(g(pre + 'mode'))) in (0, 1) and g(pre + 'rand') > 0 for pre in ('osc', 'comb'))
        ref = ep.notes(P, n)
        gp = g('transpose') + g('gpitch') + (g('fine') - 0.5) * 2 + (g('bend') - 0.5) * 24
        ok = {}
        for pre in ('osc', 'comb'):
            add = gp + g(pre + 'pitch') + 12 * g(pre + 'oct8') + g(pre + 'fine')
            ok[pre] = box_map.fit_map(P, pre, n, ref[pre], add) is not None and not (int(round(g(pre + 'mode'))) in (0, 1) and g(pre + 'rand') > 0)
        fit_osc += ok['osc']; fit_comb += ok['comb']
        fits += ok['osc'] and ok['comb']
    print('\n== PolycombBox map engine today (box_map.fit_map, static, no Rndm) ==')
    print('  both sets exact: %d of %d   (osc %d, comb %d)' % (fits, len(ps), fit_osc, fit_comb))

    # ── the proposed model, cumulatively by extension ──
    print('\n== proposed model (mapmodel.py) against ensemble_pitch.notes, every voice, Rndm draws u = 0, 1, 0.37, scattered ==')
    levels = mapmodel.LEVELS
    exact = collections.Counter()
    fails = collections.defaultdict(list)
    per_preset = {}
    for p in ps:
        P = p['P']; n = int(round(P['voices']))
        draws = [[0.0] * n, [1.0] * n, [0.37] * n, ep.even_draw(n, 7)]
        got_level = None
        for li, level in enumerate(levels):
            good = True
            for u in draws:
                ref = ep.notes(P, n, u)
                mine = mapmodel.notes(P, n, u, li)
                if mine is None or not (same(mine['osc'], ref['osc']) and same(mine['comb'], ref['comb'])):
                    good = False
                    break
            if good:
                got_level = li
                break
        if got_level is None:
            fails['none'].append('%s/%d %s' % (p['bank'], p['slot'], p['name']))
        else:
            exact[got_level] += 1
        per_preset['%s/%d' % (p['bank'], p['slot'])] = got_level
    run = 0
    for li, level in enumerate(levels):
        run += exact[li]
        print('  %-62s +%3d  = %3d of %d' % (level, exact[li], run, len(ps)))
    if fails['none']:
        print('  not reproduced:', len(fails['none']), fails['none'][:10])
    # the largest difference left at the full model (float order: shape x Step instead of Step x shape, folded sums)
    worst = (0.0, '')
    for p in ps:
        P = p['P']; n = int(round(P['voices']))
        for u in ([0.0] * n, [1.0] * n, [0.37] * n, ep.even_draw(n, 7)):
            ref, mine = ep.notes(P, n, u), mapmodel.notes(P, n, u, len(levels) - 1)
            if mine is None:
                continue
            for pre in ('osc', 'comb'):
                d = max(abs(a - b) for a, b in zip(ref[pre], mine[pre]))
                if d > worst[0]:
                    worst = (d, '%s/%d %s (%s)' % (p['bank'], p['slot'], p['name'], pre))
    print('  largest note difference at the full model: %.3g semitones %s' % worst)
    if args.json:
        pathlib.Path(args.json).write_text(json.dumps(dict(rows=rows, level=per_preset), indent=1))


if __name__ == '__main__':
    main()
