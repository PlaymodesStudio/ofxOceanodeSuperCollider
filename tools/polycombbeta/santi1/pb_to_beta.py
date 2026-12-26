#!/usr/bin/env python3
"""PolycombBox preset -> polycombBetaBox sound (Engine "PolycombBox"), in the pitch-map format (pitchdesign/mapbanks.py).

    python3.14 pb_to_beta.py                         # SANTI_1 -> banks/Santi.json in the app (validated by bank.check_bank)
    python3.14 pb_to_beta.py --out DIR --name Santi   # elsewhere
    python3.14 pb_to_beta.py --print TREMOLO          # one converted slot as JSON
    python3.14 pb_to_beta.py --all --out DIR --name PolycombBox   # every PolycombBox sound of the app (58) as one bank

    convert(snap) -> (slot, notes)     snap: a PolycombBox bank slot ({"name", "controls", "matrix", "params", "lfos",
                                       "envs", "exts", "voices"}) or a saved node ({"controls": ...}); slot: a
                                       polycombBetaBox bank slot ({"name", "controls": {key: value}}); notes: what could
                                       not be carried over exactly

What goes where (REPORT.md §4; every PolycombBox stage onto the switch of Beta's stage at the same place):
  source       SuperSaw / White / Dust / Saw / Tri / Pulse / Sine / Imp / Pink: Osc Wave 9 / 10 / 11 / 1 / 3 / 2 / 4 / 7 / 10
               (Saw without FM: SC's Saw.ar, half a +-1 ramp: wave 0 at half level).
               One source: Osc Level = its level x Osc Amp. Two (PolycombBox adds its oscillators: SuperSaw + White):
               the louder as Osc Wave, the other as Source 2 (Source 2 Wave, Source 2 on), Source Mix = l2 / (l1 + l2),
               Osc Level = (l1 + l2) x Osc Amp: l1 x src1 + l2 x src2 exactly (Beta mixes linearly; a third and more
               are dropped, noted). Osc PW (shared by both) = 2 SS Detune - 1 / Dust Density / 10 / 2 Pulse Width - 1
               of the source that reads it; Osc Shaper Direct
  FM           FM Index = FM Amount (0 with FM off), FM Ratio = 12 log2(ratio); the ensemble's FM Depth / FM LFO 2 at 0
  filters      Pre Type 7 + type (Classic) / 19 + type (1.7), Off (6) when off; Post likewise, Cut = (Post Cutoff - 20) / 100
  comb         Comb Type Loop 1.7 with Comb Post Saturator Classic (PCCombR's ReaktorComb call); off: mix 0, saturator off;
               Comb Damp, Comb Own Detune (= Comb Detune); the resonators' Lowest note 20 Hz (PCCombR's clip); their tuning
               + Comb Pitch (played pitches) + Comb Map Transpose / Fine Tune + Comb Transpose
  shaper       Shaper "Sine shaper", Drive, Shaper Mix; off: Shaper Off (no saturation at all)
  tremolo      Trem Law PolycombBox, Post Tremolo = Trem Depth, Rate, Trem Random, Trem Roundness
  spread       Pan Law Box spread, Stereo = Spread (Placement 0 only)
  amp          Amp Law PolycombBox: Attack / Decay / Sustain / Release and the three curves as they are; Velocity 127;
               Level = Master 0.8 (PolycombBox's default; not part of a snapshot); gated sounds: Gate Level and Voice Gates
               on (each voice its own gate and envelope, the gate's level scaling it: PCAmp's law, Vel Sens inaudible there)
  sub          Sub On: Sub Law PolycombBox, Sub Level, Sub Transpose + Fine Tune, its envelope and curves, Sub Vel Sens = Vel Sens
  pitch        the map (Harmonic -> Harmonic series 1.7 over Harmonic Base; Table -> Scale steps over the table;
               Off -> Scale steps over Chromatic), the resonators following it; Follow Input (Table) -> the map's Follow
               Input; any other geometry (Span, First, Scramble, Tones, Cycle Shift on harmonics, the resonators' own map
               ...) -> Custom offsets from PolycombBox's own map code (tools/polycomb/preset_null_test.py's helper); Pitch External -> Incoming pitches on both
               maps, Extra voices "Last note" (Expand Pitches: "Octave up"); Glide / Comb Glide -> Voice Glide;
               Detune -> both sets' detune, drawn once; vibrato -> the oscillators' vibrato, PolycombBox law + random
  modulation   LFO / envelope / external settings verbatim, \\modon 3 (Mod Voices "One per voice"), the matrix onto
               Beta's targets (amount x PolycombBox's range / Beta's), "Modulate with" on Trem Depth / Trem Rate ->
               matrix cells (unipolar)
  effects      EQ / Reverb / Echo / Comp keys as they are (the same SynthDefs)
Everything else of the ensemble's voice is set to what does nothing (its built-in LFOs, LFO 1 shares, Damp2, key
scaling ...). The slot is then given the node's current LFO format (lfobanks.migrate: the built-in LFO keys written here
at "nothing" leave no LFO and no route), as the bank files are.
"""
import argparse, json, math, os, pathlib, sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools/polycombbeta')); sys.path.insert(0, str(ROOT / 'tools/polycombbeta/pitchdesign'))
sys.path.insert(0, str(ROOT / 'tools/polycomb')); sys.path.insert(0, str(HERE))
import bank                                                       # noqa: E402
import lfobanks                                                   # noqa: E402
import mapbanks, pitchlib                                         # noqa: E402

DATA = pathlib.Path(os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data'))
PB_BANK = DATA / 'nodeSnapshots/PolyComb/banks/SANTI_1.json'
APP_BANKS = DATA / 'nodeSnapshots/PolycombBetaBox/banks'

# PolycombBox's targets (scPolyComb kTargets) and their ranges (kTargetRange, kTargetLegacy: preset_null_test.py)
PB_TARGETS = ['Pitch', 'FM Amt', 'FM Ratio', 'Cutoff', 'Reso', 'Comb Pitch', 'Comb Fb', 'Comb Mix', 'Ring Mix', 'Post Cut',
              'Drive', 'PW', 'Amp', 'Pan']
PB_RANGE = [48, 1, 31.9375, 135, 1, 48, 2.2, 1, 1, 135, 30, 0.98, 1, 1]
PB_LEGACY = [24, 1, 4, 48, 1, 24, 1, 1, 1, 48, 10, 0.5, 1, 1]
PB_SOURCES = 24                      # PolycombBox: the shared sources + Delta
# polycombBetaBox's targets (scPolycombBetaBox Target) and ranges (its mod.setup)
BETA_TARGETS = ['Pitch', 'Cut', 'Pre Cut', 'Resonance', 'Comb Mix', 'Comb Pitch', 'Detune', 'Vib A', 'Level', 'Amp',
                'FM', 'Pan', 'Trem Depth', 'Trem Rate']
BETA_RANGE = [48, 1, 100, 1, 1, 48, 1, 1, 1, 1, 1, 1, 1, 20]
# what amount 1 is in PolycombBox's units (Beta's Cut: 1 = 100 semitones)
BETA_SPAN = [48, 100, 100, 1, 1, 48, 1, 1, 1, 1, 1, 1, 1, 20]
NT = len(BETA_TARGETS)
BETA_SOURCES = 23                    # the shared sources (no Delta)
# PolycombBox target -> Beta target (None: no counterpart)
TARGET_MAP = {0: 0, 1: 10, 3: 2, 5: 5, 7: 4, 9: 1, 12: 9, 13: 11}
MOD = 'polycombBetaMod'
import dump_presets                                               # noqa: E402  (PolycombBox's defaults, read from its source)
PB_DEFAULTS = dump_presets.defaults()
# PolycombBox map settings whose non-default values only its own map code can place (-> Custom offsets)
GEOMETRY = [('Skew', -1.0), ('Waves', 1.0), ('Num_Waves', 1.0), ('Symmetry', 0), ('Comb', 0.0), ('Pow', 0.0), ('Offset', 0.0), ('Span', 0.0),
            ('Degree_Offset', 0.0), ('Index_Quantize', 0.0), ('First', 1.0), ('Shape', 0), ('Bend', 1.0), ('Octave_Jump', 1.0),
            ('Root', 0.0), ('Roundness', 0.0), ('PW', 0.5), ('Invert', 0)]
SOURCES = [('SuperSaw', 9), ('White', 10), ('Dust', 11), ('Saw', 1), ('Tri', 3), ('Pulse', 2), ('Sine', 4), ('Imp', 7), ('Pink', 10)]


_v1 = None
def v1_kinds():
    """the version-1 map's keys and kinds (0 float, 1 int, 2 bool): what this converter writes before the migration"""
    global _v1
    if _v1 is None:
        _v1 = {w[0]: int(w[1]) for w in (l.split() for l in pitchlib.run('v1fields\n').strip().split('\n'))}
    return _v1


def first(v, d=0.0):
    if isinstance(v, list): return float(v[0]) if v else d
    if isinstance(v, bool): return 1.0 if v else 0.0
    return float(v) if isinstance(v, (int, float)) else d


def convert(snap):
    c = dict(snap.get('controls', snap))
    notes = []
    g = lambda k, d: first(c.get(k, d), d)
    on = lambda k, d=False: bool(c.get(k, d))
    sc = {}                          # SynthDef controls by sc name
    node = {}                        # node keys (Drone, Engine, Mod_Voices) and map settings
    voices = snap.get('voices') if isinstance(snap.get('voices'), int) else int(g('Voices', 16))
    if voices > 24: notes.append('Voices %d: 24 at most (the rest dropped)' % voices)
    n = max(1, min(24, voices))
    sc['voices'] = float(n)

    # ── engine switches and what the ensemble's voice has that PolycombBox has not: neutral ──
    node['Engine'] = 1; node['Mod_Voices'] = 1
    drone = on('Drone') or int(g('Env_Mode', g('Gate_Mode', 0))) == 2
    node['Drone'] = drone
    # gated: every voice its own gate and envelope (Voice Gates), the gate's level scaling it (Gate Level): PolycombBox's
    # PCAmp is env x (level (1 - Vel Sens) + velocity x Vel Sens), and its velocity is the level x 1, so Vel Sens is inaudible
    if not drone: sc.update(gatelevel=1, voicegates=1)
    sc.update(osckey=0, osclfo1=0, oscshape=0, ringamt=0, premod1=0, premod2=0, pretrem=0, combmixlfo1=0, combmixmod=0,
              combkey=0, postmod1=0, postmod2=0, postenv=0, postrnd=0, presatlfo1=0, posttremlfo1=0, fmamp=0, fmlfo2=0,
              mono1amt=0, mono2amt=0, osclfo2=0, comblfo2=0, viba=0, detune=0, combvib=0, sublevel=0, deltagain=0,
              oscsinevib=0, ampcurve=1, outgain=0, panlaw=3)

    # ── source(s): PolycombBox adds its oscillators, each x its level, then x Osc Amp ──
    levels = [(g(k, 1.0 if k == 'Saw' else 0.0), k, w) for k, w in SOURCES]
    # PolycombBox's Saw without FM is SC's band-limited Saw.ar, half a +-1 ramp (renders: 6.0 dB below); with FM on it is
    # LFSaw (+-1, LeakDC): the ensemble's Saw (wave 0, band-limited) at half level / SawFM (wave 1) at full level
    if not on('FM_On'):
        levels = [((l * 0.5, k, 0) if k == 'Saw' else (l, k, w)) for l, k, w in levels]
    used = sorted([x for x in levels if x[0] > 1e-4], key=lambda x: -x[0])     # (the louder first; a tie keeps the list's order)
    lvl, key, wave = used[0] if used else (0.0, 'Saw', 1)
    if len(used) > 2: notes.append('%d sources (%s): the two loudest only (Source 2)' % (len(used), ', '.join(u[1] for u in used)))
    for u in used[:2]:
        if u[1] == 'Pink': notes.append('Pink noise: played as White')
    sc['oscwave'] = wave
    pw_of = {'SuperSaw': 2 * g('SS_Detune', 0.5) - 1, 'Dust': max(-1.0, min(0.0, g('Dust_Density', 0.0) / 10)),
             'Pulse': 2 * g('Pulse_Width', 0.5) - 1}
    if len(used) > 1:
        l2, key2, wave2 = used[1]
        sc.update(osc2on=1, osc2wave=wave2, osc2mix=l2 / (lvl + l2), osc2pitch=0)
        sc['osclevel'] = (lvl + l2) * g('Osc_Amp', 0.5)
        readers = [k for k in (key, key2) if k in pw_of]
        if len(readers) == 2 and abs(pw_of[readers[0]] - pw_of[readers[1]]) > 1e-6:
            notes.append('%s and %s both read PW (shared here): %s\'s' % (readers[0], readers[1], readers[0]))
        sc['oscpw'] = pw_of[readers[0]] if readers else 0.0
    else:
        sc['osclevel'] = lvl * g('Osc_Amp', 0.5)
        sc['oscpw'] = pw_of.get(key, 0.0)
    # ── FM ──
    sc['fmindex'] = g('FM_Amount', 0.2) if on('FM_On') else 0.0
    sc['fmratio'] = 12 * math.log2(max(0.0625, g('FM_Ratio', 1.0)))
    if on('FM_On') and abs(g('FM_Feedback', 0.0)) > 1e-6: notes.append('FM Feedback %.2f: not carried over' % g('FM_Feedback', 0))
    # ── filters ──
    def ftype(prefix_on, default_on, model, typ):
        if not on(prefix_on, default_on): return 6
        t = int(round(g(typ, 0))); return (19 if int(round(g(model, 0))) == 1 else 7) + max(0, min(11, t))
    sc['pretype'] = ftype('Filter_On', True, 'Filter_Model', 'Filter_Type')
    sc['precut'] = g('Cutoff', 100.0); sc['preres'] = min(1.0, g('Resonance', 0.3))
    if abs(g('Key_Track', 0.0)) > 1e-6: notes.append('Key Track: not carried over')
    sc['posttype'] = ftype('Post_Filter_On', False, 'Post_Filter_Model', 'Post_Type')
    sc['cut'] = max(0.0, min(1.0, (g('Post_Cutoff', 130.0) - 20) / 100)); sc['postres'] = g('Post_Resonance', 0.0)
    # ── comb ──
    model = int(round(g('Resonator_Model', 0)))
    if model != 0: notes.append('Resonator Model %d: played as Classic' % model)
    sc.update(combtype=2, mixlaw=0, combextra=0, combdc=0, combfb=g('Comb_Feedback', 0.7), combsat=g('Comb_Sat_Level', 12.0))
    if on('Comb_On'): sc.update(combpostsat=2, combmix=g('Comb_Mix', 1.0))
    else: sc.update(combpostsat=0, combmix=0)
    sc['combdamp'] = max(0.0, min(0.99, g('Comb_Damp', 0.0)))                  # (PCCombR's damp, the same UGen input)
    sc['combowndet'] = max(0.0, min(1.0, g('Comb_Detune', 0.0)))               # (its own draw per voice, once)
    if on('Ring_On') and g('Ring_Mix', 1.0) > 1e-6: notes.append('Ring modulator: not carried over')
    # the Sub (PCSub): Sub Law PolycombBox
    if on('Sub_On') and g('Sub_Level', 0.25) > 1e-6:
        sc.update(sublaw=1, sublevel=g('Sub_Level', 0.25), subtrans=g('Sub_Transpose', -12.0) + g('Sub_Fine_Tune', 0.0),
                  subatk=max(0.001, g('Sub_Attack', 0.01)), subdec=max(0.001, g('Sub_Decay', 0.5)), subsus=g('Sub_Sustain', 1.0),
                  subrel=max(0.001, g('Sub_Release', 0.5)), subca=g('Sub_Attack_Curve', -4.0), subcd=g('Sub_Decay_Curve', -4.0),
                  subcr=g('Sub_Release_Curve', -4.0), subvelsens=g('Vel_Sens', 0.5))
        if g('Sub_Vib_Amount', 0.0) > 1e-6: notes.append('Sub vibrato: not carried over')
    # ── shaper ──
    if on('Shaper_On'): sc.update(shaper=1, drive=g('Drive', 1.0), shapermix=g('Shaper_Mix', 1.0))
    else: sc.update(shaper=2)
    # ── tremolo ──
    sc.update(tremlaw=1, posttrem=g('Trem_Depth', 0.0), posttremrate=g('Trem_Rate', 5.0), tremrand=g('Trem_Rate_Random', 0.0),
              tremround=g('Trem_Roundness', 1.0))
    # ── spread ──
    if int(g('Placement', 0)) != 0 or abs(g('Spread_Center', 0.0)) > 1e-6: notes.append('Placement / Spread Center: played as an even spread')
    sc['stereo'] = g('Spread', 1.0)
    # ── amp: PolycombBox's Env.adsr (Amp Law PolycombBox: times in seconds, its curves) ──
    sc.update(velocity=127, amplaw=1, attack=max(0.001, g('Amp_Attack', 0.01)), decay=max(0.001, g('Amp_Decay', 0.3)),
              sustain=g('Amp_Sustain', 0.8), release=max(0.001, g('Amp_Release', 1.0)), level=0.8,
              ampca=max(-12.0, min(12.0, g('Amp_Attack_Curve', -4.0))), ampcd=max(-12.0, min(12.0, g('Amp_Decay_Curve', -4.0))),
              ampcr=max(-12.0, min(12.0, g('Amp_Release_Curve', -4.0))))

    # ── pitch: the map ──
    m = {'Pitch_Law': 0, 'Pitch_Steps': 1, 'Pitch_Vibrato_Law': 1, 'Pitch_Detune_Once': True}
    external = on('Pitch_External', True)
    for P in ('Osc_Map_', 'Comb_Map_'):
        m.update({P + 'Random': 0.0, P + 'Random_Clock': False, P + 'Oct_Random': 0.0, P + 'Oct_Start': 0.0, P + 'Oct_Clock': False,
                  P + 'Oct_Each': False, P + 'On_Note': False, P + 'Key_Random': 0.0, P + 'Key_Start': 0.0, P + 'Key_Clock': False,
                  P + 'Tr_Random': 0.0, P + 'Tr_Clock': False, P + 'Glide': 0.0001, P + 'Detune_Clock': False, P + 'Detune_Wide': 0.0,
                  P + 'Follows': False, P + 'Reverse': False, P + 'Group': 0.0, P + 'Waves': 1.0, P + 'Shape': 0, P + 'Bend': 1.0,
                  P + 'Round': 0.0, P + 'First_Lower': 0.0, P + 'Root': 0.0, P + 'Inversion': 0.0})
    transpose = 0.0
    custom, follow = [], False
    if external:
        for P in ('Osc_Map_', 'Comb_Map_'): m[P + 'Notes'] = 3
        m['Pitch_Extra_Voices'] = 2 if on('Expand_Pitches') else 1
        mapping = dict(kind='played')
    else:
        mode = int(round(g('Osc_Map_Mode', 0))); step = g('Osc_Map_Interval', 3.0); cs = int(round(g('Osc_Map_Cycle_Shift', 0)))
        rnd = g('Osc_Map_Index_Random', 0.0)
        transpose = g('Osc_Map_Transpose', 0.0)
        # the map's geometry beyond Interval / Cycle Shift / Table / Harmonic base (Span, First, Scramble, Tones, the resonators'
        # own map ...): the voices' notes as PolycombBox's own code makes them (its map helper) become Custom offsets (below)
        for P in ('Osc_Map_', 'Comb_Map_'):
            if P == 'Comb_Map_' and not on('Comb_Map_On'): continue
            for k, d0 in GEOMETRY:
                d = first(PB_DEFAULTS.get(P + k, d0), d0)
                if (P + k) in c and abs(g(P + k, d) - d) > 1e-6: custom.append('%s%s %g' % (P, k, g(P + k, d)))
            if int(round(g(P + 'Mode', 0))) == 2: custom.append(P + 'Mode Tones')
        if on('Scramble'): custom.append('Scramble')
        if on('Comb_Map_On'): custom.append('the resonators\' own map')
        if on('Osc_Map_Follow_Input') and int(round(g('Osc_Map_Mode', 0))) in (1, 3):
            follow = True                              # (Table: Follow Input; Harmonic ignores it, as PolycombBox)
            if int(round(g('Osc_Map_Mode', 0))) == 3: follow = False
        elif on('Osc_Map_Follow_Input'): notes.append('Follow Input on a %s map: played with its own scale' % ['Semitones', '', 'Tones'][int(round(g('Osc_Map_Mode', 0)))])
        if rnd > 0 or follow: custom = []              # (moving maps stay on the law)
        if mode == 3:                                  # harmonic series: harmonic Interval x (voice + Cycle Shift)
            if cs != 1 and not custom and not rnd: custom.append('Harmonic with Cycle Shift %d' % cs)
            for P in ('Osc_Map_', 'Comb_Map_'):
                m.update({P + 'Notes': 1, P + 'Rules': 1, P + 'Base': g('Osc_Map_Harmonic_Base', 36.0), P + 'Step': step, P + 'Shift': 0.0,
                          P + 'Octave': 0.0})
            mapping = dict(kind='harmonic', base=g('Osc_Map_Harmonic_Base', 36.0), step=step)
        else:
            if mode == 1:                              # a table: degrees, an octave each time round
                table = [int(round(x)) for x in (c.get('Osc_Map_Table') or list(range(12)))]
                mask = 0
                for x in table: mask |= 1 << (x % 12)
                if sorted(set(x % 12 for x in table)) != table: notes.append('map table %s: written as the scale %s' % (table, bin(mask)))
                scale = (62, mask)                     # User
            else:
                if mode == 2: notes.append('Tones map: played as semitones (no snap)')
                scale = (8, 4095)                      # Chromatic
            st, r = step, rnd
            if rnd >= (n - 1) * max(step, 1e-6) - 1e-6 and rnd > 0:
                st, r = 0.0, rnd                       # the random index spreads over the whole range: a random step each
                notes.append('Index Random %g: each voice a random step 0 .. %g (statistically as PolycombBox)' % (rnd, rnd))
            elif rnd > 0: notes.append('Index Random %g: added to the steps (PolycombBox mixes it in)' % rnd)
            for P in ('Osc_Map_', 'Comb_Map_'):
                m.update({P + 'Notes': 0, P + 'Rules': 0, P + 'Scale': scale[0], P + 'User': scale[1], P + 'Step': st,
                          P + 'Shift': step * cs, P + 'Octave': 5.0, P + 'Random': r})
            mapping = dict(kind='steps', scale=scale, step=st, shift=step * cs, random=r)
    # the voices' own tuning (PolycombBox's map Transpose / Fine Tune, around 60), the same on the resonators (they follow)
    fine = g('Osc_Map_Fine_Tune', 0.0)
    octs = math.trunc(transpose / 12) if abs(transpose) > 12 else 0
    sc.update(oscpitch=transpose - 12 * octs, oscoct8=octs, oscfine=fine, combpitch=transpose - 12 * octs, comboct8=octs, combfine=fine)
    if any(abs(x) > 1e-6 for x in (c.get('Transpose') or [0])) if isinstance(c.get('Transpose'), list) else abs(g('Transpose', 0)) > 1e-6:
        node['Transpose'] = g('Transpose', 0.0)
    # the resonators' tuning after the oscillators' notes (PolycombBox: Comb Pitch (played pitches) + Comb Map Transpose / Fine
    # Tune + Comb Transpose, when they follow the voice's note; Comb Mode "fixed" with played pitches: not here)
    cshift = g('Comb_Map_Transpose', 0.0) + g('Comb_Map_Fine_Tune', 0.0) + g('Comb_Transpose', 0.0)
    if external:
        cshift += g('Comb_Pitch', 0.0)
        if int(round(g('Comb_Mode', 0))) == 1: notes.append('Comb Mode fixed note with played pitches: the resonators follow the notes here')
    if abs(cshift) > 1e-6 and not (on('Comb_Map_On') and not external):
        ct = transpose + cshift
        co = math.trunc(ct / 12) if abs(ct) > 12 else 0
        cw = ct - 12 * co
        cf = cw - max(-12.0, min(12.0, round(cw))) if abs(cw - round(cw)) > 1e-6 else 0.0
        sc.update(combpitch=cw - cf, comboct8=co, combfine=fine + cf)
    # motion
    det = g('Detune', 0.0)
    sc.update(oscdet=min(1.0, det), combdet=min(1.0, det), oscvib=g('Vib_Amount', 0.0), oscvibrate=g('Vib_Rate', 5.0))
    if det > 1: notes.append('Detune %.2f: 1 at most here' % det)
    m['Osc_Map_Vib_Random'] = g('Vib_Rate_Random', 0.0); m['Comb_Map_Vib_Random'] = g('Comb_Vib_Rate_Random', 0.0)
    m['Osc_Map_Voice_Glide'] = g('Glide', 0.0); m['Comb_Map_Voice_Glide'] = g('Comb_Glide', 0.0)
    if g('Comb_Vib_Amount', 0.0) > 1e-6:
        sc.update(combvib=g('Comb_Vib_Amount', 0.0), combvibrate=g('Comb_Vib_Rate', 5.0))

    # ── modulation ──
    out_ctl = {}
    for k, v in c.items():
        if k.startswith(('LFO', 'Env', 'Ext')) and k[3:4].isdigit():
            out_ctl[k] = v
    matrix = [float(x) for x in snap.get('matrix', [])]
    matrix = (matrix + [0.0] * (PB_SOURCES * 14))[:PB_SOURCES * 14]
    params = snap.get('params') if isinstance(snap.get('params'), list) else []
    if not any(isinstance(p, dict) and p.get('key') == '@span' for p in params):
        for t in range(14):
            if PB_LEGACY[t] != PB_RANGE[t]:
                k = PB_LEGACY[t] / PB_RANGE[t]
                for s in range(PB_SOURCES): matrix[s * 14 + t] = max(-1.0, min(1.0, matrix[s * 14 + t] * k))
    lfos = max(1, min(8, int(snap.get('lfos', 2))))
    bip = [0] * (PB_SOURCES * 14)
    for s in range(8):
        for t in range(14):
            if abs(matrix[s * 14 + t]) > 1e-4: bip[s * 14 + t] = 1
    for p in params:
        if isinstance(p, dict) and p.get('key') == '@routes':
            bip = [0] * len(bip)
            for i in p.get('bipolar', []) or []:
                if isinstance(i, int) and 0 <= i < len(bip): bip[i] = 1
    bm = [0.0] * (BETA_SOURCES * NT); bbip = []
    for s in range(PB_SOURCES):
        for t in range(14):
            a = matrix[s * 14 + t]
            if abs(a) <= 1e-4: continue
            if s >= BETA_SOURCES: notes.append('route Delta -> %s: no Delta source here' % PB_TARGETS[t]); continue
            u = TARGET_MAP.get(t)
            if u is None: notes.append('route source %d -> %s: no such target here' % (s, PB_TARGETS[t])); continue
            v = a * PB_RANGE[t] / BETA_SPAN[u]
            if abs(v) > 1: notes.append('route source %d -> %s: amount %.3f clipped to 1' % (s, BETA_TARGETS[u], v)); v = max(-1.0, min(1.0, v))
            bm[s * NT + u] = v
            if bip[s * 14 + t]: bbip.append(s * NT + u)
    # "Modulate with" (per voice, from C++ in PolycombBox): Trem Depth / Trem Rate become matrix cells (unipolar)
    for p in params:
        if not isinstance(p, dict) or str(p.get('key', '')).startswith('@'): continue
        key = p['key']; u = {'Trem_Depth': 12, 'Trem_Rate': 13}.get(key)
        if u is None: notes.append('"Modulate with" on %s: not carried over' % key); continue
        base = first(p.get('base', [0.0]))
        if key == 'Trem_Depth': sc['posttrem'] = base
        else: sc['posttremrate'] = base
        for s, a in (p.get('amounts') or {}).items():
            s = int(s); scale = 1.0 if u == 12 else 20.0
            bm[s * NT + u] = max(-1.0, min(1.0, float(a) * scale / BETA_RANGE[u]))
            if int(s) in (p.get('bipolar') or []): bbip.append(s * NT + u)
    out_ctl[MOD + 'Matrix'] = bm
    out_ctl[MOD + 'Lfos'] = lfos
    out_ctl[MOD + 'Envs'] = max(0, min(4, int(snap.get('envs', 0))))
    out_ctl[MOD + 'Exts'] = max(0, min(8, int(snap.get('exts', 0))))
    out_ctl[MOD + 'Params'] = [{'key': '@routes', 'pol': 1, 'bipolar': sorted(set(bbip))}, {'key': '@span'}]
    # ── effects: the same keys ──
    for k, v in c.items():
        if k.startswith(('EQ_', 'Reverb_', 'Echo_', 'Comp_')): out_ctl[k] = v
    if on('Blur_On'): notes.append('Blur: no such stage here')

    # ── the slot, by the node's keys ──
    by_sc = {x['sc']: x for x in bank.legacy_lfo_controls() + bank.sound_controls()}   # (the built-in LFO keys: migrated below)
    ctl = {}
    for k, v in sc.items():
        x = by_sc[k]
        ctl[x['key']] = int(round(v)) if x['mode'] == 'switch' else float(v)
    for k, v in node.items(): ctl[k] = v
    # (the map is written as a version-1 map, its Law and Rules, then migrated to the single law as the node does:
    # mapbanks.migrate_slot, the node's own C++ through pitch_native)
    kinds = v1_kinds()
    for k, v in m.items():
        kind = kinds[k]
        ctl[k] = bool(v) if kind == 2 else int(round(v)) if kind == 1 else float(v)
    ctl[mapbanks.MARKER] = 1
    if 'Transpose' in ctl: ctl['Transpose'] = float(ctl['Transpose'])
    fxkeys = {x['key'] for x in bank.controls() if x.get('fx')}
    for k, v in out_ctl.items():
        if k.startswith(('EQ_', 'Reverb_', 'Echo_', 'Comp_')) and k not in fxkeys: notes.append('%s: no such effect control here' % k); continue
        ctl[k] = v
    name = str(snap.get('name', 'PolycombBox sound'))
    ctl = mapbanks.migrate_slot(ctl)                 # (the single law: Pitch_Map_Version 2)
    if follow:                                       # Follow Input (scale steps over the held notes)
        ctl['Osc_Map_Follow_Input'] = True; ctl['Comb_Map_Follow_Input'] = True
    if custom:
        # Custom: each voice's note at a played 60 from PolycombBox's own map code (preset_null_test's helper: its migration,
        # control steps, map, scramble), as offsets over 60 (Scale steps, Chromatic, Octave 5, every step 0); the resonators
        # likewise from its resonator pitches (its own map, or the oscillators' + the Comb Map Transpose / Fine Tune)
        import preset_null_test as PNT
        prep = PNT.prepare([('x', {'controls': c, 'voices': n})], n, 60.0)[0]
        for P, key in (('Osc_Map_', 'osc'), ('Comb_Map_', 'res')):
            pit = [float(x) for x in prep[key]][:n]
            ctl.update({P + 'Notes': 0, P + 'Scale': 8, P + 'Shape': 3, P + 'Step': 1.0, P + 'Shift': 0.0, P + 'Octave': 5.0, P + 'Root': 0.0,
                        P + 'Random': 0.0, P + 'Waves': 1.0, P + 'Reverse': False, P + 'Group': 0.0, P + 'Key_Follow': 1.0, P + 'Lowest': 0.0,
                        P + 'Round': 0.0, P + 'Custom': [0.0] * 24, P + 'Offsets': [p - 60.0 for p in pit] + [0.0] * (24 - len(pit))})
        ctl['Comb_Map_Follow_Osc'] = False
        for x in ('Osc_Pitch', 'Osc_Octave', 'Osc_Fine', 'Comb_Pitch', 'Comb_Octave', 'Comb_Fine'): ctl[x] = 0.0
        if on('Comb_Map_On'): ctl['Comb_Detune'] = 0.0      # (its own map: no share of the oscillators' detune draw)
        notes.append('map geometry (%s): exact, as Custom offsets' % ', '.join(custom))
    # PolycombBox's comb never goes below 20 Hz (PCCombR: midicps.clip(20, 20000)): the resonators' Lowest note there (and the
    # oscillators' when the resonators follow them, as they then take the oscillators' Lowest note)
    LOW20 = 12 * math.log2(20.0 / 440.0) + 69
    ctl['Comb_Map_Lowest'] = LOW20
    if ctl.get('Comb_Map_Follow_Osc'): ctl['Osc_Map_Lowest'] = max(float(ctl.get('Osc_Map_Lowest', 0.0)), LOW20)
    ctl, _ = lfobanks.migrate(ctl)                   # (the node's LFO format: LFO_Version 2)
    return {'name': name, 'importNote': 'PolycombBox "%s" (Engine PolycombBox)' % name, 'controls': ctl,
            '_mapping': mapping}, notes


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--src', default=str(PB_BANK)); ap.add_argument('--out', default=str(APP_BANKS)); ap.add_argument('--name', default='Santi')
    ap.add_argument('--print')
    ap.add_argument('--all', action='store_true', help='every PolycombBox sound of the app (census.py: SANTI_1, Presets/, the nodes saved in patches)')
    a = ap.parse_args()
    if a.all:
        import importlib.util as iu        # (this folder's census.py: another census module is on the path)
        sp = iu.spec_from_file_location('census_santi1', str(HERE / 'census.py')); census = iu.module_from_spec(sp); sp.loader.exec_module(census)
        snaps = []
        for name, s in census.snaps():
            short = name.replace('patch/', '').replace('/SC_polycombBox_', ' #').replace('.json', '')
            snaps.append(dict(s, name=short[-60:]))
    else:
        snaps = [s for s in json.load(open(a.src))['slots'] if isinstance(s, dict)]
    slots = []
    for s in snaps:
        slot, notes = convert(s)
        slot.pop('_mapping')
        if a.print and s['name'] == a.print: print(json.dumps(slot, indent=1)); return
        print('%-14s %s' % (s['name'], '; '.join(notes) if notes else 'exact mapping'))
        slots.append(slot)
    if a.print: return
    # (bank.write_bank does not take the shared modulation's own keys LFO1_... : the file is written here, then checked as
    # the node reads it)
    os.makedirs(a.out, exist_ok=True)
    path = os.path.join(a.out, a.name + '.json')
    doc = {'snapshotBank': 1, 'active': -1, 'slots': [dict({'name': s['name'], 'importNote': s['importNote']}, **s['controls']) for s in slots]}
    with open(path + '.tmp', 'w') as f:
        json.dump(doc, f, indent=4); f.write('\n')
    os.replace(path + '.tmp', path)
    print('wrote', path)
    check = bank.check_bank(path)
    print('check_bank:', check or 'fine')


if __name__ == '__main__':
    main()
