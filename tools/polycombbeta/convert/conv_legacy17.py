"""PolyComb 1.7 -> PolycombBetaBox: the voice, the modulators and the pitch law of a preset made with the OLDER
ensemble PolyComb_1.7.ens, played as 1.7 played it (the SynthDef's LEGACY options and its 1.7 pitch law).

    convert(values, tables=None, extras=None) -> {SynthDef control name: value}
    presets()                                 -> the 256 presets of legacy_presets.json, ready for convert:
                                                 {"<bank>/<slot>": {name, source, era, values, tables, extras, level}}

`values` is one preset's 1.7 control values by hierarchy path, in the controls' own units, as in
ens/spec/legacy_values.json ("controls" of a preset whose "file" is "pc17": 'Comb_oscillator/Fader#125': 1.01, ...).
`tables`: {"osc": [12 values], "reso": [12 values]}, the preset's two Manual tables (needed when a set is in Manual
mode). `extras`: {module id: value} of the controls made after 1.7 that the presets SELECTED 82-127 store (era B':
the 1.7 structure with rndm detune, pitch Quantize, POST rndm, and from SELECTED 121 on Voices, the comb macro
without the post Saturator and one sample longer, Volume, fine, the LFO 1 share: ens/spec/era_bc.md).
None = the snapshot does not store the control: it takes its neutral value (NEUTRAL below; the project's rule: a
control newer than the preset is off, as when the preset was made). A stored value is used as stored, also where it
is a copy made when the control was created (RingMod "detn" holds the oscillator's "det" in most presets): that is
what 1.7 plays. (The presets of bank 2018 made with PolyComb 6 / 7: conv_legacy67.)

Covered: source (1.7's own entries: its "Saw" is the FM cell's = SawFM here, "2 Saws", Geiger regularity = PWm),
shaper, FM, RingMod, PRE-CUT, POST-CUT (envelope, LFO 2, D>C), the 1.7 comb loop (Feed as the loop gain, Sat Lvl, the
Saturator after the mix, equal-power mix), LFO 1 into the saturator, the stereo panner, Amp, SubOSC, the oscillators'
sine vibrato, POLY LFO 1 / 2 (1.7's Pow, fixed smoothing, voice index from 0, Random-wave low-pass, AM per voice),
DELTA (D>C, D>P), MONO LFO 1 / 2 with 1.7's destinations, and the plain pitch amounts that are not part of the
pitch law (Global Pitch knob, vibrato, fine, Glide; per set: det, LFO 2 amount, Pitch). Everything of today's
ensemble that 1.7 has not is switched off (LFO 1 shares, key scaling, tremolos, Tr-Poly, Frndm, Gated, Damp2 ...).
The PITCH LAW (PITCH_LAW below: interval, transport, circular, bend, Tonal Mode, scale lists, harmonic base, the
12-note tables, Global Trans, gate trns): the SynthDef's Tonal Modes "Manual 1.7" / "Scales 1.7" / "Harmonic 1.7"
(oscmode / combmode 2, 3, 4), see pitch_law().

NOT covered here: EFFECTS (Reverb, Delay, Cabinet, Compressor, Parametric EQ, output gain): conv_fx17.py.
`uncovered(values)` lists them; `notes(values)` says what has no exact counterpart in a preset.

Laws: ens/spec/neutral_old.md (sections 3, 5, 7) and fx17.md; each legacy option was rendered on Reaktor 1.7 against
the SynthDef (ens/spec/leg17). Fader values go through Reaktor's quantization (fader_quant17.json: the 1.7 file's
own ranges, steps and rounding flags).

Found by rendering, beyond the spec: the comb's Crossfade is equal power; the panner folds a place beyond an output
back (no voice sits on an output); RingMod detunes by the oscillator's own detune draw; LFO 2's AM profile counts the
voices from 1 (LFO 1's from 0); the shaped Geiger at PWm -1 is a constant (0^0 = 1), so with RingMod the voice is
the RingMod's own wave; with Feed >= 1 the comb loop has two states (COMB_DC).
Not read: MONO LFO "Fader#22737" / "#24557" (the cycle's restart value: 0 in every preset that stores it), the POLY
LFOs' Voice Shift (see notes()).
"""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
_Q = None

CO = 'Comb_oscillator/'
OSC, FM, RING, PRE, POST = CO + 'Multi Osc/', CO + 'Multi Osc/FM/', CO + 'RingMod/', CO + 'PRE-CUT/', CO + 'POST-CUT/'
MAIN, RESO = CO + 'Main Oscillators/', CO + 'Resonators/'
P1, P2 = 'POLY LFO1 (oscillators amp)/', 'POLY LFO2 (oscillators freq)/'
M1, M2 = 'MONO LFO1/', 'MONO LFO2/'

# ── the controls of the 1.7 pitch law (pitch_law() reads them) ───────────────────────────────────────────────────────
PITCH_LAW = [
    MAIN + 'interval#294', MAIN + 'transport#315', MAIN + 'Linear/circular#3967', MAIN + 'Fader#31693',
    MAIN + 'Tonal Mode/Switch#7201', MAIN + 'Tonal Mode/List#7212', MAIN + 'Tonal Mode/Scales/List#7192',
    MAIN + 'Tonal Mode//Fader#7208',
    RESO + 'interval#172', RESO + 'transport#192', RESO + 'Linear/circular#3992', RESO + 'Fader#32580',
    RESO + 'Tonal Mode/Switch#7297', RESO + 'Tonal Mode/List#7307', RESO + 'Tonal Mode/Scales/List#7293',
    RESO + 'Tonal Mode//Fader#7303',
    'Fader#17835',      # Global Trans
    'Button#18498',     # gate trns: the played note goes to Trans instead of Pitch
    # and the two 12-note Manual tables ("tables" of the preset in legacy_values.json)
]
EFFECT_PREFIXES = ('Reverb/', 'Delay/', 'Cabinet/', 'Compressor/', 'Parametric EQ/')
EFFECT_PATHS = ['Fader#20698']      # output gain 1..10
# Notes:
#  - in the 1.7 Tonal Modes the SynthDef's Mapping, sequencers and clocks are not in the path; their controls keep
#    their defaults. The detune is 1.7's own sequence of draws (the SynthDef has its table), the same for a voice's
#    oscillator, resonator and RingMod (measured on 1.7).
#  - MONO LFO "transport" (dest 4) reaches only the oscillators' index in 1.7 (+ 24 x LFO, once) and "interval"
#    (dest 5) only the oscillators' interval (+ 12 x LFO): the SynthDef does that for a set in a 1.7 Tonal Mode.
#  - "D>P" (oscdelta, combdelta) is a modulation of the pitch, not part of the law.

# ── neutral values of controls a 1.7 snapshot may not store (ens/spec/neutral_17.json, and the off state of the rest) ──
NEUTRAL = {
    CO + 'Multi Osc/FM/Fader#15416': 0.0, CO + 'Multi Osc/FM/Fader#15399': 0.0,
    RING + 'Fader#27481': 0.0, RING + 'Fader#27478': 1.0, RING + 'Fader#27326': 0.0, RING + 'Fader#40089': 0.0,
    POST + 'Fader#36839': 0.0, MAIN + 'Fader#35575': 0.0, RESO + 'Fader#36842': 0.0,
    'DELTA/Fader#36845': 0.0, 'DELTA/Fader#36846': 0.0, 'DELTA/Velocity / Acceleration/Fader#35495': 0.0,
    'DELTA/Velocity / Acceleration/Fader#35483': 1000.0,
    P1 + '/Fader#33743': 0.0, P2 + '/Fader#34525': 0.0,
    P1 + 'v-1/Fader#10148': 0.0, P2 + 'v-1/Fader#10458': 0.0, P1 + 'v-1/Fader#8588': 80.0, P2 + 'v-1/Fader#9025': 80.0,
    P1 + 'v-1/Fader#8579': 80.0, P2 + 'v-1/Fader#9023': 80.0, P1 + 'LFO/Fader#7969': 0.0, P2 + 'LFO/Fader#7968': 0.0,
    P1 + 'LFO/Fader#9913': 0.0, P2 + 'LFO/Fader#10456': 0.0,
    'Amp/Fader#7975': 1.0, 'Amp/Fader#21444': 1.0, 'Fader#15427': 0.0,
    'Fader#24477': 0.0, 'Glide#25052': 60.0, M1 + 'Fader#22726': 0.0, M2 + 'Fader#24547': 0.0,
    MAIN + 'Fader#31693': 1.0, RESO + 'Fader#32580': 1.0, 'Fader#17835': 0.0, 'Button#18498': 0,      # bend, Global Trans, gate trns
    'SubOSC/Fader#40067': 0.0, 'SubOSC/Fader#40070': 1.0, 'SubOSC/Fader#40086': 0.0,
}

# Wave Lists (poly and mono): entry id -> the SynthDef's wave (Saw, Saw Down, Pulse, Triangle, Sine, Random, Brown)
WAVES = {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 10: 6, 11: 6}      # 11 "jumps" (mono; no 1.7 preset): Brown, the nearest
# Source Switch#104 of 1.7: Saw (the FM cell's) | 2 Saws | Pulse | Triangle | Sine | Noise | Geiger | Impulse
SOURCES = {1: 1, 2: 8, 3: 2, 4: 3, 5: 4, 6: 5, 7: 6, 8: 7}
# MONO LFO "send to" of 1.7: entry id -> (mono1dest, mono2dest). 8 ringmod, 10 / 11 LFO AM ph are alive in 1.7.
DESTS = {1: (0, 0), 2: (1, 1), 3: (2, 2), 4: (3, 3), 5: (4, 4), 6: (5, 5), 7: (6, 6), 8: (10, 9), 9: (7, 7),
         10: (11, 10), 11: (12, 11), 12: (8, 8)}
LFO1_SMOOTH = 1.0 / (8.1757989 * 2 ** (40 / 12.0))      # the fixed 1-pole at pitch 40 (82.41 Hz)
LFO2_SMOOTH = 1.0 / (8.1757989 * 2 ** (70 / 12.0))      # at pitch 70 (466.2 Hz)
VELOCITY = 96      # the sandglassdust project plays these presets at velocity 96
# Comb DC Block (Hz: a high-pass on what goes round the 1.7 comb loop; 1.7's loop has none).
# The loop multiplies a constant offset of the source (FM, RingMod at a whole ratio, Geiger) by 1 / (1 - Feed), and with
# Feed >= 1 it has two states: it howls at its pitch, or the constant takes it over and it only resonates, 7 dB to
# 50 dB quieter. Reaktor's sources are not exactly locked (its offsets drift), the SynthDef's are: with no block the
# SynthDef's loop holds more of the constant than Reaktor's. So:
#   - 0.05 Hz (0.3 cent at 55 Hz) keeps the constant out: the default (Feed < 1: stridence -3.2 dB without it, 0.0 with);
#   - Feed >= 1 with the comb in the path: which state a preset is in after a fresh load was read off Reaktor 1.7 for
#     each of the 80 such presets, and the block (0 or 0.05) is the one whose level is nearer (comb_dc17.json, made by
#     ens/spec/law17/calib_dc.py: 0 for 67 of them; e.g. "fluster" +7.3 dB with the block, +1.1 dB without; "roads"
#     and "microtonal resonators" are held at the constant in Reaktor: -64 dB, and so here). presets() gives it.
COMB_DC = 0.05

# ── the pitch law ───────────────────────────────────────────────────────────────────────────────────────────────────
# Tonal Mode Switch#7201 / #7297 of 1.7: 1 Manual, 2 Scales, 3 harmonic -> the SynthDef's oscmode / combmode
MODES = {1: 2, 2: 3, 3: 4}
# Scales List#7192 / #7293 (the Scale Fitter's entries the presets use; offsets measured on 1.7) -> the SynthDef's row
FIT = {1: 'Chromatic', 2: 'Fit Ionian', 3: 'Fit Aeolian', 4: 'Fit Dorian', 6: 'Fit Lydian', 11: 'Fit Maj Pent',
       12: 'Fit Min Pent', 13: 'Fit Japan', 15: 'Fit Whole Tone', 16: 'Fit Dim', 20: 'Fit Octave'}
SCD = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(HERE))), 'synthdefs', 'Source', 'Special', 'polycombbetabox.scd')
_ROWS = None
# per set: (SynthDef prefix, 1.7 macro, table key, control paths)
SETS = (('osc', MAIN, 'osc', dict(mode='Tonal Mode/Switch#7201', scale='Tonal Mode/Scales/List#7192', step='interval#294',
                                  circ='Linear/circular#3967', bend='Fader#31693', trans='transport#315', base='Tonal Mode//Fader#7208')),
        ('comb', RESO, 'reso', dict(mode='Tonal Mode/Switch#7297', scale='Tonal Mode/Scales/List#7293', step='interval#172',
                                    circ='Linear/circular#3992', bend='Fader#32580', trans='transport#192', base='Tonal Mode//Fader#7303')))
# Volume (PolyComb 6, Fader#50130 0..7): the Scanner's levels at the positions 0..7
VOLUME = (0.0, 0.05, 0.1, 0.2, 0.4, 0.7, 1.0, 1.0)


def rows():
    """{row name: index} of the SynthDef's Scale dropdown (read from the .scd: its option list is the table's rows).
    Since the pitch map (2026-12-25) the .scd has no \\oscscale dropdown: the same rows, in the same order, are the
    node's scaleNames (scPolycombBetaBoxData.h)."""
    global _ROWS
    if _ROWS is None:
        import re
        m = re.search(r'\\oscscale\s*,\s*\d+\s*,\s*1\s*,\s*"([^"]*)"', open(SCD).read())
        if m:
            names = m.group(1).split(':')
        else:
            data = os.path.join(os.path.dirname(SCD), '..', '..', '..', 'src', 'nodes', 'boxSynths', 'polycombBetaBox', 'scPolycombBetaBoxData.h')
            names = json.loads(re.search(r'scaleNames\s*=\s*R"PCBETA\((.*?)\)PCBETA"', open(data).read(), re.S).group(1))
        _ROWS = {name: i for i, name in enumerate(names)}
    return _ROWS


def manual_row(table):
    """The row of a preset's 12-value Manual table."""
    t = [int(round(x)) for x in table]
    if any(abs(a - b) > 1e-6 for a, b in zip(t, table)):
        raise KeyError('Manual table with fractions: %s' % (table,))
    if t == list(range(12)):
        return rows()['Chromatic']
    name = 'Man ' + ' '.join(str(x) for x in t)
    if name not in rows():
        raise KeyError('Manual table not in the SynthDef: %s' % name)
    return rows()[name]


def pitch_law(v, tables, out):
    """1.7's pitch sets -> the SynthDef's 1.7 Tonal Modes (law: ens/spec/neutral_old.md 3.8, old/legacy_pitch.py).
    Per set: Tonal Mode, interval -> Map Step, transport -> Trans (semitones), circular -> Map Wave Triangle, bend ->
    Map Bend, the harmonic base, and the table: the Scale Fitter's list entry (Scales) or the preset's own 12 values
    (Manual) as a row of Scale."""
    for name, sec, tkey, ids in SETS:
        mode = v.entry(sec + ids['mode'], 2)
        out[name + 'mode'] = MODES.get(mode, 3)
        out[name + 'step'] = v.f(sec + ids['step'])
        out[name + 'trans'] = v.f(sec + ids['trans'])
        out[name + 'mapwave'] = 1 if v.on(sec + ids['circ']) else 0
        out[name + 'mapbend'] = v.f(sec + ids['bend'], 1.0)
        out[name + 'base'] = v.f(sec + ids['base'], 60.0)
        out[name + 'quant'] = 0.0
        if mode == 1:
            out[name + 'scale'] = manual_row((tables or {}).get(tkey) or list(range(12)))
        elif mode == 2:
            entry = v.entry(sec + ids['scale'], 1)
            if entry not in FIT:
                raise KeyError('Scales list entry %d: its offsets were not measured' % entry)
            out[name + 'scale'] = rows()[FIT[entry]]
        else:
            out[name + 'scale'] = rows()['Chromatic']
    out['gtrans'] = v.f('Fader#17835')
    out['gatetrns'] = v.on('Button#18498')


def extras_of(out, extras, v):
    """Era B' (SELECTED 82-127): the controls made after 1.7, by module id (own units of the PolyComb 6 file)."""
    g = lambda i: extras.get(str(i), extras.get(i))
    r = lambda x, step: round(math.floor(x / step + 0.5) * step, 6)
    if g(42196) is not None: out['oscdetrnd'] = r(g(42196), 0.02)          # "rndm": added to det (the same draw)
    if g(42202) is not None: out['combdetrnd'] = r(g(42202), 0.02)
    if g(44105) is not None: out['oscquant'] = r(g(44105), 0.5)            # pitch Quantize
    if g(44170) is not None: out['combquant'] = r(g(44170), 0.5)
    if g(45633) is not None: out['postrnd'] = 1 if g(45633) > 0 else 0     # POST-CUT rndm
    if g(51427) is not None: out['oscfine'] = r(g(51427), 0.02)
    if g(51428) is not None: out['combfine'] = r(g(51428), 0.02)
    if g(53107) is not None: out['presatlfo1'] = r(g(53107), 0.1)          # LFO 1 share before the saturator
    if g(51426) is not None: out['deltapow'] = r(g(51426), 0.1)            # DELTA: (gain x speed / 4) ^ power
    if g(52966) is not None: out['deltalp'] = round(min(10.0, max(0.01, 10.0 - g(52966))), 4)      # and a low-pass at 10 - fader Hz
    if g(47742) is not None:                                               # from SELECTED 121 on (level L4):
        out['voices'] = max(1, min(24, int(math.floor(24.0 * r(g(47742), 0.001) + 0.5))))
        out['combextra'] = 1                                               #   the comb macro #50166: one sample longer,
        out['combpostsat'] = 0                                             #   no Saturator after the mix
        out['combsat'] = g(50177) if g(50177) is not None else 48.0
    gain = 1.0
    if g(50130) is not None:                                               # Volume: a Scanner over fixed levels
        pos = min(7.0, max(0.0, g(50130))); k = min(6, int(pos))
        gain = VOLUME[k] + (pos - k) * (VOLUME[k + 1] - VOLUME[k])
    return gain


def table():
    global _Q
    if _Q is None:
        _Q = json.load(open(os.path.join(HERE, 'fader_quant17.json')))
    return _Q


def quantize(props, v):
    """The value a 1.7 fader plays at the position that stands for v (as quant.py: flag 10 rounds to the step;
    flag 0 snaps the position to its grid, then floors to the step)."""
    lo, hi, step = props['lo'], props['hi'], props['step']
    if not step or props.get('flag') is None or hi == lo:
        return v
    norm = min(1.0, max(0.0, (v - lo) / (hi - lo)))
    if props['flag'] == 0 and props.get('grid'):
        g = lo + round(norm * props['grid']) / props['grid'] * (hi - lo)
        return round(lo + math.floor((g - lo) / step + 1e-6) * step, 6)
    return round(lo + math.floor((lo + norm * (hi - lo) - lo) / step + 0.5 + 1e-6) * step, 6)


class Values:
    def __init__(self, values):
        self.v = values
        self.neutral_used = []

    def raw(self, path, default=None):
        x = self.v.get(path)
        if x is None:
            if path in NEUTRAL:
                self.neutral_used.append(path)
                return NEUTRAL[path]
            return default
        return x

    def stored(self, path):
        return self.v.get(path) is not None

    def f(self, path, default=0.0):
        """a fader, as Reaktor plays it"""
        x = self.raw(path, default)
        if x is None:
            return default
        props = table().get(path)
        if not props:
            return float(x)
        y = quantize(props, float(x))
        return round(y, 4 if (props.get('step') or 0) >= 0.0009 else 6) + 0.0      # (the steps are float32: 0.0099999998)

    def entry(self, path, default):
        x = self.raw(path, default)
        return default if x is None else int(round(x))

    def on(self, path):
        """a Button: 0.5 (or 1) when on"""
        return 1 if (self.raw(path, 0) or 0) > 0 else 0


def seconds(knob):
    """The ADSR time knobs (0..80): 1 ms * 10^(x / 20)."""
    return round(0.001 * 10 ** (knob / 20.0), 6)


def beats(v, div, mul):
    """Cycle length in beats: BPM/ over BPM* (both whole numbers once the faders have quantized them)."""
    d = max(1.0, round(v.f(div, 1.0)))
    m = max(1.0, float(int(v.f(mul, 1.0) + 1e-6)))
    return round(d / m, 6)


def spread(length):
    """The "Length" fader L (-1..1) -> cycles of phase across the voices: L + 1 up to 0, then round(1 + 15 L)."""
    return round(length + 1.0, 6) if length <= 0 else float(int(1.0 + 15.0 * length + 0.5))


def glide_seconds(p):
    """Glide knob P (a pitch: the 1-pole on the played note is at 8.1758 x 2^(P / 12) Hz) -> time constant, in the
    SynthDef's range."""
    return round(min(0.2, max(0.0005, 1.0 / (2 * math.pi * 8.1757989 * 2 ** (p / 12.0)))), 6)


def convert(values, tables=None, extras=None, combdc=None):
    """`combdc`: the Comb DC Block for this preset (presets() has the calibrated one for Feed >= 1); None: COMB_DC."""
    v = values if isinstance(values, Values) else Values(values)
    f = v.f
    out = {}

    # ── the 1.7 structure: legacy options on, today's additions off ──
    # combdc: see COMB_DC above (set at the end, once Feed and the loop are known)
    out.update(combtype=2, mixlaw=1, combpostsat=1, combextra=0, combdc=COMB_DC,      # the 1.7 loop, its Crossfade (equal power), its Saturator
               presatlfo1=1.0, panlaw=1, lfo1index=1,                              # LFO 1 into the saturator; stereo panner; LFO 1 counts from 0
               osclfo1=0.0, osckey=0.0, osclevel=1.0, fmlfo2=0.0,
               premod1=0.0, premod2=0.0, postmod1=0.0, postrnd=0,
               pretrem=0.0, pretremlfo1=0.0, posttrem=0.0, posttremlfo1=0.0,
               combmixlfo1=0.0, combmixmod=0.0, combkey=0.0, color=0.0, combgain=0.99, combshelf=-0.5,
               voices=24, lfo1rnd=0.0, lfo2rnd=0.0, lfo1gated=0,
               oscvib=0.0, combvib=0.0, oscdetrnd=0.0, combdetrnd=0.0, oscdettick=0, combdettick=0,
               oscoct8=0.0, comboct8=0.0, oscfine=0.0, combfine=0.0, transpose=0.0, bend=0.5, detune=0.0)

    # ── source, shaper, FM ──
    src = v.entry(OSC + 'Switch#104', 1)
    out['oscwave'] = SOURCES.get(src, 1)
    out['oscshape'] = 0 if v.entry(OSC + 'Switch#29388', 1) in (2, 3) else 1      # 2 Saws and Pulse pass direct, all others through x^y
    pw = f(OSC + 'Fader#15422')
    # the Geiger's "Rnd" is the PWm fader itself in 1.7 (today (PWm + 1) / 2); 1 = evenly spaced, 0 and below = random
    out['oscpw'] = round(2.0 * min(1.0, max(0.0, pw)) - 1.0, 6) if src == 7 else pw
    out['fmratio'] = f(FM + 'Fader#15399')
    out['fmamp'] = f(FM + 'Fader#15416')
    # ── RingMod ──
    out['ringamt'] = f(RING + 'Fader#27481')
    out['ringratio'] = f(RING + 'Fader#27478', 1.0)
    out['ringshape'] = f(RING + 'Fader#27326')
    out['ringdet'] = f(RING + 'Fader#40089')
    # ── PRE-CUT (no LFO in 1.7) ──
    out['pretype'] = min(5, max(0, v.entry(PRE + 'List#85', 3) - 1))               # ids 1..6 = hp2 bp2 lp2 bp4 bl4 lp4
    out['precut'] = f(PRE + 'Fader#83', 120.0)
    out['preres'] = f(PRE + 'Fader#84')
    # ── POST-CUT ──
    out['posttype'] = min(5, max(0, v.entry(POST + 'List#115', 3) - 1))
    out['cut'] = round((f(POST + 'Fader#128', 120.0) - 20.0) / 100.0, 6)
    out['postres'] = f(POST + 'Fader#114')
    out['postmod2'] = f(POST + 'Fader#553')
    out['postenv'] = f(POST + 'Fader#5425')
    out['postenva'] = seconds(f(POST + 'Fader#5417', 60.0))
    out['postenvd'] = seconds(f(POST + 'Fader#5418', 49.0))
    out['postenvs'] = f(POST + 'Fader#5419', 1.0)
    out['postenvr'] = seconds(f(POST + 'Fader#5420', 54.0))
    # ── comb loop: Feed is the loop gain (-1 .. 1.01), no LFO on the mix ──
    out['combfb'] = f(CO + 'Fader#125')
    out['combmix'] = f(CO + 'Fader#126')
    out['combsat'] = f(CO + 'Comb Filter/Sat Lvl#74', 48.0)
    # ── panner, Amp ──
    out['stereo'] = f('Fader#15427')
    out['attack'] = seconds(f('Amp/Fader#7233'))
    out['decay'] = seconds(f('Amp/Fader#7234'))
    out['sustain'] = f('Amp/Fader#7235', 1.0)
    out['release'] = seconds(f('Amp/Fader#7236'))
    out['level'] = f('Amp/Fader#7975', 1.0)
    out['ampcurve'] = max(0.1, f('Amp/Fader#21444', 1.0))
    out['velocity'] = VELOCITY
    # ── SubOSC ──
    out['sublevel'] = f('SubOSC/Fader#40067')
    out['suboct'] = f('SubOSC/Fader#40070', 1.0)
    out['subsemi'] = f('SubOSC/Fader#40086')

    # ── POLY LFO 1 / 2 ──
    for name, p, ids in (('lfo1', P1, dict(wave='LFO/List#6795', div='LFO/Fader#6909', mul='LFO/Fader#6907', length='LFO/freq ctrl/Length#6195',
                                           phrand='v-1/Fader#10148', symm='v-1/Fader#8588', wrap='v-1/Fader#8579', inv='v-1/Button#6920',
                                           phase='LFO/Fader#7969', sync='LFO/Switch#7222', pow='LFO/Fader#6208', width='LFO/Fader#6978',
                                           q='LFO/Fader#6210', scale='LFO/Fader#6212', offset='LFO/Fader#6214', rndlp='LFO/Fader#6990',
                                           am='/Fader#33743', amwave='/List#34510', amlen='/Fader#33734', amphase='/Fader#33736',
                                           ampow='/Fader#33738', aminv='/Button#34515')),
                         ('lfo2', P2, dict(wave='LFO/List#7056', div='LFO/Fader#7064', mul='LFO/Fader#7062', length='LFO/freq ctrl/Length#7026',
                                           phrand='v-1/Fader#10458', symm='v-1/Fader#9025', wrap='v-1/Fader#9023', inv='v-1/Button#7009',
                                           phase='LFO/Fader#7968', sync='LFO/Switch#7227', pow='LFO/Fader#7039', width='LFO/Fader#7069',
                                           q='LFO/Fader#7041', scale='LFO/Fader#7043', offset='LFO/Fader#7045', rndlp='LFO/Fader#7079',
                                           am='/Fader#34525', amwave='/List#34536', amlen='/Fader#33803', amphase='/Fader#33805',
                                           ampow='/Fader#34522', aminv='/Button#34540'))):
        c = {k: p + s for k, s in ids.items()}
        out[name + 'wave'] = WAVES.get(v.entry(c['wave'], 5), 4)
        out[name + 'beats'] = beats(v, c['div'], c['mul'])
        out[name + 'phase'] = f(c['phase'])
        out[name + 'sync'] = 1 if v.entry(c['sync'], -1) == 1 else 0           # Switch: 1 = gate sync, -1 = off
        out[name + 'spread'] = spread(f(c['length']))
        out[name + 'phrand'] = f(c['phrand'])
        out[name + 'symm'] = max(1.0, f(c['symm'], 80.0))
        if name == 'lfo2':
            out[name + 'wrap'] = max(1.0, f(c['wrap'], 80.0))
        out[name + 'inv'] = v.on(c['inv'])
        out[name + 'width'] = f(c['width'])
        out[name + 'exp'] = f(c['pow'], 1.0)                                    # 1.7: the exponent itself, 0..10, on both LFOs
        out[name + 'scale'] = f(c['scale'], 1.0)
        out[name + 'offset'] = f(c['offset'])
        out[name + 'rndlp'] = min(9999.0, f(c['rndlp'], 9999.0))                          # the Random wave's low-pass at 1000 / this Hz (1: none to speak of)
        out[name + 'am'] = f(c['am'])
        out[name + 'amwave'] = min(3, max(0, v.entry(c['amwave'], 1) - 1))      # ids 1..4 = sine, saw, saw down, gate
        out[name + 'amlen'] = f(c['amlen'], 1.0)
        out[name + 'amphase'] = f(c['amphase'])
        out[name + 'ampow'] = f(c['ampow'], 1.0)
        out[name + 'aminv'] = v.on(c['aminv'])
    out['lfo1smooth'] = round(LFO1_SMOOTH, 6)
    out['lfo2smooth'] = round(LFO2_SMOOTH, 6)
    # Q: LFO 1's fader is the step (0.0625 -> 16 steps), LFO 2's the number of steps
    q = f(P1 + 'LFO/Fader#6210')
    out['lfo1steps'] = round(1.0 / q, 6) if q > 0 else 0.0
    out['lfo2steps'] = f(P2 + 'LFO/Fader#7041')

    # ── DELTA (the POLY LFOs' speed) and where it goes ──
    out['deltalfo1'] = f('DELTA/Fader#36846')
    out['deltalfo2'] = f('DELTA/Fader#36845')
    out['deltatime'] = round(min(1.0, f('DELTA/Velocity / Acceleration/Fader#35483', 1000.0) / 1000.0), 6)
    out['deltagain'] = f('DELTA/Velocity / Acceleration/Fader#35495')
    out['postdelta'] = f(POST + 'Fader#36839')
    out['oscdelta'] = f(MAIN + 'Fader#35575')
    out['combdelta'] = f(RESO + 'Fader#36842')

    # ── MONO LFO 1 / 2 ──
    for k, (name, m, ids) in enumerate((('mono1', M1, dict(wave='List#22712', div='Fader#24474', mul='Fader#24472', width='Fader#22709', q='Fader#22741',
                                                             ease='Fader#22781', gate='Button#22732', amount='Fader#22726', dest='List#23570')),
                                         ('mono2', M2, dict(wave='List#24533', div='Fader#24608', mul='Fader#24606', width='Fader#24530', q='Fader#24561',
                                                             ease='Fader#24584', gate='Button#24552', amount='Fader#24547', dest='List#24602')))):
        c = {key: m + s for key, s in ids.items()}
        out[name + 'wave'] = WAVES.get(v.entry(c['wave'], 5), 4)
        out[name + 'beats'] = beats(v, c['div'], c['mul'])
        out[name + 'width'] = f(c['width'])
        out[name + 'steps'] = f(c['q'])
        out[name + 'ease'] = f(c['ease'])
        out[name + 'gate'] = v.on(c['gate'])
        out[name + 'amt'] = f(c['amount'])
        out[name + 'dest'] = DESTS.get(v.entry(c['dest'], 1), (0, 0))[k]

    # ── pitch: the knobs 1.7 shares with the SynthDef (the law itself: second pass) ──
    out['gpitch'] = f('Fader#277')
    out['viba'] = f('Fader#279')
    out['vibf'] = round(min(1.0, max(0.0, (f('Fader#280', 0.0625) - 0.0625) / 15.9375)), 6)
    out['fine'] = round((f('Fader#24477') + 1.0) / 2.0, 6)
    out['glide'] = glide_seconds(f('Glide#25052', 60.0))
    out['oscsinevib'] = f(MAIN + 'Fader#12055')          # the oscillators' sine vibrato
    out['oscsinevibrate'] = f(MAIN + 'Fader#12056', 6.0)
    out['oscdet'] = f(MAIN + 'Fader#327')
    out['combdet'] = f(RESO + 'Fader#250')
    out['osclfo2'] = f(MAIN + 'Fader#463')
    out['comblfo2'] = f(RESO + 'Fader#467')
    out['oscpitch'] = f(MAIN + 'Fader#4446')
    out['combpitch'] = f(RESO + 'Fader#4445')
    # ── the pitch law ──
    pitch_law(v, tables, out)
    # ── era B': what came after 1.7 ──
    if extras:
        gain = extras_of(out, extras, v)
        if gain != 1.0:      # Volume: a gain after everything; Amp is (envelope x level) ^ curve
            out['level'] = round(out['level'] * max(gain, 1e-4) ** (1.0 / out['ampcurve']), 6)
    if combdc is not None:
        out['combdc'] = float(combdc)
    return {k: (x + 0.0 if isinstance(x, float) else x) for k, x in out.items()}      # (no -0.0)


_PRESETS = None


def presets():
    """legacy_presets.json as convert() wants it: {"<bank>/<slot>": {name, source, era, level, values (by 1.7 hierarchy
    path), tables, extras}} for the 256 presets made with the 1.7 structure (era A: PolyComb_1.7.ens; era B': SELECTED
    82-127 from PolyComb 6). `eras()` gives the era of all 352. combdc: the calibrated Comb DC
    Block (None: convert's own rule), comb_state: its measurement (comb_dc17.json)."""
    global _PRESETS
    if _PRESETS is None:
        d = json.load(open(os.path.join(HERE, 'legacy_presets.json')))
        paths = d['paths']
        dcp = os.path.join(HERE, 'comb_dc17.json')
        dc = json.load(open(dcp))['presets'] if os.path.exists(dcp) else {}
        _PRESETS = {}
        eras_ = dict(d['eras'])
        added = _added()
        if added:     # the added presets (added_presets.json: bank 2018 slots 97 ..) made with the 1.7 structure
            if set(added['legacy']['presets']) & set(d['presets']):
                raise KeyError('added_presets.json repeats keys of legacy_presets.json')
            d['presets'].update(added['legacy']['presets'])
            eras_.update(added['legacy']['eras'])
        for key, p in d['presets'].items():
            _PRESETS[key] = dict(name=p['name'], source=p['source'], era=eras_[key], level=p.get('level'),
                                 values={paths[i]: x for i, x in p['values'].items() if i in paths},
                                 tables=p['tables'], extras=p.get('extras'),
                                 combdc=dc[key]['combdc'] if key in dc else None, comb_state=dc.get(key))
    return _PRESETS


def eras():
    """{"<bank>/<slot>": "A" | "B'" | "B" | "C" | "D"} for the 352 presets, and the added ones (added_presets.json)."""
    out = json.load(open(os.path.join(HERE, 'legacy_presets.json')))['eras']
    added = _added()
    if added:
        out.update(added['eras'])
    return out


def _added():
    """added_presets.json (None without it): presets added to bank 2018 from other ensemble files (keys "2018/96" ..)."""
    p = os.path.join(HERE, 'added_presets.json')
    return json.load(open(p)) if os.path.exists(p) else None


def uncovered(values):
    """{path: value} of the preset's controls this converter does not read: the effects (conv_fx17 reads them)."""
    return {p: x for p, x in values.items() if p in EFFECT_PATHS or p.startswith(EFFECT_PREFIXES)}


def notes(values, extras=None):
    """What a preset has that the SynthDef plays differently from 1.7 (a list of sentences)."""
    v = Values(values)
    out = []
    g = lambda p, d=0: (values.get(p) if values.get(p) is not None else d)
    if v.entry(OSC + 'Switch#104', 1) == 7 and g(OSC + 'Fader#15422') < 0:
        out.append('Geiger with PWm below 0: played as fully random (1.7 is about 1 dB denser there)')
    if g(CO + 'Fader#125') >= 1.0 and g(CO + 'Fader#126') > 0:
        out.append('Feed >= 1: the loop howls; level and pitch as 1.7, which partials win differs from run to run')
    for lfo, shift in ((P1, 'LFO/Fader#9913'), (P2, 'LFO/Fader#10456')):
        if g(lfo + shift) > 0:
            out.append(lfo.split(' (')[0] + ': Voice Shift %g has no counterpart' % g(lfo + shift))
    if g(P1 + 'v-1/Fader#8579', 80) < 24:
        out.append('POLY LFO1 "%%" %g below the number of voices: not in the SynthDef' % g(P1 + 'v-1/Fader#8579'))
    if g('Glide#25052', 60) < -29:
        out.append('Glide slower than the SynthDef allows (0.2 s)')
    return out


if __name__ == '__main__':
    import sys
    want = sys.argv[1:] or None
    count = {}
    for key, p in presets().items():
        if want and key not in want:
            continue
        c = convert(p['values'], p['tables'], p['extras'], p['combdc'])
        count[p['era']] = count.get(p['era'], 0) + 1
        if want:
            print(key, p['name'], '|', p['source'], p['level'] or '')
            for k in sorted(c):
                print('  %-16s %s' % (k, c[k]))
            for n in notes(p['values'], p['extras']):
                print('  note:', n)
    print('converted:', ', '.join('era %s %d' % (e, n) for e, n in sorted(count.items())))
