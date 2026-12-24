#!/usr/bin/env python3
"""The importer's laws, checked without Reaktor or a render (import_check.py compares with the PolycombBetaBox
banks, import_render_check.py with renders).

1. fader quantisation and the played values of known cases
2. box_map: the dry / wet translation, the pitch laws against the node's map engine (pitchmap.py)
3. the banks in tools/polycomb/imported (when they are there): every slot against its own report
"""
import json, math, pathlib, sys
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ensemble_played            # noqa: E402  (the PolycombBetaBox converter on the path)
import box_map, ensemble_pitch, pitchmap, import_ensemble      # noqa: E402
import quant, conv_legacy17       # noqa: E402

# 1 ── Reaktor's fader quantisation: older faders floor the grid-snapped value to the step, newer ones round
assert quant.quantize(dict(lo=0, hi=100, step=1, grid=127, flag=0), 71.65 / 100) == 71       # a Size fader at 71.65 plays 71
assert quant.quantize(dict(lo=-60, hi=0, step=1, grid=120, flag=0), (60 - 44.5) / 60) == -45  # a threshold of -44.5 plays -45
assert quant.quantize(dict(lo=0, hi=100, step=1, flag=10), 0.7165) == 72                      # a newer fader rounds
neutral = conv_legacy17.convert({}, None, None)                # a 1.7 snapshot that stores nothing: every control neutral
assert neutral['combtype'] == 2 and neutral['presatlfo1'] == 1.0 and neutral['pretrem'] == 0.0 and neutral['voices'] == 24
assert neutral['fmamp'] == 0.0 and neutral['ringamt'] == 0.0 and neutral['sublevel'] == 0.0 and neutral['oscmapbend'] == 1.0

# 2 ── the dry / wet position: the ensemble's equal power as the Box's linear one, for any dry x and wet d
for m in (0.0, 0.1, 0.33, 0.5, 0.8, 1.0):
    lin, k = box_map.mix_linear(m)
    for x, d in ((1.0, 0.0), (0.0, 1.0), (0.3, -0.7)):
        want = math.cos(m * math.pi / 2) * x + math.sin(m * math.pi / 2) * d
        assert abs(k * ((1 - lin) * x + lin * d) - want) < 1e-12, m
    lin, k = box_map.mix_linear(m, 0.994)          # Comb2: its wet is the loop sum x + g d
    want = math.cos(m * math.pi / 2) * 0.3 + math.sin(m * math.pi / 2) * (0.3 + 0.994 * -0.7)
    assert abs(k * ((1 - lin) * 0.3 + lin * -0.7) - want) < 1e-12, m
assert box_map.pulse_duty(0.0) == 0.5 and box_map.lfo_span(1, 0) == (0, 1) and box_map.lfo_span(1, 1) == (1, 1)
# the 1.7 pitch laws: a chromatic set of whole steps is a map of the node, exactly; a Scale Fitter row too when one of
# the node's quantizers gives it; a harmonic set; everything else is written out per voice
P = dict(box_map.synthdef_defaults(), **neutral)
for over, mode in ((dict(oscmode=3, oscscale=8, oscstep=3.0, osctrans=-12.0), pitchmap.OFF),
                   (dict(oscmode=4, oscstep=1.0, oscbase=36.0), pitchmap.HARMONIC),
                   (dict(oscmode=3, oscscale=conv_legacy17.rows()['Fit Whole Tone'], oscstep=1.0, osctrans=0.0), pitchmap.TONES)):
    Q = dict(P, **over)
    ref = ensemble_pitch.notes(Q, 24)['osc']
    fit = box_map.fit_map(Q, 'osc', 24, ref, 0.0)
    assert fit is not None and fit['mode'] == mode, over
    assert max(abs(a - b) for a, b in zip(pitchmap.generate(fit, 24), ref)) < 0.005
assert box_map.fit_map(dict(P, oscmode=3, oscscale=8, oscstep=0.07), 'osc', 24, ensemble_pitch.notes(dict(P, oscmode=3, oscscale=8, oscstep=0.07), 24)['osc'], 0.0) is None
ionian = ensemble_pitch.notes(dict(P, oscmode=3, oscscale=conv_legacy17.rows()['Fit Ionian'], oscstep=1.0, osctrans=0.0, voices=12), 12)['osc']
assert [p - 60 for p in ionian] == [2, 2, 4, 4, 5, 7, 7, 9, 9, 11, 11, 12], ionian      # the Scale Fitter's own choices (C# -> D, D# -> E ...)
schema = import_ensemble.controls_from_source()
slot, rep = box_map.to_box(dict(name='t', params=dict(neutral, combfb=0.9, combmix=0.5, oscdet=0.1), fx={}, gain_dB=0.0, era='A', source='test'), schema)
c = slot['controls']
assert c['Resonator_Model'] == 0 if 'Resonator_Model' in c else True
assert abs(c['Comb_Mix'][0] - 0.5) < 1e-6 and abs(rep['k_mix'] - math.sqrt(2)) < 1e-3 and c['Comb_Feedback'] == [0.9]
assert c['Post_Filter_Model'] == 1 and c['Filter_Model'] == 1 and c['Amp_Decay_Curve'] == -7.0 and c['Vel_Sens'] == 1.0
assert any(e.get('key') == '@span' for e in slot['params']) and len(slot['matrix']) == 24 * 14
print('PASS: quantisation, neutral values, dry / wet translation, pitch laws against the map engine, a neutral 1.7 voice')

# 3 ── the imported banks against their reports
count = 0
for report in sorted((HERE / 'imported').glob('*/import-report*.json')):
    data = json.loads(report.read_text())
    slots = {}
    for bank in report.parent.glob('Reaktor*.json'):
        for s in json.loads(bank.read_text())['slots']:
            if s:
                slots.setdefault(s['name'], []).append(s)
    for rows in data['banks'].values():
        for e in rows:
            P = dict(box_map.synthdef_defaults(), **e['played'])
            hit = [s for s in slots.get(e['name'], []) if s['voices'] == e['voices']]
            assert hit, (report.name, e['name'])
            assert 1 <= e['voices'] <= 32 and len(e['osc']) == e['voices'] == len(e['comb'])
            if e['pitch_mode'] == 'maps':
                assert max(abs(a - b) for a, b in zip(e['osc'] + e['comb'], e['osc_box'] + e['comb_box'])) < 0.005, e['name']
            for s in hit[:1]:
                c = s['controls']
                assert c['Filter_Model'] == 1 and c['Post_Filter_Model'] == 1 and any(p.get('key') == '@span' for p in s['params'])
                assert all(abs(x) <= 1 for x in s['matrix'])
            count += 1
print('PASS: %d imported presets agree with their reports (voices, map pitches within 0.005 st, filter models, routes)' % count if count else 'no banks in tools/polycomb/imported: part 3 skipped')
