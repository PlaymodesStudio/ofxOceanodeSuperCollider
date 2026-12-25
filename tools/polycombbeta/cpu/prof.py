#!/usr/bin/env python3
"""Where polycombBetaBox's CPU goes: variants of polycombbetabox.scd (stages stubbed, voice counts), each built for
2 channels, K instances of one preset rendered NRT, scsynth's CPU (rusage) minus an empty render, % of one core per
instance. Also the UGen counts per variant.

    prof.py [--slots Selected:0,Classic:3] [--k 4] [--dur 20] [--only name,...]
"""
import argparse, json, pathlib, sys, collections
import h

V = h.SRC.read_text()
L_COMB2 = 'y = ReaktorComb2.arExact(xin, combFreq[i] * p2fErr.(pr).midiratio, combgain, lpA, 131.7, combshelf);'
L_COLOR = 'wB = ReaktorColorComb.arSat(x, combFreq[i] / (1 + (combextra * combFreq[i] * SampleDur.ir)), combfb, (127 - col).clip(0, 140).midicps, 0, satL);'
L_LEG = 'wC = ReaktorComb.arLegacy(x, combFreq[i], combfb, satL, m, combOutL, mixlaw, combextra, combdc);'
L_PRE = 'x = Select.ar(preOff, [ReaktorSVF4.ar(x, preF, preres, preSvfT), PolyCombBoxFilter.ar(x, preF.clip(20, 20000), preres, preBoxT)]);'
L_POST1 = 'x = ReaktorSVF4.arMix(x, postF, resV[i], Select.kr(postOff, [Select.kr(postrnd, [posttype, TRand.kr(0, 5, redraw)]), -1]));'
L_POST2 = 'x = Select.ar(postOff, [x, PolyCombBoxFilter.ar(xs, postF.clip(20, 20000), resV[i], postBoxT)]);'
L_OSC = 'var x = PolyCombOsc.ar(of, oscwave, pw, shapeExp, of * fmFreqRatio,'
L_RING = 'x = PolyCombRing.ar(x, oscFreq[i], ringratio, ringdet * oscDetDraw[i], ringExp, ringamt);'
L_SHAPER = 'PolyCombShaper.ar(x, drive.clip(0, 30), (shapermix.clip(0, 1) * 2) - 1, shaperOn)'
L_SUB = 'o + (subSine * (sublevel + monoSub) * OnePole.ar(PeakFollower.ar(o, exp(-1 / (subrelease * SampleRate.ir))), exp(-2pi * 8.18 * SampleDur.ir)))'

PASS = '{ |in ...rest| in }.value('       # a stub that passes its first input (the arguments are still made)
STUB = {
    'comb2': [('ReaktorComb2.arExact(', PASS)],
    'comb2in': [('ReaktorComb2.arExact(', PASS), ('xin = OnePole.ar(x, 1 - (2pi * 3464 * SampleDur.ir));', 'xin = x;'),
                ('xin = xin - OnePole.ar(xin, exp(-2pi * 8.18 * SampleDur.ir));', ''), ('wA = y - OnePole.ar(y, exp(-2pi * 8.18 * SampleDur.ir));', 'wA = y;')],
    'color': [('ReaktorColorComb.arSat(', PASS)],
    'legacy': [('ReaktorComb.arLegacy(', PASS)],
    'pre': [('[ReaktorSVF4.ar(x, preF, preres, preSvfT), PolyCombBoxFilter.ar(x, preF.clip(20, 20000), preres, preBoxT)]', '[x, x]')],
    'post': [(L_POST1, ''), ('PolyCombBoxFilter.ar(xs, postF.clip(20, 20000), resV[i], postBoxT)', 'xs')],
    'osc': [('PolyCombOsc.ar(', '{ |...rest| DC.ar(0.1) }.value(')],
    'ring': [('PolyCombRing.ar(', PASS)],
    'shaper': [('PolyCombShaper.ar(', PASS)],
    'sub': [(L_SUB, 'o')],
    # control-rate blocks replaced by plain values (their UGens then go: sclang removes what nothing reads)
    'pitch': [('oscLaw17 = pitchPart[5]; combLaw17 = pitchPart[6];',
               'oscLaw17 = pitchPart[5]; combLaw17 = pitchPart[6]; oscPitch = vnum.collect { |v| pitch + v }; combPitch = oscPitch; combPt = oscPitch; gpAll = pitch; oscDetDraw = 0 ! nv; oscLaw17 = 0; combLaw17 = 0;')],
    'lfo': [('u2 = polyLfo.(lfo2, 0, lfo2rndlp, lfo2am, monoAm2, 1);', 'u2 = polyLfo.(lfo2, 0, lfo2rndlp, lfo2am, monoAm2, 1); u1 = DC.kr(0.5) ! nv; u2 = DC.kr(0.5) ! nv;')],
    'mod': [('mIn = { |name| modCh.collect { |ch| In.kr(NamedControl.kr(name, 0) + ch, 1).asArray[0] * modOn } };', 'mIn = { |name| DC.kr(0) ! nv };'),
            ('{ |k| var base = b + (k * nv); modCh.collect { |ch| In.kr(base + ch, 1).asArray[0] * on } } }.value;', '{ |k| DC.kr(0) ! nv } }.value;')],
    'trem': [('var tre = { |depth, rate, share|', 'var tre = { |depth, rate, share| 1 }; var treX = { |depth, rate, share|'),
             ('var trePost = { |depth, rate, share|', 'var trePost = { |depth, rate, share| 1 }; var trePostX = { |depth, rate, share|')],
}


def subs_for(name):
    s = []
    for part in name.split('+'):
        if part.startswith('nv'): s += [('var nv = 24;', 'var nv = %d;' % int(part[2:])), ('(60 ! nv)', '(60 ! 24)'), ('var base = b + (k * nv);', 'var base = b + (k * 24);')]
        elif part == 'base': pass
        elif part == 'audio':
            for k in ('comb2in', 'color', 'legacy', 'pre', 'post', 'osc', 'ring', 'shaper', 'sub'): s += STUB[k]
        elif part == 'combs':
            for k in ('comb2in', 'color', 'legacy'): s += STUB[k]
        else: s += STUB[part]
    return s


def cut(s, start, end, new):
    a = s.index(start); b = s.index(end, a) + len(end)
    return s[:a] + new + s[b:]


BLOCKS = {
    # the whole PITCH block: never built (each voice: the played note + its number)
    'pitchX': lambda s: cut(s, 'pitchPart = {', '}.value;\n\toscPitch = pitchPart[0];',
                            'pitchPart = [vnum.collect { |v| pitch + v }, vnum.collect { |v| pitch + v }, vnum.collect { |v| pitch + v }, pitch, 0 ! nv, 0, 0];\n\toscPitch = pitchPart[0];'),
    # both POLY LFOs and DELTA: never built
    'lfoX': lambda s: cut(s, 'u1 = polyLfo.(lfo1', 'deltalp) };', 'u1 = DC.kr(0.5) ! nv; u2 = DC.kr(0.5) ! nv; delta = DC.kr(0) ! nv;'),
    # the per-voice modulation reads: never built
    'modX': lambda s: s.replace('mIn = { |name| modCh.collect { |ch| In.kr(NamedControl.kr(name, 0) + ch, 1).asArray[0] * modOn } };', 'mIn = { |name| DC.kr(0) ! nv };')
                       .replace('{ |k| var base = b + (k * nv); modCh.collect { |ch| In.kr(base + ch, 1).asArray[0] * on } } }.value;', '{ |k| DC.kr(0) ! nv } }.value;'),
}


def get(name):
    d = h.HERE / 'v' / name.replace('+', '_')
    f = d / 'PolycombBetaBox' / 'PolycombBetaBox2.scsyndef'
    if not f.exists():
        src = V
        for part in name.split('+'):
            if part in BLOCKS: src = BLOCKS[part](src)
        t, _ = h.build(h.variant(subs_for('+'.join(p for p in name.split('+') if p not in BLOCKS) or 'base'), src), d, (2,))
        (d / 'build_seconds').write_text('%.2f' % t)
    return f


def score(defname, controls, k, dur, note=57.0):
    ev = []
    for j in range(k):
        args = [defname, 1000 + j, 0, 0, 'out', 0, 'gate', 1.0, 'pitch', note, 'bpm', 120.0] + h.args_of(controls, ('gate', 'pitch', 'out', 'bpm'))
        ev.append((0.05, [h.msg('/s_new', *args)]))
    ev.append((dur, [h.msg('/c_set', 0, 0)]))
    return ev


def cpu(defpath, controls, k, dur, reps=3, analog=None, defname='PolycombBetaBox2'):
    best_e, best = 1e9, 1e9
    for _ in range(reps):
        _, e, _ = h.nrt([(dur, [h.msg('/c_set', 0, 0)])], [defpath], 2, analog, tag='pe', keep=False)
        _, c, pr = h.nrt(score(defname, controls, k, dur), [defpath], 2, analog, tag='pc', keep=False)
        best_e = min(best_e, e); best = min(best, c)
    return 100 * (best - best_e) / k / dur, pr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--slots', default='Selected:0')
    ap.add_argument('--k', type=int, default=4)
    ap.add_argument('--dur', type=float, default=20)
    ap.add_argument('--only', default='')
    ap.add_argument('--reps', type=int, default=2)
    ap.add_argument('--voices', type=int, default=0, help='set Voices (0: the preset\'s)')
    a = ap.parse_args()
    names = a.only.split(',') if a.only else ['base', 'audio', 'combs', 'comb2', 'comb2in', 'color', 'legacy', 'pre', 'post', 'osc', 'ring', 'shaper', 'sub',
                                              'nv1', 'nv4', 'nv8', 'nv12', 'nv16', 'nv1+audio', 'nv4+audio', 'nv8+audio', 'nv16+audio']
    ps = h.presets()
    res = {}
    for slot in a.slots.split(','):
        bank, i = slot.split(':')
        p = [x for x in ps if x['bank'] == bank and x['slot'] == int(i)][0]
        c = dict(p['controls'])
        if a.voices: c['voices'] = float(a.voices)
        print('== %s/%s %s: voices %g combtype %g pre %g post %g' % (bank, i, p['name'], c.get('voices', 24), c.get('combtype', 0), c.get('pretype', 2), c.get('posttype', 2)), flush=True)
        for n in names:
            f = get(n)
            info = h.parse_def(f)
            pc, pr = cpu(f, c, a.k, a.dur, reps=a.reps)
            res[(slot, n)] = pc
            print('%-22s %6d UGens (%5d ar) %8.0f B  %6.2f %% / instance  %s' % (n, info['ugens'], sum(v for k, v in info['count'].items() if k.endswith('.ar')),
                                                                            info['bytes'], pc, pr[:1] or ''), flush=True)
    json.dump({'%s|%s' % k: v for k, v in res.items()}, open(h.HERE / ('prof_%s.json' % a.slots.replace(':', '').replace(',', '_')), 'w'), indent=1)


if __name__ == '__main__':
    main()
