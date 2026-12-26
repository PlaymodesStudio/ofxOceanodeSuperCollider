#!/usr/bin/env python3.14
"""Pitch study: the 2025 law's notes (pitch25.py) against what the converted slot plays (the node's pitch model,
scPolycombBetaPitch.h through pitch_native), per preset, at rest and over the Harmony steps, at the held notes 60 / 48 /
67, and for the moving parts the Box maps onto its own tools (random transpose, Poly8, Circles, Global Inv LFO).

    study.py [BANK_FOLDER] [--json OUT]

Notes compared: every sounding voice's oscillator and resonator pitch without detune, vibratos, LFOs and glides.
"""
import json, math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
PB = os.path.dirname(HERE)
for p in (HERE, PB, os.path.join(PB, 'pitchdesign')):
    if p not in sys.path: sys.path.insert(0, p)
import pitchlib, mapbanks, bank   # noqa: E402
import pitch25, build2020          # noqa: E402

NV = 24


def beta_records(folder):
    pre = mapbanks.presets(folder, banks=('2020',))
    return {p['name']: p for p in pre}


def beta_notes(bp, played=60.0, step=0, transpose=0.0, octave=None, mod_transpose=0.0):
    """the converted slot's notes: pitch_native 'draws' (random index 0, octaves 0 unless given, key 0, a transpose draw as it
    plays, the Transpose target's degrees)"""
    lines = ['begin 0']
    lines += ['c %s %.9g' % (k, v) for k, v in bp['P'].items()]
    lines += ['n %s %.9g' % (k, v) for k, v in bp['N'].items()]
    lines += ['nv %s %s' % (k, ' '.join('%.9g' % x for x in v)) for k, v in bp['V'].items()]
    lines.append('played %.9g' % played)
    oc = octave or [0.0] * NV
    w = ['draws'] + ['0'] * (2 * NV) + ['%.9g' % x for x in oc] + ['%.9g' % x for x in oc] + ['0', '0', '%.9g' % transpose, str(step), str(step), '%.9g' % mod_transpose]
    lines += [' '.join(w), 'end']
    out = pitchlib.run('\n'.join(lines) + '\n')
    for line in out.split('\n'):
        ww = line.split()
        if ww and ww[0] == 'notes':
            k = ww.index('comb')
            return [float(x) for x in ww[3:k]], [float(x) for x in ww[k + 1:]]
    raise RuntimeError(out[-500:])


def diff(a, b):
    d = [abs(x - y) for x, y in zip(a, b)]
    return max(d) if d else 0.0, sum(1 for x in d if x > 0.01)


def study(folder):
    B = beta_records(folder)
    rows = []
    for p in build2020.presets():
        bp = B[p['name']]
        H = p['H']; x = H['x']
        s = p['insts']['Synth']
        poly8 = pitch25.poly8_fixed(H) if x['poly8'] > 0 and not x['poly8_clock'] else None
        r = dict(slot=p['slot'], name=p['name'], nv=int(round(24 * float(s.get(2597, 1)))), L=H['L'], cases=[], moving=[])
        for played in (60.0, 48.0, 67.0):
            for c in range(H['L']):
                a = pitch25.notes(p, c, played, poly8)
                bo, bc = beta_notes(bp, played, c)
                mo, no = diff(a['osc'], bo); mc, nc = diff(a['reso'], bc)
                r['cases'].append(dict(played=played, step=c + 1, osc_max=round(mo, 4), osc_n=no, reso_max=round(mc, 4), reso_n=nc,
                                       osc25=[round(v, 3) for v in a['osc']], oscB=[round(v, 3) for v in bo],
                                       reso25=[round(v, 3) for v in a['reso']], resoB=[round(v, 3) for v in bc]))
        # random transpose: every draw (multiples of Q in -R .. R), as each plays it: 2025 |x| with abs; the Box its
        # direction (Tr_Dir: 1 up only |x|, 2 down only)
        if x['tr_random'] > 0:
            q = x['tr_q'] or 1.0; R = x['tr_random']
            draws = sorted({q * round(t / q) for t in [i * 0.25 for i in range(int(-4 * R), int(4 * R) + 1)]})
            bdir = int(round(bp['N'].get('Osc_Map_Tr_Dir', 0)))
            errs = []
            for t in draws:
                t25 = abs(t) if x['tr_abs'] else t
                tB = abs(t) if bdir == 1 else -abs(t) if bdir == 2 else t
                for c in range(H['L']):
                    a = pitch25.notes(p, c, 60.0, poly8, rtrans=t25)
                    bo, bc = beta_notes(bp, 60.0, c, transpose=tB)
                    errs.append((t, c + 1, diff(a['osc'], bo)[0], diff(a['reso'], bc)[0]))
            r['moving'].append(dict(what='random transpose', draws=draws, osc_max=max(e[2] for e in errs), reso_max=max(e[3] for e in errs),
                                    reso_mean=round(sum(e[3] for e in errs) / len(errs), 3),
                                    abs_only=x['tr_abs'], note='2025 draws |x| (0 .. R) only' if x['tr_abs'] else ''))
        # Poly8 on the clock: one draw, the same octave pattern given to both (2025 per chord tone, the Box per voice)
        if x['poly8'] > 0 and x['poly8_clock']:
            import random
            rng = random.Random(7); tot = []
            for trial in range(40):
                pj = [12.0 * round(rng.random() * x['poly8_range']) if rng.random() < x['poly8'] else 0.0 for _ in range(24)]
                a = pitch25.notes(p, 0, 60.0, pj)
                # the Box draws per voice: the same distribution, independent per voice
                ov = [round(rng.random() * x['poly8_range']) if rng.random() < x['poly8'] else 0.0 for _ in range(24)]
                bo, bc = beta_notes(bp, 60.0, 0, octave=ov)
                same_tone = 0
                tot.append(sum(abs(u - v) for u, v in zip(a['osc'], bo)) / len(bo))
            r['moving'].append(dict(what='Poly8', note='same octave distribution; 2025 moves all voices of one chord tone together, the Box each voice alone',
                                    mean_abs_diff_semitones=round(sum(tot) / len(tot), 2)))
        if x['circles']:
            errs = []
            for k in range(12):
                t = (x['circles'] * k) % 12 if x['circles_mod12'] else x['circles'] * k
                a = pitch25.notes(p, k % H['L'], 60.0, poly8, rtrans=t)
                bo, bc = beta_notes(bp, 60.0, k % H['L'])
                errs.append(max(diff(a['osc'], bo)[0], diff(a['reso'], bc)[0]))
            r['moving'].append(dict(what='Circles', per_tick_max=[round(e, 2) for e in errs]))
        inv_src = s.get(2430) or 'LFO1'
        if float(s.get(2431, 0) or 0):
            errs = []
            for st in range(0, int(float(s.get(2431))) + 1):
                a = pitch25.notes(p, 0, 60.0, poly8, inv_mod=st)
                # the Box: the Transpose target's st degrees (the oscillators' index; the resonators' too with
                # Comb_Map_Transpose_Target)
                bo, bc = beta_notes(bp, 60.0, 0, mod_transpose=st)
                errs.append((st, diff(a['osc'], bo)[0], diff(a['reso'], bc)[0]))
            r['moving'].append(dict(what='Global Inv LFO (%s x %g)' % (inv_src, float(s.get(2431))), osc_max=max(e[1] for e in errs), reso_max=max(e[2] for e in errs)))
        rest = [c for c in r['cases'] if c['played'] == 60.0]
        other = [c for c in r['cases'] if c['played'] != 60.0]
        r['rest_exact'] = all(c['osc_max'] < 1e-3 and c['reso_max'] < 1e-3 for c in rest)
        r['notes_exact'] = all(c['osc_max'] < 1e-3 and c['reso_max'] < 1e-3 for c in other)
        rows.append(r)
    return rows


if __name__ == '__main__':
    folder = sys.argv[1] if len(sys.argv) > 1 and not sys.argv[1].startswith('--') else build2020.OUT
    rows = study(folder)
    if '--json' in sys.argv: json.dump(rows, open(sys.argv[sys.argv.index('--json') + 1], 'w'), indent=1)
    for r in rows:
        worst = max(max(c['osc_max'], c['reso_max']) for c in r['cases'])
        print('%2d %-24s nv %2d L %d  rest %s  other notes %s  worst %.3g  %s' % (r['slot'], r['name'], r['nv'], r['L'],
              'exact' if r['rest_exact'] else 'DIFF', 'exact' if r['notes_exact'] else 'DIFF', worst,
              '; '.join('%s: %s' % (m['what'], {k: v for k, v in m.items() if k not in ('what', 'draws', 'note')}) for m in r['moving'])))
