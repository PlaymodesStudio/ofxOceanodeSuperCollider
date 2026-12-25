"""PolyComb 6 / 7 -> PolycombBetaBox: the 44 presets of bank 2018 made with the two versions of the ensemble between
1.7 and today's (era B: PolyComb 6, 34 presets; era C: PolyComb 7, 10), played as those versions played them, and the
rule for the today-structure presets saved with PolyComb 8 / 9 / 10 "quad" (era D).

    convert(key, reader, bpm=80.0) -> dict(params {SynthDef control: value}, fx {Box effect key: value},
                                           gain_dB (what the effect stages' mix laws ask of the level), notes [...])
    era_d(key, reader, params)     -> (params, notes) of an era D preset by the file it is first seen in
    presets() / structure_d()      -> legacy67_presets.json

`key` is "<bank>/<slot>", `reader` the common.Reader of today's snapshot of the same preset: every control that
exists in both the old file and today's holds the same value in both (checked: 0 differences in 124 .. 276 controls per
preset), so what the versions share is read from today's snapshot through conv_audio / conv_mod / conv_pitch; what
differs comes from the old files (legacy67_presets.json: values by module id, in the old control's own units and
ranges, quantized as the old fader did; `made_with`: whether a change of the ensemble existed when the preset was
last saved; `engine`: the variant per section). Spec: ens/spec/era_bc.md (structure of PolyComb 6 / 7 section by section).

PolyComb 6 / 7 could not be rendered (no plugin state holds them): everything "own" below is read from the structure.

What a preset gets, by when it was made (era_bc.md 1, levels L6 .. L11 of PolyComb 6, C1 .. C4 of PolyComb 7):
  voice      1.7's order: source x RingMod -> PRE-CUT -> comb -> x Damp2 (L9 on) -> POST-CUT -> x LFO 1 share BEFORE
             the saturator (Pre Saturator LFO 1 = the share fader, L5 on) -> saturator -> x Tr-Poly tremolo (L7 on; no
             LFO 1 share in it) -> / voices -> stereo panner (drawn again on every note from late 6 on).
             Off: the LFO 1 shares at the source and after the saturator, key scaling, FM "LFO2", Pre-trem, PRE / POST "LFO1".
  comb       loop6_plain (to L7): Comb Type Loop 1.7 without the Saturator after the mix and one sample longer;
             loop6_color (L8 on, carbon off): Comb Type Color, one sample longer, Color = 127 - Damp (the loop's
             low-pass at pitch Damp); comb2_6 (carbon on): Comb2 with Color = 127 - Damp. PolyComb 7: LFO 1 opens the
             loop's low-pass by 127 x the "LFO1" fader (Comb LFO 1 To "Color"). No LFO on the mix.
  DELTA      its power and low-pass (Delta Power, Delta Low Pass = 10 - fader Hz), D>C, D>P.
  LFOs       LFO 1 Pow by the law in force (the exponent itself before L10: `engine`), the fixed smoothing before the
             ease faders (82.41 Hz / 466.2 Hz), no Frndm, the per-voice AM; MONO LFOs with the 6 / 7 destinations
             (ringmod, the AM phases, subosc vol are alive).
  pitch      Tonal Mode 1 .. 3: the 1.7 law (Manual / Scales / Harmonic 1.7) with the index of the version: rounded
             with "rept" from L11 on (Legacy Index Law "PolyComb 6"), the oscillators from voice 0 in PolyComb 7 from
             C3 on ("PolyComb 7"). Tonal Mode 4: PolyComb 6's Scales&Chords sequencer ("Scales Chords 6": its tables
             as its builder makes them, the played note added after the table, octave / random octave / sub after the
             gliss, draws on every tick and, from L8 / L9, on every note); switched off (its "on" button) it passes the
             index: "Sequence 7" on the Chromatic table. PolyComb 7: today's sequencer fed by the old index ("Sequence
             7"), the oscillator's slots advancing. Tr-Poly vibrato from L7 on; the resonators' own det and rndm.
  SubOSC     level, octave, semitones, the follower's release (L6 on); PolyComb 7's level fader read with the 0..1
             range it had when the presets were saved.
  effects    Compressor and Delay: 1.7's (conv_fx17's mappings); Micro Space (L7 on): the Box's reverb fitted to the
             MicroSpace SynthDef (MICRO_SPACE below); Volume: Output Gain.

Unknown, and what is played (each also in the preset's notes): colour LFO 1 in L11 (off), the Pow law of 2018/14 (old),
LFO 2's smoothing in four L11 presets (466 Hz), the oscillators' first voice index of 2018/36 (1), the SubOSC's place
and range in 2018/43-45 (PolyComb 6's), the note-on redraw of the resonators' random octave in L8 (as the oscillators').
"""
import json
import math
import os

import conv_audio
import conv_fx17
import conv_legacy17
import conv_mod
import conv_pitch

HERE = os.path.dirname(os.path.abspath(__file__))
_DATA = None

# ── Micro Space (NI's macro; PolyComb 6 / 7 have it at Size 64, Mod 0, Lo 11.75, Hi 0, Position 1 in every preset: only
# Mix varies) as the Box's reverb stage. Fitted by rendering the MicroSpace SynthDef (synthdefs/Effect/Time/Reverb/
# microSpace.scd, the port of the macro) against mixerProRvb, impulse responses of 40 s (ens/spec/ms67/fit.json):
#   Micro Space's law       out = (1 - m^2) dry + m (2 - m) wet, pre-delay 16.08 ms, the "Lo" shelf on the wet only
#   the Box at these values octave bands 125 Hz .. 8 kHz: decay times t10 / t20 / t30 within 0.91 .. 1.14 of Micro
#                           Space's, the wet's band levels within -1.4 .. +1.1 dB (steady tone), its level 0.35 dB
#                           higher at Mix 1 (DELTA_DB; by energy 1.0 dB)
#   not matched             the +11.75 dB low shelf at 65 Hz on the wet (the Box's wet has 5.9 dB less at 65 Hz, 2.8 dB
#                           less at 125 Hz); 1.5 dB more energy in the first 50 ms; broadband t60 8.3 s for 9.5 s
MICRO_SPACE = dict(Reverb_Decay=5.9, Reverb_Size=45.5, Reverb_Predelay=16.08, Reverb_Late=0.8, Reverb_Spread=0.0,
                   Reverb_Lowpass=20000.0, Reverb_Hi_Damp=0.0, Reverb_Lo_Damp=0.0, Reverb_Mod_Rate=0.2, Reverb_Spin=0.0,
                   Reverb_Wander=0.0)
MICRO_SPACE_SETTING = {'63599': 64.0, '63600': 0.0, '63601': 11.75, '63602': 0.0, '63603': 1.0}      # Size, Mod, Lo, Hi, Position
DELTA_DB = -0.35        # Micro Space's wet over the Box's at Mix 1, steady tone

# MONO LFO "send to" of PolyComb 6 / 7: entry id -> (mono1dest, mono2dest) of the SynthDef
DESTS = {1: (0, 0), 2: (1, 1), 3: (2, 2), 4: (3, 3), 5: (4, 4), 6: (5, 5), 7: (6, 6), 8: (10, 9), 9: (7, 7),
         10: (11, 10), 11: (12, 11), 12: (8, 8), 13: (13, 12), 14: (9, 0)}
# Scales&Chords: the table its builder makes of a list entry -> the SynthDef's row
SC_ROWS = {(2, 4, 7, 11): 'SC Min7', (3, 4, 8, 11): 'SC Maj7', (1, 4, 7, 11): 'SC Min6', (3, 4, 6, 8, 11): 'SC Maj9',
           (0, 2, 4, 6, 8, 10, 12): 'SC Whole Tone', (4, 6, 11): 'SC Sus2', (4, 6, 7, 11): 'SC Maj Min7'}
MODES17 = {1: 2, 2: 3, 3: 4}       # Manual, Scales, harmonic -> the SynthDef's 1.7 Tonal Modes
SEQ6, SEQ7 = 5, 6                  # "Scales Chords 6", "Sequence 7"
# per set: (SynthDef prefix, sequencer key, ids)
SETS = (('osc', 'osc', dict(mode=7201, scale=7192, step=294, trans=315, bend=31693, base=7208, det=327, rndm=42196, quant=44105,
                            fine=51427, pitch=4446, lfo2=463, vib=64236, vibrate=64245, table='osc')),
        ('comb', 'reso', dict(mode=7297, scale=7293, step=172, trans=192, bend=32580, base=7303, det=250, rndm=42202, quant=44170,
                              fine=51428, pitch=4445, lfo2=467, vib=64222, vibrate=64231, table='reso')))


def data():
    """legacy67_presets.json, with the added presets of added_presets.json (keys "2018/96" ..: bank 2018 slots 97 ..,
    which today's file does not have) merged in: their B / C entries, era D files and older-module values."""
    global _DATA
    if _DATA is None:
        _DATA = json.load(open(os.path.join(HERE, 'legacy67_presets.json')))
        _DATA.setdefault('older', {})
        p = os.path.join(HERE, 'added_presets.json')
        if os.path.exists(p):
            added = json.load(open(p))
            for part in ('presets', 'era_d', 'older'):
                clash = set(_DATA[part]) & set(added['legacy67'][part])
                if clash:
                    raise KeyError('added_presets.json repeats keys of legacy67_presets.json: %s' % sorted(clash))
                _DATA[part].update(added['legacy67'][part])
    return _DATA


def older():
    """{"2018/<slot>": {version, polyphony, values {module id: value}}}: added presets made with a today-structure
    version that still had PolyComb 6 .. 9's own modules (older_modules)."""
    return data()['older']


def presets():
    """{"2018/<slot>": {name, era ("B" | "C"), source, level, made_with, engine, values {module id: value}, seq}}"""
    return data()['presets']


def structure_d():
    """{"2018/<slot>": "pc8" | "pc9" | "pc10q" | "pc10q24"}: the file each era D preset is first seen in."""
    return data()['era_d']


def clip(v, lo, hi):
    return max(lo, min(hi, v))


def micro_space(mix):
    """Micro Space at Mix m -> (the Box's reverb keys, dB the dry level needs). Wet over dry as Micro Space's:
    rho = m (2 - m) / (1 - m^2) x 10^(DELTA_DB / 20); the Box mixes by square roots: Reverb Mix = rho^2 / (1 + rho^2)."""
    m = clip(mix, 0.0, 0.999)
    rho = m * (2.0 - m) / (1.0 - m * m) * 10.0 ** (DELTA_DB / 20.0)
    out = dict(MICRO_SPACE, Reverb_On=True, Reverb_Mix=round(rho * rho / (1.0 + rho * rho), 5))
    return out, 20.0 * math.log10((1.0 - m * m) * math.sqrt(1.0 + rho * rho))


def volume_db(pos):
    """Volume (Fader 0..7): a Scanner over 0, 0.05, 0.1, 0.2, 0.4, 0.7, 1, 1."""
    pos = clip(pos, 0.0, 7.0)
    k = min(6, int(pos))
    gain = conv_legacy17.VOLUME[k] + (pos - k) * (conv_legacy17.VOLUME[k + 1] - conv_legacy17.VOLUME[k])
    return 20.0 * math.log10(max(gain, 1e-3))


def scales_chords(sq, name, out, yes, notes):
    """One set's Scales&Chords sequencer -> its Tonal Mode and the sequencer's controls; returns the tables of the
    steps it plays as conv_pitch.share_slots wants them."""
    rows = conv_legacy17.rows()
    sec = 'oscillators' if name == 'osc' else 'resonators'
    out[name + 'oct'] = sq['octave']
    out[name + 'octrand'] = sq['oct_rnd'] if yes('seq_8rnd') else 0.0         # (before L7 the fader holds a copy)
    out[name + 'octstep'], out[name + 'octpoly'], out[name + 'octdraw'] = 1, 0, 0     # drawn on every tick; 0 before the first
    out[name + 'gliss'] = clip(sq['gliss'], 0.0001, 8.0)
    out[name + 'tick'] = clip(sq['tick_beats'], 0.04, 16.0)
    out[name + 'seqsub'] = (sq['sub_octave_voice1'] or 0.0) if yes('seq_sub_octave') else 0.0
    if name == 'osc':
        out.update(osckeyrand=sq['key_rnd'], osckeystep=1, osctrrand=sq['trns_rnd'], osctrq=sq['trns_q'], osctrstep=1)
    else:
        out.update(combkeyrand=sq['key_rnd'], combkeydraw=0)
        if sq['trns_rnd']:
            notes.append('resonator sequencer: random transpose %g (not in the SynthDef)' % sq['trns_rnd'])
    if sq['in_q']:
        notes.append('%s sequencer: "In Q" on (not in the SynthDef: the note is added after the table)' % sec)
    if not sq['on']:
        # the sequencer's "on" button off: the index itself (+ octaves): today's sequencer on the Chromatic table
        out[name + 'mode'] = SEQ7
        out[name + 'scale'], out[name + 'scalekey'], out[name + 'scaletrans'] = rows['Chromatic'], 0.0, 0.0
        if name == 'osc':
            out.update(osckeyrand=0.0, osctrrand=0.0)
        else:
            out.update(combkeyrand=0.0)
        return [(rows['Chromatic'], 0.0, 0.0, 'off')]
    out[name + 'mode'] = SEQ6
    steps = []
    for s in sq['slots'][:int(sq['len'])]:
        row = SC_ROWS.get(tuple(s['notes']))
        if s['bypass']:
            notes.append('%s sequencer: list entry "NONE" in a slot (not in the SynthDef: Chromatic played)' % sec)
            row = 'Chromatic'
        steps.append((rows.get(row) if row else None, s['key'], s['trans'], '%s %s' % (s['name'], s['notes'])))
    if steps[0][0] is None:
        notes.append('%s sequencer: table %s is not in the SynthDef' % (sec, steps[0][3]))
    else:
        out[name + 'scale'], out[name + 'scalekey'], out[name + 'scaletrans'] = steps[0][:3]
    return steps


def convert(key, reader, bpm=80.0):
    p = presets()[key]
    v, mw, eng, era = p['values'], p['made_with'], p['engine'], p['era']
    g = lambda i, default=None: default if v.get(str(i)) is None else v[str(i)]
    yes = lambda k: mw.get(k) in ('yes', 'likely')
    notes = []
    out = {}

    # ── what the version shares with today's ensemble, from today's snapshot ──
    out.update(conv_mod.convert(reader))
    out.update(conv_audio.convert(reader))
    if era == 'C':
        today, problems = conv_pitch._convert(reader, osc_slots=True)
        out.update(today)              # today's sequencer: its tables, clocks, octaves, draws (stored from PolyComb 7 on)
        notes.extend(problems)

    # ── the voice: 1.7's order; today's additions off ──
    out.update(osclfo1=0.0, osckey=0.0, osclevel=1.0, fmlfo2=0.0, premod1=0.0, postmod1=0.0,
               pretrem=0.0, pretremlfo1=0.0, posttremlfo1=0.0, combmixmod=0.0, combmixlfo1=0.0, comblfo1to=0,
               lfo1rnd=0.0, lfo2rnd=0.0, lfo1index=0, lfo1rndlp=0.0, lfo2rndlp=0.0, oscsinevib=0.0,
               transpose=0.0, bend=0.5, detune=0.0, oscoct8=0.0, comboct8=0.0, oscdettick=0, combdettick=0,
               oscmapwave=0, combmapwave=0)
    src = int(g(104, 1))
    out['oscwave'] = clip(src - 1, 0, 7)                                       # (from L6 on: today's entries)
    out['oscshape'] = 1 if int(g(29388, 1)) in conv_audio.SHAPED else 0
    pw = g(15422, 0.0)
    out['oscpw'] = round(2.0 * clip(pw, 0.0, 1.0) - 1.0, 6) if (src == 7 and not yes('geiger_half')) else pw     # Geiger: Rnd = PWm before L8
    out['fmratio'], out['fmamp'] = g(15399, 0.0), g(15416, 0.0)
    out.update(ringamt=g(27481, 0.0), ringratio=g(27478, 1.0), ringshape=g(27326, 0.0), ringdet=g(40089, 0.0))
    out['premod2'] = g(72773, 0.0) if yes('precut_lfo2') else 0.0             # (before L8 the fader holds a copy of POST-CUT's)
    out['postrnd'] = 1 if g(45633, 0) else 0
    out['postdelta'] = g(36839, 0.0)
    out['presatlfo1'] = float(eng['lfo1_before_saturator'])
    out['posttrem'] = g(66343, 0.0) if yes('trpoly_tremolo') else 0.0
    out['posttremrate'] = g(66352, 2.75)
    out['voices'] = int(clip(math.floor(24.0 * g(47742, 1.0) + 0.5), 1, 24))
    out['stereo'] = g(15427, 0.0)
    out['panlaw'] = 2 if mw.get('pan_noteon') == 'yes' else 1
    out['combkey'] = g(72787, 0.0) if yes('damp2') else 0.0

    # ── comb ──
    feed, damp = g(125, 0.0), g(68452, 0.0)
    out.update(combfb=feed, combmix=g(126, 0.0), combsat=g(50177, 48.0), mixlaw=1, combpostsat=0, combextra=1,
               combdc=conv_legacy17.COMB_DC, combshelf=-0.5, combgain=conv_audio.comb2_gain(feed))
    loop = eng['comb']
    if loop == 'loop6_plain':
        out.update(combtype=2, color=0.0)
        if feed >= 1.0:
            out['combdc'] = 0.0        # (as most 1.7 presets with Feed >= 1 were found on Reaktor: the loop howls)
            if out['combmix'] > 0:
                notes.append('Feed >= 1 in the 6 / 7 loop (no Saturator after the mix): the loop howls at about 10 times the source\'s level; which of its two states (howling / held at a constant) a preset was in cannot be known')
    elif loop == 'loop6_color':
        out.update(combtype=1, color=round(127.0 - damp, 4))
    elif loop == 'comb2_6':
        out.update(combtype=0, color=round(127.0 - damp, 4), combextra=0)
    else:
        raise KeyError('%s: comb variant %r' % (key, loop))
    a = eng['colour_lfo1']
    if isinstance(a, str):
        notes.append('LFO 1 on the colour: the wire may not have existed when this preset was saved (the fader holds a copy): off')
    elif a:
        out.update(combmixlfo1=float(a), comblfo1to=2)
        if loop == 'loop6_color':
            notes.append('LFO 1 opens the Color low-pass beyond pitch 127, where the ensemble\'s filter gets a positive resonance input (unknown behaviour): fully open here')

    # ── DELTA ──
    out.update(deltalfo1=g(36846, 0.0), deltalfo2=g(36845, 0.0), deltatime=round(clip(g(35483, 1000.0) / 1000.0, 0.0, 1.0), 6),
               deltagain=g(35495, 0.0), deltapow=g(51426, 1.0), oscdelta=g(35575, 0.0), combdelta=g(36842, 0.0),
               deltalp=round(clip(10.0 - g(52966), 0.01, 10.0), 4) if (g(52966) is not None and yes('delta_lowpass')) else 0.0)

    # ── POLY LFO 1 / 2 ──
    e1 = eng['lfo1_pow_exponent']
    if isinstance(e1, str):
        e1 = 1.25
        notes.append('LFO 1 Pow: saved between the two laws of the fader (exponent 1.25 by the old law, 0.25 by the new): the old law is played')
    out['lfo1exp'] = round(float(e1), 4)
    out['lfo1smooth'] = round(clip(1.0 / float(eng['lfo1_smoothing_hz']), 0.001, 10.0), 6)
    s2 = eng['lfo2_smoothing_hz']
    out['lfo2smooth'] = round(clip(1.0 / (466.16 if isinstance(s2, str) else float(s2)), 0.001, 10.0), 6)
    out.update(lfo1am=g(33743, 0.0), lfo1amwave=int(clip(g(34510, 1) - 1, 0, 3)), lfo1amlen=g(33734, 1.0), lfo1amphase=g(33736, 0.0),
               lfo1ampow=g(33738, 1.0), lfo1aminv=1 if g(34515, 0) else 0, lfo2am=g(34525, 0.0))
    if era == 'B':
        out['lfo1gated'] = 0
    # ── MONO LFO 1 / 2: the 6 / 7 destinations ──
    for k, (name, lst) in enumerate((('mono1', 23570), ('mono2', 24602))):
        entry = int(g(lst, 1))
        out[name + 'dest'] = DESTS.get(entry, (0, 0))[k]
        if entry == 14 and mw.get('mono_lfo1_amp') == 'no':
            out[name + 'dest'] = 0

    # ── pitch: the Global Pitch knobs, then per set ──
    out.update(gpitch=g(277, 0.0), viba=g(279, 0.0), vibf=round(clip((g(280, 0.0625) - 0.0625) / 15.9375, 0.0, 1.0), 6),
               fine=round((g(24477, 0.0) + 1.0) / 2.0, 6), glide=conv_legacy17.glide_seconds(g(25052, 60.0)),
               gtrans=g(17835, 0.0), gatetrns=1 if g(18498, 0) else 0)
    rounded = mw.get('rept') == 'yes'
    out['maplaw'] = (2 if mw.get('voice_index_0based') == 'yes' else 1) if rounded else 0
    if mw.get('voice_index_0based') == 'unknown':
        notes.append('the oscillators\' voice index (from 1 or from 0) is not known for this preset: from 1')
    out['oscmaprept'] = g(76187, 1.0) if rounded else 1.0
    steps = {}
    for name, sec, ids in SETS:
        mode = int(g(ids['mode'], 2))
        out[name + 'step'] = g(ids['step'], 0.0)
        out[name + 'trans'] = g(ids['trans'], 0.0)
        out[name + 'mapbend'] = g(ids['bend'], 1.0)
        out[name + 'base'] = g(ids['base'], 60.0)
        out[name + 'quant'] = g(ids['quant'], 0.0)
        out[name + 'det'] = g(ids['det'], 0.0)
        out[name + 'detrnd'] = g(ids['rndm'], 0.0)
        out[name + 'fine'] = g(ids['fine'], 0.0)
        out[name + 'pitch'] = g(ids['pitch'], 0.0)
        out[name + 'lfo2'] = g(ids['lfo2'], 0.0)
        out[name + 'vib'] = g(ids['vib'], 0.0) if yes('trpoly_vibrato') else 0.0
        out[name + 'vibrate'] = g(ids['vibrate'], 1.375)
        steps[name] = []
        if mode in MODES17:
            out[name + 'mode'] = MODES17[mode]
            if mode == 1:
                out[name + 'scale'] = conv_legacy17.manual_row(p.get('tables', {}).get(ids['table']) or list(range(12)))
            elif mode == 2:
                entry = int(g(ids['scale'], 1))
                if entry not in conv_legacy17.FIT:
                    raise KeyError('%s: Scales list entry %d: its offsets were not measured' % (key, entry))
                out[name + 'scale'] = conv_legacy17.rows()[conv_legacy17.FIT[entry]]
            else:
                out[name + 'scale'] = conv_legacy17.rows()['Chromatic']
        elif era == 'B':
            steps[name] = scales_chords(p['seq'][sec], name, out, yes, notes)
        else:
            out[name + 'mode'] = SEQ7      # today's sequencer (its controls: conv_pitch above), the old index into it
            # its tables per step were shared out by conv_pitch
    if rounded and g(76183, 1.0) > 1 and out['combmode'] != 4:
        notes.append('resonators\' "rept" %g: not in the SynthDef (played as 1)' % g(76183))
    if era == 'B':
        # the clocks' steps: the first table is each set's own, the others are shared (conv_pitch.share_slots)
        out['oscslots'] = max(1, len(steps['osc']))
        out['combslots'] = max(1, len(steps['comb']))
        out['oscscale2trans'] = 0.0
        conv_pitch.share_slots(steps['osc'], steps['comb'], out, notes)
        osc_draw = yes('seq_osc_noteon_redraw')
        reso_draw = mw.get('seq_reso_noteon_redraw') == 'yes' or (mw.get('seq_reso_noteon_redraw') == 'unknown' and yes('precut_lfo2'))
        out['seqnotedraw'] = 2 if (osc_draw and reso_draw) else 1 if osc_draw else 0
    else:
        out['seqnotedraw'] = 0
        if not mw.get('gliss') == 'yes':
            out.update(oscgliss=0.0001, combgliss=0.0001)      # (before the gliss faders)
        for name, path in (('oscoctpoly', conv_pitch.OSEQ + '/Octave#84009/Button#94500'), ('comboctpoly', conv_pitch.RSEQ + '/Octave#94501/Button#94544')):
            if not reader.stored(path):
                out[name] = 0
        out['oscseqsub'] = out['combseqsub'] = 0.0

    # ── SubOSC ──
    level = g(40067, 0.0)
    if era == 'C':
        level = level / 4.0            # (the 7 file's fader reads 0..4; the presets were saved with 0..1)
        if isinstance(eng.get('subosc'), str) and eng['subosc'].startswith('unknown') and level > 0:
            notes.append('SubOSC: saved while its level range (x 4) and its place (after the effects) were being changed: PolyComb 6\'s range and place are played')
    out.update(sublevel=round(clip(level, 0.0, 4.0), 5), suboct=g(40070, 1.0), subsemi=g(40086, 0.0),
               subrelease=round(clip(0.001 * 10.0 ** (g(56062, 60.0) / 20.0), 0.001, 10.0), 6))

    # ── effects: 1.7's Compressor and Delay, Micro Space, Volume ──
    fx = conv_fx17.convert({'x#%s' % i: x for i, x in v.items() if x is not None and 25959 <= int(i) <= 31700}, bpm=bpm)
    gain = fx.pop('_gain_dB')
    notes = list(fx.pop('_notes')) + notes
    if yes('micro_space') and g(63612, 0) == 1 and g(63604, 0.0) > 0:
        rev, dry = micro_space(g(63604))
        fx.update(rev)
        gain += dry
        if any(abs(g(i, x) - x) > 0.6 for i, x in MICRO_SPACE_SETTING.items()):
            notes.append('Micro Space: settings other than the ones the Box\'s reverb was fitted to')
        notes.append('Micro Space (mix %g): the Box\'s reverb fitted to it (decay within 15 %%, tone within 1.5 dB); its +11.75 dB low shelf on the wet has no counterpart (5.9 dB less at 65 Hz)' % g(63604))
    elif not yes('micro_space'):
        notes.append('made before Micro Space: the reverb it had (1.7\'s) is in no file: off')
    if not yes('trpoly_vibrato'):
        notes.append('made before Tr-Poly: the oscillators\' sine vibrato it had is in no file: off')
    vol = volume_db(g(50130, 7.0))
    out['outgain'] = round(vol, 3)
    if fx.get('Comp_On') and vol:
        # Volume is after the effects; Output Gain is in front of them: the compressor's curve moves with it
        fx['Comp_Threshold'] = round(clip(fx['Comp_Threshold'] + vol, -60.0, 0.0), 3)
    out = {k: (x + 0.0 if isinstance(x, float) else x) for k, x in out.items()}      # (no -0.0)
    return dict(params=out, fx=fx, gain_dB=round(gain, 3), notes=notes)


# ── era D: the today-structure presets by the version they were saved with ─────────────────────────────────────────────
# The ensemble changed three more times after its structure became today's (PolyComb 8), without any stored control to
# show it (era_bc.md 11, read from the files' structure):
#   - PolyComb 8 has no "- 1000 / SR" in the Color loop's delay (it comes with 9): the loop is one sample longer;
#   - PolyComb 8 multiplies the WET signal by the "LFO1" share of the resonator (X#122868); from 9 on the share is on
#     the mix position; and it has no "LFO2" share on the mix (Fader#126985 is newer than every preset saved with 8:
#     they hold a copy);
#   - the Relay that holds the oscillator's sequencer step at the first slot (#131340) exists only from the "quad 24"
#     file on: in 8, 9 and 10 "quad" the oscillator's slots advanced like the resonator's.
# Nothing in a snapshot dates it inside era D, so the rule is the FILE A PRESET IS FIRST SEEN IN (the eight versions of
# the ensemble were each extracted: legacy67_presets.json "era_d"): a preset is no newer than that file, and nothing in
# its stored controls says it was saved again later (all of era D stores the same 311 .. 322 controls).
#   pc8      (29: 2018 32, 42, 46-72)  one sample longer Color loop, LFO 1 on the wet, no LFO 2 on the mix, slots advance
#   pc9, pc10q (14: 2018 73-86)        the oscillator's slots advance
#   pc10q24  (9: 2018 87-95)           today's ensemble: nothing
#   pc16     (added presets, 2018 104-111: PolyComb_16osc_sonificator.ens) the oscillator's slots advance (no Relay
#            #131340 in that file), and older_modules()
def era_d(key, reader, params):
    """An era D preset's controls (from conv_pitch / conv_mod / conv_audio) by the file it is first seen in.
    Returns (params, notes)."""
    import conv_pitch as cp
    file = structure_d().get(key, 'pc10q24')
    params, notes = dict(params), []
    if file in ('pc8', 'pc9', 'pc10q', 'pc16'):
        stepped, problems = cp._convert(reader, osc_slots=True)
        if stepped != {k: params.get(k) for k in stepped}:
            params.update(stepped)
            notes.append('saved with %s: the oscillator\'s sequencer steps through %d tables' % (
                {'pc8': 'PolyComb 8', 'pc9': 'PolyComb 9', 'pc10q': 'PolyComb 10 quad', 'pc16': 'PolyComb 16osc'}[file], stepped.get('oscslots', 1)))
            notes.extend(q for q in problems if q.startswith('step '))
    if file == 'pc8':
        params['combextra'] = 1
        params['comblfo1to'] = 1
        params['combmixmod'] = 0.0
        notes.append('saved with PolyComb 8: Color loop one sample longer, LFO 1 share on the wet signal, no LFO 2 share on the mix')
    return params, notes


# ── added presets of PolyComb_16osc (2018 104-111): the modules PolyComb 10 dropped ─────────────────────────────────────
# PolyComb_16osc (July 2018, between 10 "quad" and "quad 24") is today's structure plus, inside the instrument, the
# DELTA, SubOSC, Compressor, Delay, Micro Space and Volume of PolyComb 6 .. 9 (9_32OSC has them too; its presets in
# today's file were saved again without them). Its own presets use them, so they are converted by the laws convert()
# gives the same modules for eras B / C. Its polyphony is 16: the voice count is Quantize(16 x Fader#47742) there.
def older_modules(key, params, bpm=80.0):
    """-> (params, fx, gain_dB, notes) for an added preset with older modules: older()[key]["values"] are its file's
    controls by module id, quantized as that file's faders (as legacy67_presets.json's values)."""
    o = older()[key]
    v = o['values']
    g = lambda i, default=None: default if v.get(str(i)) is None else v[str(i)]
    params, notes = dict(params), []
    poly = int(o.get('polyphony', 24))
    params['voices'] = int(clip(math.floor(poly * g(47742, 1.0) + 0.5), 1, poly))
    if poly != 24:
        notes.append('made with %d voices: Voices %d of the Box\'s 24 (%s plays Quantize(%d x the Voices fader))'
                     % (poly, params['voices'], o['version'], poly))
    # DELTA (and the D>O / D>C / D>P shares, live in this version: its DELTA macro sends)
    params.update(deltalfo1=g(36846, 0.0), deltalfo2=g(36845, 0.0), deltatime=round(clip(g(35483, 1000.0) / 1000.0, 0.0, 1.0), 6),
                  deltagain=g(35495, 0.0), deltapow=g(51426, 1.0), oscdelta=g(35575, 0.0), combdelta=g(36842, 0.0),
                  postdelta=g(36839, 0.0),
                  deltalp=round(clip(10.0 - g(52966), 0.01, 10.0), 4) if g(52966) is not None else 0.0)
    # SubOSC
    params.update(sublevel=round(clip(g(40067, 0.0), 0.0, 4.0), 5), suboct=g(40070, 1.0), subsemi=g(40086, 0.0),
                  subrelease=round(clip(0.001 * 10.0 ** (g(56062, 60.0) / 20.0), 0.001, 10.0), 6))
    # Compressor and Delay (1.7's: conv_fx17), Micro Space, Volume
    fx = conv_fx17.convert({'x#%s' % i: x for i, x in v.items() if x is not None and 25959 <= int(i) <= 31700}, bpm=bpm)
    gain = fx.pop('_gain_dB')
    notes = list(fx.pop('_notes')) + notes
    if g(63612, 0) == 1 and g(63604, 0.0) > 0:
        rev, dry = micro_space(g(63604))
        fx.update(rev)
        gain += dry
        if any(abs(g(i, x) - x) > 0.6 for i, x in MICRO_SPACE_SETTING.items()):
            notes.append('Micro Space: settings other than the ones the Box\'s reverb was fitted to')
        notes.append('Micro Space (mix %g): the Box\'s reverb fitted to it' % g(63604))
    vol = volume_db(g(50130, 7.0))
    params['outgain'] = round(vol, 3)
    if fx.get('Comp_On') and vol:
        fx['Comp_Threshold'] = round(clip(fx['Comp_Threshold'] + vol, -60.0, 0.0), 3)
    scan = g(131315)
    if scan is not None and scan > 0:
        notes.append('Osc Fader#131315 (%s only) at %g: the oscillator\'s level scans to a Receive whose Send is not '
                     'decoded: not converted (played as 1)' % (o['version'], scan))
    params = {k: (x + 0.0 if isinstance(x, float) else x) for k, x in params.items()}
    return params, fx, round(gain, 3), notes
