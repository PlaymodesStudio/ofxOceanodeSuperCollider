#!/usr/bin/env python3.14
"""A PolyComb 10 snapshot converted and played by the PolycombBetaBox SynthDef, offline: the counterpart of
tools/sandglassdust/rksnap.py (Reaktor playing the same snapshot), for comparing the two.

    betasnap.py <snapshot index> [name=value ...] [cmp[=file]] [show]
        name=value   SynthDef controls set after the conversion (to isolate a stage, as rksnap.py's extra arguments do)
        cmp          also compare with Reaktor's render nrt/snap<index><TAG>.wav (or the file given): level and band differences
        show         print the converted controls
    env: DUR (seconds, 40)  NOTE (57)  TAG (suffix of the output and of the Reaktor file compared)  POLICY (neutral | file)
         ERA_D (rule | today: an era D preset as the version it was saved with played it, or as today's ensemble plays it)

Run it from the render scratch folder (the one tools/sandglassdust/beta.py renders in).
The conversion depends on the preset's ERA (convert/legacy_presets.json, "eras"):
    A   made with PolyComb 1.7 (Bank 2, SELECTED 1-82): the OLD ensemble's own values through conv_legacy17 (voice,
        modulators, 1.7 pitch law) and conv_fx17 (its effects, as the Box's effect stages)
    B'  SELECTED 83-128: the 1.7 structure with the additions of ens/spec/era_bc.md, from the PolyComb 6 values: the same
    B, C  the 44 presets of bank 2018 made with PolyComb 6 / 7: conv_legacy67 (the old files' values for what those
        versions had of their own, today's snapshot for what they share; their Compressor / Delay through conv_fx17,
        Micro Space as the Box's reverb)
    D   today's structure: conv_pitch, conv_mod, conv_audio on today's snapshot, then conv_legacy67.era_d: what the
        version a preset was saved with (PolyComb 8, 9, 10 "quad") did differently from today's file
For era A / B' the Reaktor reference is PolyComb 1.7 (ENS=17), not today's ensemble: `cmp=<file>` takes any render
(2 or 4 channels, 0.5 s lead-in); this script renders the SynthDef alone, so compare with the 1.7 effects off, and
without the level correction that goes with the Box's effect stages (convert_full()'s "gain_dB").
Output: pc/betasnap<index><TAG>.wav (4 channels); prints level, octave bands and the strongest pitches over the same
stretch of the note that rksnap.py measures.
"""
import importlib
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, 'convert'))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'sandglassdust'))
import common  # noqa: E402

PARTS = ('conv_pitch', 'conv_mod', 'conv_audio')
EDGES = [20, 40, 80, 160, 320, 640, 1280, 2560, 5120, 10240, 20000]


BPM = 80.0      # the tempo 1.7's tempo-synced delay is converted for (Echo Beats; the project's tempo. No preset implies another)
PENDING = {}      # eras still converted from today's snapshot without their own pass (none left)


def convert_full(index, policy='neutral', bpm=BPM):
    """A snapshot converted by its era: dict(params {SynthDef control: value}, fx {Box effect key: value} (era A / B';
    B / C; else {}), gain_dB (the level the effect stages' mix laws ask of the instrument: conv_fx17's "_gain_dB"; 0
    with all stages off), era, source (text), notes [what has no counterpart], pending (None: every era has its
    pass), reader, used [converter parts])."""
    return convert_snapshot(common.snapshots()[index], policy, bpm)


def convert_snapshot(snapshot, policy='neutral', bpm=BPM):
    """convert_full() of a snapshot dict in common.py's format (today's file's, or an added preset's reader:
    common.added_snapshots()); its era and inputs are looked up by "<bank>/<slot>" as for today's file."""
    reader = common.Reader(snapshot, policy)
    s = reader.s
    key = '%s/%s' % (s['bank'], s['slot'])
    import conv_legacy17
    era = conv_legacy17.eras().get(key, 'D')
    legacy = conv_legacy17.presets().get(key)
    if legacy is not None:
        import conv_fx17
        params = conv_legacy17.convert(legacy['values'], legacy['tables'], legacy['extras'], legacy['combdc'])
        fx = conv_fx17.convert(legacy['values'], bpm=bpm)
        gain, notes = fx.pop('_gain_dB'), list(fx.pop('_notes')) + conv_legacy17.notes(legacy['values'], legacy['extras'])
        state = legacy['comb_state']
        if state and state['reaktor_dB'] < -50:
            notes.append('Feed >= 1: in PolyComb 1.7 this preset\'s comb is held at a constant after a fresh load and the held '
                         'note is at %.0f dB: so here' % state['reaktor_dB'])
        elif state and min(abs(state['dc0_dB']), abs(state['dc005_dB'])) > 3:
            notes.append('Feed >= 1: the comb\'s state (howling / held at a constant) differs from PolyComb 1.7\'s render: level %+.1f dB'
                         % (state['dc0_dB'] if params['combdc'] == 0 else state['dc005_dB']))
        if era == "B'":
            notes.append('reverb, EQ, cabinet, the oscillators\' sine vibrato and the Random waves\' smoothing of this preset are in no file: off')
        source = legacy['source'] + (' (1.7 structure, %s)' % legacy['level'] if legacy['level'] else '')
        return dict(params=params, fx=fx, gain_dB=gain, era=era, source=source, notes=notes, pending=None, reader=reader,
                    used=['conv_legacy17', 'conv_fx17'])
    import conv_legacy67
    if key in conv_legacy67.presets():
        # era B / C of bank 2018: PolyComb 6 / 7
        p67 = conv_legacy67.presets()[key]
        c = conv_legacy67.convert(key, reader, bpm=bpm)
        return dict(params=c['params'], fx=c['fx'], gain_dB=c['gain_dB'], era=era, source='%s (%s)' % (p67['source'], p67['level']),
                    notes=c['notes'], pending=None, reader=reader, used=['conv_legacy67', 'conv_fx17', 'conv_audio', 'conv_mod'] + (['conv_pitch'] if era == 'C' else []))
    params, used = {}, []
    for name in PARTS:
        try:
            part = importlib.import_module(name)
        except ModuleNotFoundError as e:
            if e.name != name:
                raise
            continue
        params.update(part.convert(reader))
        used.append(name)
    # era D: by the version the preset was saved with (the rule: conv_legacy67.era_d). ERA_D=today in the environment
    # leaves it out: the preset as today's ensemble plays it, which is what a render of today's ensemble (rksnap.py)
    # can be compared with
    notes, saved, fx, gain, source = [], None, {}, 0.0, 'PolyComb 10'
    if os.environ.get('ERA_D', 'rule') != 'today':
        params, notes = conv_legacy67.era_d(key, reader, params)
        saved = {'pc8': 'PolyComb 8', 'pc9': 'PolyComb 9', 'pc10q': 'PolyComb 10 quad'}.get(conv_legacy67.structure_d().get(key))
    if key in conv_legacy67.older():
        # an added preset made with a today-structure version that still had PolyComb 6 .. 9's own modules
        # (PolyComb_16osc): those modules and its voice count, read from its own file (conv_legacy67.older_modules)
        params, fx, gain, more = conv_legacy67.older_modules(key, params, bpm=bpm)
        notes = notes + more
        source, saved = conv_legacy67.older()[key]['version'], None
        used = used + ['conv_legacy67.older_modules', 'conv_fx17']
    return dict(params=params, fx=fx, gain_dB=gain, era=era, source=source + (' (saved with %s)' % saved if saved else ''),
                notes=notes, pending=PENDING.get(era), reader=reader, used=used + (['conv_legacy67.era_d'] if notes else []))


LEVEL_MAX = 4.0      # the SynthDef's Level range
OUTGAIN_MIN, OUTGAIN_MAX = -60.0, 48.0      # and its Output Gain's, dB


def place_gain(params, fx, gain_db):
    """Where the effect stages' level correction goes: (params, fx, dB that found no place).
    The instrument's Level takes it (Amp is (envelope x level) ^ curve; Level ends at 4). With the compressor on the
    correction belongs AFTER it (it is make-up that did not fit Comp Makeup): raising the level into the compressor and
    its threshold by the same dB shifts its whole curve up by that much, which is a gain after it. What Level cannot
    take goes to the EQ stage when the preset does not use it (a high shelf at 20 Hz is a flat gain), and else to the
    SynthDef's Output Gain, which has no such end (with the compressor on, its threshold moves along as with Level)."""
    params, fx = dict(params), dict(fx)
    if abs(gain_db) < 0.005:
        return params, fx, 0.0
    curve = max(0.1, params.get('ampcurve', 1.0))
    level = params.get('level', 0.99)
    room = 20.0 * math.log10(LEVEL_MAX / max(level, 1e-6)) * curve        # dB the Level still has
    step = min(gain_db, room)
    if fx.get('Comp_On'):
        step = min(step, 0.0 - fx['Comp_Threshold']) if step > 0 else max(step, -60.0 - fx['Comp_Threshold'])
        fx['Comp_Threshold'] = round(fx['Comp_Threshold'] + step, 3)
    params['level'] = round(level * 10 ** (step / 20.0 / curve), 6)
    rest = gain_db - step
    if abs(rest) >= 0.05 and not fx.get('EQ_On') and 'EQ_On' in fx:
        shelf = max(-24.0, min(24.0, rest))
        fx.update(EQ_On=True, EQ_Low=0.0, EQ_Lo_Mid=0.0, EQ_Mid=0.0, EQ_Hi_Mid=0.0, EQ_High=round(shelf, 3), EQ_High_Freq=20.0, EQ_High_Slope=1.0)
        rest -= shelf
    if abs(rest) >= 0.05:
        room = OUTGAIN_MAX - params.get('outgain', 0.0) if rest > 0 else OUTGAIN_MIN - params.get('outgain', 0.0)
        step = min(rest, room) if rest > 0 else max(rest, room)
        if fx.get('Comp_On'):
            step = min(step, 0.0 - fx['Comp_Threshold']) if step > 0 else max(step, -60.0 - fx['Comp_Threshold'])
            fx['Comp_Threshold'] = round(fx['Comp_Threshold'] + step, 3)
        params['outgain'] = round(params.get('outgain', 0.0) + step, 3)
        rest -= step
    return params, fx, (round(rest, 3) if abs(rest) >= 0.05 else 0.0)


def convert(index, policy='neutral'):
    """({control: value}, reader, [parts used]) of a snapshot: the SynthDef alone (no effect stages, no level correction)."""
    c = convert_full(index, policy)
    return c['params'], c['reader'], c['used']


def bands(x, sr):
    n = 1 << 14
    spec = np.zeros(n // 2 + 1)
    for ch in range(x.shape[1]):
        for i in range(0, len(x) - n, n // 2):
            spec += np.abs(np.fft.rfft(x[i:i + n, ch] * np.hanning(n))) ** 2
    f = np.fft.rfftfreq(n, 1 / sr)
    return np.array([10 * np.log10(spec[(f >= a) & (f < b)].sum() + 1e-30) for a, b in zip(EDGES[:-1], EDGES[1:])])


def level(x):
    return 10 * np.log10((x ** 2).mean() * x.shape[1] + 1e-30)


def main():
    import beta
    from pcpitch import peaks
    from wavio import read
    index = int(sys.argv[1])
    dur = float(os.environ.get('DUR', '40'))
    note = float(os.environ.get('NOTE', '57'))
    tag = os.environ.get('TAG', '')
    over, compare, show = {}, None, False
    for a in sys.argv[2:]:
        if a == 'show':
            show = True
        elif a == 'cmp' or a.startswith('cmp='):
            compare = a[4:] if a.startswith('cmp=') else os.path.join('nrt', 'snap%d%s.wav' % (index, tag))
        else:
            k, v = a.split('=')
            over[k] = float(v)
    full = convert_full(index, os.environ.get('POLICY', 'neutral'))
    params, reader, used = full['params'], full['reader'], full['used']
    if show:
        for k in sorted(params):
            print('  %-14s %s' % (k, params[k]))
    params.update(over)
    params['pitch'] = note
    out = os.path.join('pc', 'betasnap%d%s.wav' % (index, tag))
    x = beta.render(params, [], dur, out)
    sr = beta.SR
    # rksnap.py: note from 0.5 s, measured over 4 .. dur - 4 s of its file = 3.5 .. dur - 4.5 s of the note
    a, b = int(3.5 * sr), int((dur - 4.5) * sr)
    s = x[a:b]
    snap = reader.s
    print('%d %s / %s "%s" | era %s, %s%s | parts: %s | neutral values used: %d' % (
        index, snap['bank'], snap['slot'], snap['name'], full['era'], full['source'],
        ' (pending legacy %s)' % full['pending'].split()[-1] if full['pending'] else '', ', '.join(used) or 'none', len(set(reader.used_neutral))))
    if full['era'] in ('A', "B'") and compare and 'cmp' in sys.argv:
        print('   (era %s: the reference is PolyComb 1.7, effects off; give its render with cmp=<file>)' % full['era'])
    print('ours    level %6.1f | bands %s | %s' % (level(s), ' '.join('%5.0f' % v for v in bands(s, sr)), peaks(s.sum(1), sr, 8)))
    if compare:
        if not os.path.exists(compare):
            print('no Reaktor render at', compare, '(run rksnap.py %d with the same TAG / DUR / NOTE)' % index)
            return
        r, _ = read(compare)
        r = r[int(0.5 * sr):][a:b]
        br, bo = bands(r, sr), bands(s, sr)
        d = np.where(br > br.max() - 45, bo - br, np.nan)
        print('reaktor level %6.1f | bands %s | %s' % (level(r), ' '.join('%5.0f' % v for v in br), peaks(r.sum(1), sr, 8)))
        print('ours - reaktor: level %+.1f dB | bands %s | worst band %.1f dB' % (
            level(s) - level(r), ' '.join('    .' if np.isnan(v) else '%+5.1f' % v for v in d), float(np.nanmax(np.abs(d)))))


if __name__ == '__main__':
    main()
