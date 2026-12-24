#!/usr/bin/env python3
"""What a Reaktor PolyComb ensemble plays (ensemble_played.py) as PolyCombBox controls.

    to_box(preset, schema, channels=2, master=0.8, staging='post', resonator_model='classic') -> (slot, report)

`preset`: ensemble_played's (params in the ensemble's own vocabulary, fx, gain_dB, era ...); `schema`: the node's
controls (import_ensemble.controls_from_source()). The slot is a bank slot of the node; the report says what was
done: the voices' pitches, the level staging, the values that did not fit a control's range ("clipped") and the
ensemble behaviours this instrument cannot express ("limits": code + sentence; LIMITS below has the catalogue).

The two instruments, voice by voice (N voices):
    ensemble  source x [LFO 1] x key -> PRE-CUT -> [tremolo] -> resonator, equal-power dry / wet -> x Damp2 -> POST-CUT
              -> [x LFO 1] -> saturator (+-2) -> [tremolo x LFO 1] -> / N -> linear panner -> (ADSR x velocity x level) ^ curve
    the Box   source x Osc Amp -> Filter -> resonator (ReaktorComb: linear dry / wet, saturator at +-1 after it) -> ring
              -> Post Filter -> ADSR x velocity x (1 + Amp modulation) x tremolo x Master -> equal-power panner x 1 / sqrt(N / C)
What follows from that, law by law (each function below says where its numbers come from):
  level      the ensemble divides by the number of voices AFTER its saturators; the Box has its level control (Osc
             Amp) BEFORE its resonator and compensates by 1 / sqrt(voices / channels) at the end. So Osc Amp is set to
             what keeps the Box's saturator where the ensemble's is (0.5: +-1 against +-2) and the rest of the level
             goes to a gain after the voice: the EQ stage as a flat gain (its high shelf at 20 Hz), or the
             compressor's make-up when the preset uses either (`staging='osc'` puts everything in Osc Amp instead).
  resonator  one function, resonator(): PolyComb 1.7's loop IS the Box's (ReaktorComb); the later Comb2 and Color
             loops are approximated with it and Comb Damp.
  pitch      ensemble_pitch.notes() gives every voice's pitch; a pitch map is used when the node's map engine
             (pitchmap.py, its Python twin) gives exactly those notes, else the voices' pitches are written out
             (Pitch External: Transpose per oscillator, Comb Pitch per resonator).
  modulation routes are unipolar (they add up from the value, as the ensemble's 0..1 LFOs do) and in the
             targets' full spans ("@span"); an LFO's Scale / Offset go into the route's amount and the control's value.
"""
import json
import math
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import ensemble_pitch          # noqa: E402
import pitchmap                # noqa: E402

SR = 44100.0                   # the rate the ensembles ran at (loop corrections in samples)
# matrix: sources LFO 1-8, Env 1-4, Velocity, Random, Ext 1-8, Voice, Delta; targets and their spans (scPolyComb.cpp)
TARGETS = ['Pitch', 'FM Amt', 'FM Ratio', 'Cutoff', 'Reso', 'Comb Pitch', 'Comb Fb', 'Comb Mix', 'Ring Mix', 'Post Cut', 'Drive', 'PW', 'Amp', 'Pan']
SPAN = [48, 1, 31.9375, 135, 1, 48, 2.2, 1, 1, 135, 30, 0.98, 1, 1]
SOURCES, SRC_ENV, SRC_VEL, SRC_RND, SRC_VOICE, SRC_DELTA = 24, 8, 12, 13, 22, 23
T = {name: i for i, name in enumerate(TARGETS)}
# the Box's filter types for the ensemble filter's six outputs (hp2 bp2 lp2 bp4 bl4 lp4): its menu's fixed-pole entries
FILTER_TYPES = [6, 8, 4, 9, 10, 5]

# What PolyCombBox cannot express today: code -> sentence. to_box() lists a preset's codes in its report.
LIMITS = {
    'source_shaper': 'the source\'s shaper sign(x)|x|^y (PWm on Saw / Triangle / Sine / Noise; exponent up to 16): the Box\'s waves are fixed',
    'source_noise': 'Noise: the ensemble gives every voice the SAME noise sequence (the voices are coherent before their filters); the Box\'s White is one generator per voice',
    'source_geiger': 'Geiger: clicks at the voice\'s pitch with a regularity control; the Box\'s Dust is fully random and its grain is not a click',
    'source_two_saws': '"2 Saws" (two ramps, the second shifted by PWm): played as Saw',
    'source_phase': 'every voice of the ensemble starts at phase 0 on a note; the Box\'s oscillators run free',
    'fm_depth': 'FM depth in Hz (the same for every voice and every note); the Box\'s FM Amount is a share of the voice\'s frequency: right at the held note 60, off when the pitch moves; LFO 2 / MONO LFO on the depth: one amount for all voices',
    'ring_place': 'RingMod multiplies the SOURCE (before PRE-CUT and the resonator); the Box\'s ring is after the resonator',
    'ring_detune': 'RingMod is detuned by the same draw as the voice\'s oscillator; the Box\'s ring has its own draw',
    'filter_model': 'PRE-CUT / POST-CUT are Reaktor\'s Multi/LP 4-Pole (two state-variable filters in series); the Box\'s "Reaktor" model is a 4-pole ladder with the outputs mixed from its stages: resonance law and slopes differ',
    'post_rndm': 'POST-CUT "rndm": a random filter type per voice on every note',
    'level_before_resonator': 'LFO 1 (and the pre tremolo) on the level BEFORE the resonator (the resonator rings on while the source is down): its average is in Osc Amp, the movement is not there',
    'pre_tremolo': 'the tremolo before the resonator (Pre-trem): the Box has one tremolo, after the voice',
    'two_level_lfo': 'LFO 1 on the level at two places of the voice at once (the product of two shares): one Amp route',
    'comb2_loop': 'Comb2: a 2-pole low-pass in the loop that follows each voice\'s pitch, a -0.5 dB low shelf, a 1-pole low-pass in front, wet = the loop sum: played with the 1.7 loop, loop gain per voice at its fundamental, one Comb Damp for all voices',
    'color_loop': 'Color: a 2-pole low-pass at a fixed pitch in the loop: played with the 1.7 loop and Comb Damp (a 1-pole low-pass)',
    'comb_extra_sample': 'PolyComb 6 .. 8 loops are one sample longer than the period: tuned out per voice only where the resonator has its own pitch per voice',
    'comb_no_post_sat': 'PolyComb 6 / 7 loop without the Saturator after the mix; the Box\'s resonator always has it',
    'comb_dc_state': 'Feed >= 1: the ensemble\'s loop was found held at a constant (nearly silent) for this preset; the Box\'s loop howls',
    'comb_low': 'resonators below 20 Hz (pitch 15.5): the ensemble\'s delay reaches 1 s (pitch -37), the Box\'s resonator stops at 20 Hz',
    'osc_range': 'oscillators outside the Transpose range (+-48 around the played note); a wave below pitch -12 (standing still in the ensemble) is silenced, clicks below the range get Dust Density',
    'mix_modulated': 'the dry / wet position is equal power in the ensemble and linear in the Box: translated for the resting position; a modulated position follows another curve',
    'mix_lfo_wet': 'PolyComb 8: LFO 1 on the wet signal\'s level (not on the mix position): played as LFO 1 on the mix',
    'color_lfo': 'PolyComb 7: LFO 1 opens the loop\'s low-pass: Comb Damp is not a modulation target',
    'voice_saturator': 'the saturator on each voice after POST-CUT (+-2 out at +-4 in): the Box has the one inside its resonator only',
    'level_law': 'the ensemble sums voices / N (a unison is as loud as one voice), the Box compensates by 1 / sqrt(N / channels): one level setting is right for spread OR for unison pitches (set for what the preset\'s pitches are at rest)',
    'panner': 'the ensemble\'s panner is linear and its places are drawn at random (1.7: when the ensemble is loaded; later: on every note); the Box pans with equal power',
    'amp_curve': 'Amp "curve": (envelope x velocity x level) ^ curve: level and decay times are translated, the velocity response and the attack shape are not',
    'env_range': 'an envelope time beyond the Box\'s range (decay 10 s, release 20 s for 7 time constants)',
    'pitch_quarter': 'oscillator pitches between quarter tones: Transpose per voice moves in 0.25 st',
    'pitch_random': 'pitches drawn at random on every note or clock tick (Mapping Rndm, the sequencers\' random octave / key / transpose): one fixed reading',
    'pitch_moving': 'the sequencers step through several tables with the clock, "gate trns", gliss: the first table, held',
    'pitch_table': 'a scale table the Box\'s map cannot hold (repeated or fractional notes)',
    'pitch_mono_lfo': 'MONO LFO on the pitch set\'s Transpose / Interval (before the scale): not routed',
    'pitch_quantize': 'Pitch Quantize rounds the detuned pitch: the detune is added after it here',
    'detune_draws': 'detune: the ensemble draws again on every note (1.7: from a fixed sequence, the same pattern after every load); the Box\'s Detune draws once, when the voices are built',
    'detune_shared': 'a voice\'s oscillator and its resonator are detuned by the SAME draw, each by its own amount: shared here only where the resonators follow the oscillators (then by the oscillators\' amount), and never beyond 1 st',
    'vibrato_phase': 'the vibrato is one sine for all voices (and both pitch sets); the Box gives every voice its own phase',
    'two_vibratos': 'two vibratos at once (Global Pitch and the pitch set\'s own): the deeper one is played',
    'lfo_am': 'POLY LFO "AM per voice" (a profile over the voices scaling the LFO)',
    'lfo_smooth': 'LFO smoothing / MONO LFO easing slower than the Box LFO\'s Smooth allows (4 s)',
    'lfo_random_levels': 'POLY LFO Random draws from 21 fixed levels twice a cycle; Brown ("bRWN2") is a cubic through one random level per cycle: the Box\'s Random model with a smoothing time',
    'lfo_gated': 'POLY LFO 1 "Gated": the LFO replaced by a pluck envelope each time it rises through a threshold',
    'lfo_fold': 'POLY LFO Symmetry / "%" below the number of voices (the phase offsets fold back / start again)',
    'lfo_rate_random': 'POLY LFO rate random: + Frndm x (a random 0..1 per voice, squared) Hz: the Box\'s Detune is uniform',
    'lfo_sync': 'LFO restarted by every note ("Gate" / sync): the Box\'s LFOs are left free-running',
    'lfo_clipped': 'an LFO\'s Scale / Offset clip its output inside the cycle: fitted at the two ends',
    'mono_shape': 'MONO LFO Random / Brown: fixed sequences of levels in the ensemble (the same after every load); the Box\'s Random model draws its own',
    'mono_dest': 'MONO LFO sent to "LFO AM phase" / "subosc vol": no such target',
    'mono_amp_level': 'MONO LFO 1 on the level (added to Level, which may be 0): an Amp route around the middle',
    'delta': 'DELTA (how fast the POLY LFOs move): its power and low-pass (PolyComb 6); its sources are the Box LFOs before their Scale / Offset',
    'sub_follow': 'SubOSC: a sine as loud as Sub Level x the PEAK of the sound (it follows the sound\'s level); the Box\'s Sub has its own fixed level and ADSR: its level here is an estimate',
    'fx': 'the 1.7 effects are fitted to the Box\'s stages (tools/polycombbeta/convert/conv_fx17.py): see the preset\'s notes for what was not matched',
    'level_range': 'the level correction did not fit the gain stage (EQ shelf / compressor make-up, +-24 dB)',
    'voices_max': 'more voices than the Box allows',
}


class Report:
    def __init__(self):
        self.limits, self.clipped, self.inferred, self.notes = {}, [], [], []

    def limit(self, code, detail=None):
        assert code in LIMITS, code
        self.limits.setdefault(code, [])
        if detail and detail not in self.limits[code]:
            self.limits[code].append(detail)


def clamp(v, a, b):
    return max(a, min(b, v))


def db(x):
    return 20.0 * math.log10(max(x, 1e-12))


# ══ THE RESONATOR ═════════════════════════════════════════════════════════════════════════════════════════════════
# One function, one switch. `model`:
#   'classic'   the comb PolyCombBox always had (Resonator Model 0: ReaktorComb, PolyComb 1.7's loop) for every
#               preset: Comb Feedback / Mix / Sat Level / Damp. The default: banks made this way play in every
#               build of the node.
#   'ensemble'  (--resonator-model ensemble) the node's Resonator Model as the preset's own loop: 1 "Comb2" and 2
#               "Color" for the later ensembles' two loops, 0 "Classic" for PolyComb 1.7's (and 6 / 7's first one).
#               Keys (final, 2026-12-24): Resonator_Model (0 Classic, 1 Comb2, 2 Color), Comb_Color (0..127, the
#               ensemble's Color as it is), Comb_Shelf (dB: Comb2's low shelf); Comb_Feedback takes the ensemble's
#               Feed unchanged in both (Comb2's Feed-to-gain table is inside the SynthDef), Comb_Sat_Level is Color's
#               loop saturator, Comb_Mix the ensemble's equal-power position (no translation), and both end in the
#               ensemble's voice saturator (+-2 out at +-4 in): the level in the resonator has to be the ensemble's
#               own (pre 1). Comb_Tone / Comb_Damp are not used by them.
#               Still not there in the node: Damp2 (per-voice here: Osc Amp), the LFO shares of the mix position
#               (routes on Comb Mix, as before), one sample more in the loop (PolyComb 6 .. 8), LFO 1 on the colour.
# Returns the controls it sets, `k` (the gain the mix translation asks of the source level: see mix_linear()), a
# per-voice pitch correction or None, and `pre`: the level the Box's resonator must see over the ensemble's.
def mix_linear(m, wet_gain=0.0):
    """The ensemble's equal-power position m (dry cos, wet sin of a quarter turn) as the Box's linear one:
    (m', k) with k ((1 - m') dry + m' wet) = cos dry + sin wet. `wet_gain` g: the ensemble's wet is the loop SUM
    (dry + g x delayed; Comb2) while the Box's is the delayed signal: cos dry + sin (dry + g d)."""
    c, s = math.cos(m * math.pi / 2), math.sin(m * math.pi / 2)
    dry, wet = (c + s, wet_gain * s) if wet_gain else (c, s)
    k = dry + wet
    return (wet / k if k > 1e-9 else 0.0), k


def damp_for(cutoff_hz):
    """Comb Damp (the coefficient a of the loop's one-pole y += (1 - a)(x - y)) for a 2-pole low-pass with two real
    poles at `cutoff_hz` in the ensemble's loop: the one-pole that loses the same per turn well below the cutoff
    (1 - (f / fc)^2 against 1 - (f / f1)^2 / 2: f1 = fc / sqrt 2). Inferred from the filters' formulas, not measured."""
    f1 = cutoff_hz / math.sqrt(2.0)
    return clamp(math.exp(-2.0 * math.pi * f1 / SR), 0.0, 0.99) if f1 < SR * 0.45 else 0.0


def shelf_gain(f, shelf_db, corner=131.7):
    """Magnitude of Comb2's first-order low shelf (shelf_db below `corner`) at f Hz."""
    g = 10.0 ** (shelf_db / 20.0)
    w = (f / corner) ** 2
    return math.sqrt((g * g + w) / (1.0 + w))


def resonator(P, comb_notes, n, rep, model='classic', staging='post'):
    """The ensemble's resonator as PolyCombBox controls. P: played values; comb_notes: each voice's resonator
    pitch (held note 60). -> (controls, k, per-voice pitch correction in semitones or None, pre)."""
    if model not in ('classic', 'ensemble'):
        raise ValueError('resonator model %r (classic, ensemble)' % model)
    kind = int(round(P.get('combtype', 0)))
    mix = clamp(P.get('combmix', 0.0), 0.0, 1.0)
    freqs = [440.0 * 2.0 ** ((clamp(p, -37.0, 135.0) - 69.0) / 12.0) for p in comb_notes]
    out, tune = {'Resonator_Model': 0}, None
    if model == 'ensemble' and kind in (0, 1):
        # the node's own Comb2 / Color: the ensemble's knobs as they are; equal-power mix and the voice saturator inside
        out.update(Resonator_Model=1 if kind == 0 else 2, Comb_Feedback=[P.get('combfb', 0.0)], Comb_Color=P.get('color', 0.0),
                   Comb_Mix=[round(mix, 6)], Comb_Damp=0.0, Comb_On=True, Comb_Model=1, Comb_Saturation=False, Comb_Tone=1.0)
        if kind == 0:
            out['Comb_Shelf'] = P.get('combshelf', -0.5)
        if P.get('combextra', 0) and kind == 1:
            tune = [-12.0 * math.log2(1.0 + P['combextra'] * f / SR) for f in freqs]
            rep.limit('comb_extra_sample')
        pre = 1.0 if staging == 'post' else 1.0
        out['Comb_Sat_Level'] = P.get('combsat', 48.0)
        return out, 1.0, tune, pre
    # ── Resonator Model Classic: the Box has ONE saturator there (after the mix: +-1 out at +-2 in); the ensemble has
    # its voice saturator after POST-CUT (+-2 out at +-4 in) and, in the 1.7 loop, the same one after the mix too. The
    # level in the Box's resonator puts its saturator where the ensemble's is: 1/2 of the ensemble's level for one
    # saturator; 2/3 for the two in a row (their ceiling is +-1.5: within 0.8 dB of the pair at every level when
    # POST-CUT is open; a closed POST-CUT leaves the second one less to do than this assumes)
    two_saturators = kind == 2 and bool(P.get('combpostsat', 1))
    pre = (2.0 / 3.0 if two_saturators else 0.5) if staging == 'post' else 1.0
    if kind == 2:
        # PolyComb 1.7's loop: y = x + Feed x sat(d); out = Saturator(dry / wet). The Box's ReaktorComb is this loop
        # (checked for the Beta SynthDef against Reaktor 1.7 with the same UGen: level within 0.1 dB at Feed 0.5 .. 1).
        m, k = mix_linear(mix)
        out['Comb_Feedback'] = [P.get('combfb', 0.0)]
        out['Comb_Damp'] = 0.0
        if not P.get('combpostsat', 1):
            rep.limit('comb_no_post_sat')
        if P.get('combdc', 0.0) > 0 and abs(P.get('combfb', 0.0)) >= 1.0:
            rep.limit('comb_dc_state')
    elif kind == 1:
        # Color: y = x + fb x sat(d), the line through a 2-pole low-pass at 127 - color st; wet = d
        m, k = mix_linear(mix)
        out['Comb_Feedback'] = [P.get('combfb', 0.0)]
        out['Comb_Damp'] = damp_for(440.0 * 2.0 ** ((127.0 - P.get('color', 0.0) - 69.0) / 12.0))
        rep.limit('color_loop', 'low-pass at pitch %g -> Comb Damp %.3f' % (127.0 - P.get('color', 0.0), out['Comb_Damp']))
        rep.inferred.append('Comb Damp for the Color loop\'s 2-pole low-pass (formula, not measured)')
    else:
        # Comb2: y = x1 + gain x shelf(LP2(delay(y))), no saturator; wet = y. gain is the loop gain (Feed's table x
        # 0.9995), NOT Feed. Per voice: the loop gain at the voice's fundamental (the shelf); one Damp for all.
        g = P.get('combgain', 0.99)
        m, k = mix_linear(mix, g)
        out['Comb_Feedback'] = [round(g * shelf_gain(f, P.get('combshelf', -0.5)), 6) for f in freqs]
        cut = sorted(0.8 * p + 36.0 + 60.0 * (127.0 - P.get('color', 0.0)) / 127.0 for p in comb_notes)[len(comb_notes) // 2]
        out['Comb_Damp'] = damp_for(440.0 * 2.0 ** ((clamp(cut, 0.0, 140.0) - 69.0) / 12.0))
        rep.limit('comb2_loop', 'loop gain %.4f (Feed %g), low-pass at pitch %.0f for the middle voice -> Comb Damp %.3f' % (g, P.get('combfb', 0.0), cut, out['Comb_Damp']))
        rep.inferred.append('Comb Damp for Comb2\'s loop low-pass (formula, not measured)')
    if P.get('combextra', 0) and kind in (1, 2):
        # one sample more in the loop: the pitch a little flat (most at high pitches)
        tune = [-12.0 * math.log2(1.0 + P['combextra'] * f / SR) for f in freqs]
        rep.limit('comb_extra_sample')
    # the loop's saturator: the same place of the curve at the Box's (lower) level in the loop (set again with the
    # level, once Osc Amp is known)
    out['Comb_Sat_Level'] = P.get('combsat', 48.0) + db(pre * k)
    out['Comb_Mix'] = [round(m, 6)]
    out.update(Comb_On=True, Comb_Model=1, Comb_Saturation=False, Comb_Tone=1.0)
    return out, k, tune, pre


# ══ LEVEL ═════════════════════════════════════════════════════════════════════════════════════════════════════════
def ensemble_pan_gains(P, n, channels):
    """Each voice's gains on the outputs, at rest: [[gain per output] per voice].
    1.7 (Stereo 1.7): voice V at V / N between the first two outputs (its random move by Stereo not drawn), linear.
    Later: a random place 0 .. (outputs - 1) x Stereo along the outputs on every note, linear between two outputs:
    the average power of that draw (returned as gains whose squares are it)."""
    out = []
    if channels < 2:
        return [[1.0] for _ in range(n)]
    if int(round(P.get('panlaw', 0))) >= 1:
        for v in range(1, n + 1):
            p = v / n
            out.append([1.0 - p, p] + [0.0] * (channels - 2))
        return out
    stereo = clamp(P.get('stereo', 1.0), 0.0, 1.0)
    width, steps = (channels - 1) * stereo, 400
    power = [0.0] * channels
    for i in range(steps):
        p = (i + 0.5) / steps * width
        for c in range(channels):
            power[c] += max(0.0, 1.0 - abs(p - c)) ** 2 / steps
    return [[math.sqrt(x) for x in power] for _ in range(n)]


def box_pan_gains(pan, channels, line=True):
    """The Box's spreader: voice at pan 0..1: Pan2 for two speakers, PanAz (width 2) along the line for more."""
    out = []
    for p in pan:
        if channels < 2:
            out.append([1.0])
        elif channels == 2:
            out.append([math.cos(p * math.pi / 2), math.sin(p * math.pi / 2)])
        else:
            pos = clamp(p, 0.0, 1.0) * (channels - 1)      # between speakers floor(pos) and the next
            i, f = min(channels - 2, int(pos)), pos - min(channels - 2, int(pos))
            g = [0.0] * channels
            g[i], g[i + 1] = math.cos(f * math.pi / 2), math.sin(f * math.pi / 2)
            out.append(g)
    return out


def power(gains, weights, groups):
    """Output power of unit-power voices: voices of one group (the same pitch, no detune) add in amplitude,
    different groups in power."""
    total = 0.0
    for members in groups:
        for c in range(len(gains[0])):
            total += sum(gains[i][c] * weights[i] for i in members) ** 2
    return total


# ══ MODULATORS ════════════════════════════════════════════════════════════════════════════════════════════════════
def pow_amount(p):
    """The shared LFO's Pow (customPow, -1..1) closest to x^p on 0..1 (the ensemble's exponent)."""
    if abs(p - 1) < 1e-3:
        return 0.0
    xs = [i / 64 for i in range(65)]

    def f(x, a):
        k2 = 2 * a * 0.99999 / ((-a * 0.999999) + 1)
        return x * (k2 + 1) / max(1e-6, k2 * abs(x) + 1)
    return min(((sum((x ** p - f(x, a)) ** 2 for x in xs), a) for a in [i / 200 - 0.995 for i in range(399)]))[1]


def pulse_duty(width):
    """The ensemble's pulse: high from the cycle's start for 0.5 + W / 2 of it; the shared LFO's square keeps its
    width up to 2 / 3."""
    return clamp(0.5 + width * 0.5, 0.01, 0.66)


def lfo_span(scale, offset):
    """The ends of clip(scale x w + offset, 0, 1) for w 0..1: (low, high)."""
    return clamp(offset, 0.0, 1.0), clamp(offset + scale, 0.0, 1.0)


# ══ PITCH ═════════════════════════════════════════════════════════════════════════════════════════════════════════
def map_controls(m):
    """A pitchmap.py map as the node's Osc_Map_ / Comb_Map_ fields."""
    return dict(Shape=0, First=m.get('first', 1.0), Interval=m['interval'], Transpose=m['transpose'], Bend=1.0,
                Mode=m['mode'], Quantize=m.get('quantize', 0), Root=m.get('root', 0.0), Tones=m.get('tones', [0.0, 2, 4, 5, 7, 9, 11]),
                Table=m.get('table', [float(i) for i in range(12)]), Harmonic_Base=m.get('harmonic_base', 36.0),
                Span=m.get('span', 0.0), Fine_Tune=m.get('offset', 0.0), Degree_Offset=m.get('degree_offset', 0.0),
                Skew=m.get('skew', -1.0), Roundness=m.get('roundness', 0.0), PW=m.get('pulse_width', 0.5), Pow=0.0,
                Num_Waves=m.get('waves', 1.0), Octave_Jump=1.0, Invert=bool(m.get('invert', False)), Symmetry=0, Comb=0.0,
                Index_Quantize=m.get('index_quantize', 0.0), Index_Random=m.get('index_random', 0.0), Seed=m.get('seed', 0),
                Cycle_Shift=0, New_Seed_On_Gate=bool(m.get('new_seed', False)), Scale=0, Version=2)


def base_map(**kw):
    m = dict(morph_geometry=True, first=1.0, interval=0.0, transpose=0.0, bend=1.0, shape=0, offset=0.0, mode=pitchmap.OFF,
             quantize=pitchmap.NEAREST, root=0.0, tones=[0.0, 2, 4, 5, 7, 9, 11], table=[float(i) for i in range(12)],
             harmonic_base=36.0, skew=-1.0, roundness=0.0, pulse_width=0.5, waves=1.0, span=0.0, degree_offset=0.0)
    m.update(kw)
    return m


def split(x):
    """A transposition as the map's whole Transpose and its Fine Tune (-1..1)."""
    whole = math.floor(x + 0.5)
    return float(whole), x - whole


def map_candidates(P, pre, n, add):
    """Pitch maps of the node that could give the set's notes exactly (the caller checks each against
    ensemble_pitch.notes with pitchmap.generate). `add`: what the set adds after its Tonal Mode, semitones."""
    g = P.get
    mode = int(round(g(pre + 'mode', 0)))
    step = g(pre + 'step', 0.0)
    whole_step = abs(step - round(step)) < 1e-6
    out = []
    if mode in (2, 3, 4):
        if g(pre + 'mapwave', 0) or abs(g(pre + 'mapbend', 1.0) - 1.0) > 1e-6 or not whole_step or int(round(g('maplaw', 0))) != 0:
            return out
        if mode == 4:
            # Harmonic 1.7: Base + 12 log2(Step x V); the node: (Harmonic Base + Transpose) x harmonic Interval x index
            tr, fine = split(add)
            out.append(base_map(mode=pitchmap.HARMONIC, interval=step, harmonic_base=g(pre + 'base', 60.0), transpose=tr, offset=fine))
            return out
        tr, fine = split(g(pre + 'trans', 0.0) + g('gtrans', 0.0) + add)
        name, row = ensemble_pitch.table(g(pre + 'scale', 8))
        if row == list(range(12)):
            out.append(base_map(interval=step, transpose=tr, offset=fine))
        elif mode == 3:
            # Scales 1.7: X + the row's offset for X's pitch class. A row is "snap to these tones" when one of the
            # node's three quantizers (nearest / down / up) lands on the row's note for all twelve classes
            tones = sorted({t % 12 for t in row})
            for quantize in (pitchmap.NEAREST, pitchmap.DOWN, pitchmap.UP):
                if all(abs(pitchmap.quantize_tones(60 + c, tones, 0, quantize) - (60 + row[c])) < 1e-6 for c in range(12)):
                    # the row is applied to X = 60 + trans + step V (before `add`): `add` goes after the snap
                    t2, f2 = split(add)
                    whole = math.floor(g(pre + 'trans', 0.0) + g('gtrans', 0.0) + 0.5)
                    if abs(g(pre + 'trans', 0.0) + g('gtrans', 0.0) - whole) < 1e-6:
                        # the map quantizes 60 + Transpose + Interval x index around Root 0, then adds Fine Tune: the
                        # semitones added after the Tonal Mode must be whole octaves to stay on the tones
                        if abs(t2 / 12.0 - round(t2 / 12.0)) < 1e-6:
                            out.append(base_map(mode=pitchmap.TONES, quantize=quantize, tones=[float(t) for t in tones], interval=step,
                                                transpose=whole + t2, offset=f2))
                        else:
                            out.append(base_map(mode=pitchmap.TONES, quantize=quantize, tones=[float((t + t2) % 12) for t in tones], interval=step,
                                                transpose=whole + t2, offset=f2))
        return out
    if mode == 1:
        return out
    if mode == 0 and (g(pre + 'mapwave', 0) or g(pre + 'inv', 0) or abs(g(pre + 'maplen', 1.0) - 1.0) > 1e-6 or g(pre + 'mapq', 0.0) or not whole_step or step < 0):
        return out
    if mode in (5, 6) and (int(round(g('maplaw', 0))) == 0 or g(pre + 'mapwave', 0) or abs(g(pre + 'mapbend', 1.0) - 1.0) > 1e-6 or not whole_step
                           or g('oscmaprept', 1.0) > 1 or g(pre + 'seqsub', 0.0)):
        return out
    # Sequence: index + degrees -> the table by degree, octave by octave: the node's User table
    name, row = ensemble_pitch.table(g(pre + 'scale', 0))
    if any(abs(t - round(t)) > 1e-6 or not 0 <= t <= 11 for t in row) or sorted(set(row)) != list(row):
        return out
    out.append(base_map(mode=pitchmap.TABLE, interval=step, table=[float(t) for t in row], transpose=0.0, _degrees=True))
    return out


def fit_map(P, pre, n, target, add):
    """A pitch map of the node whose notes are `target` (within 0.005 st, every voice), or None."""
    for m in map_candidates(P, pre, n, add):
        if m.pop('_degrees', False):
            # the degree offset and the transposition that make voice 1 right; the others must follow. Of the pairs
            # that do, the one with the smallest transposition
            found = []
            for degree in range(-64, 65):
                trial = dict(m, degree_offset=float(degree))
                first = pitchmap.generate(trial, n)[0]
                tr, fine = split(target[0] - first)
                if abs(tr) > 72:
                    continue
                trial.update(transpose=tr, offset=fine)
                got = pitchmap.generate(trial, n)
                if max(abs(a - b) for a, b in zip(got, target)) < 0.005:
                    found.append((abs(tr), abs(degree), trial))
            if found:
                return min(found, key=lambda t: t[:2])[2]
            continue
        if abs(m['transpose']) > 72 or abs(m['interval']) > 24:
            continue
        got = pitchmap.generate(m, n)
        if max(abs(a - b) for a, b in zip(got, target)) < 0.005:
            return m
    return None


# ══ SOURCES AND FILTERS: the Box's against the ensemble's, measured ═════════════════════════════════════════════════
# Level of the Box's oscillators against the ensemble's sources of amplitude 1 (dB, Box - ensemble; one voice and 24,
# offline renders of both instruments: tools/polycomb/README.md "Importer"). The Box's Saw and Pulse are band-limited
# (Saw.ar / Pulse.ar: quieter, and duller in the top octaves); with FM on it plays its plain ramp / pulse: no difference.
# Saw: 6.11 dB measured at the oscillator by the Resonator Model verification; the same here (one voice: +0.2 dB left).
SOURCE_DB = {'Saw': -6.1, 'Pulse': -4.6, 'Tri': 0.0, 'Sine': 0.0, 'White': 1.2, 'Dust': 20.1, 'Impulse': -12.2}
_FIT = None


def shaper_level(wave, exponent):
    """RMS of sign(x)|x|^y over the RMS of x, for the ensemble's sources (ramps: Saw, Triangle, Noise; Sine)."""
    if abs(exponent - 1.0) < 1e-6:
        return 1.0
    if wave == 4:
        xs = [math.sin(2 * math.pi * (i + 0.5) / 512) for i in range(512)]
        return math.sqrt(sum(abs(x) ** (2 * exponent) for x in xs) / sum(x * x for x in xs))
    return math.sqrt(3.0 / (2.0 * exponent + 1.0))


def _interp(rows, x, column):
    rows = sorted(rows)
    if x <= rows[0][0]:
        return rows[0][column]
    for a, b in zip(rows, rows[1:]):
        if x <= b[0]:
            f = (x - a[0]) / (b[0] - a[0]) if b[0] > a[0] else 0.0
            return a[column] + f * (b[column] - a[column])
    return rows[-1][column]


def filter_fit(kind, cutoff, res):
    """The Box's "Reaktor" filter (a 4-pole ladder) set to sound as the ensemble's Multi/LP 4-Pole output `kind`
    (0 hp2, 1 bp2, 2 lp2, 3 bp4, 4 bl4, 5 lp4) at `cutoff` (pitch) and `res` (0..0.98): (cutoff, resonance, gain dB
    the ensemble's has over the Box's). From filter_fit.json (filter_calibration.py: noise through both, offline);
    without that file: the same numbers, no gain."""
    global _FIT
    if _FIT is None:
        path = HERE / 'filter_fit.json'
        _FIT = json.loads(path.read_text()) if path.exists() else {}
    if not _FIT:
        return cutoff, res, 0.0
    rows = _FIT['types'][str(kind)]
    warp = _FIT['warp'].get(str(kind)) or _FIT['warp']['2']
    # the cutoff: measured at pitch 70 (per resonance) and, with no resonance, from pitch 96 up (the ensemble's filter
    # is not pre-warped: towards the top it is brighter than its pitch says); in between, a straight line
    mid = cutoff + _interp(rows, res, 2)
    top = _interp(warp, max(cutoff, warp[0][0]), 1) + (cutoff - max(cutoff, warp[0][0])) + _interp(rows, res, 2) - _interp(rows, 0.0, 2)
    f = min(1.0, max(0.0, (cutoff - 70.0) / (warp[0][0] - 70.0)))
    return mid + f * (top - mid), _interp(rows, res, 1), _interp(rows, res, 3)


_DEFAULTS = None


def synthdef_defaults():
    """{control: default} of the PolycombBetaBox SynthDef (the vocabulary of the played values)."""
    global _DEFAULTS
    if _DEFAULTS is None:
        beta = str(HERE.parent / 'polycombbeta')
        if beta not in sys.path:
            sys.path.insert(0, beta)
        import bank
        _DEFAULTS = {c['sc']: c['def'] for c in bank.sound_controls()}
    return _DEFAULTS


# ══ THE WHOLE PRESET ══════════════════════════════════════════════════════════════════════════════════════════════
def to_box(preset, schema, channels=2, master=0.8, staging='post', resonator_model='classic', max_voices=24, velocity=96,
           calibrate_filters=True):
    # a value the converter leaves out plays at the PolycombBetaBox SynthDef's default (that is what stands in for the
    # ensemble there too)
    P, fx, era = dict(synthdef_defaults(), **preset['params']), dict(preset.get('fx') or {}), preset.get('era')
    g = P.get
    rep = Report()
    state = {k: (list(v['default']) if isinstance(v['default'], list) else v['default']) for k, v in schema.items()}
    matrix = [0.0] * (SOURCES * len(TARGETS))
    bipolar, params = set(), []

    def put(key, value):
        if key not in schema:
            rep.notes.append('the node has no control %s' % key)
            return
        meta = schema[key]
        typ = meta['type']
        if typ == 'bool':
            state[key] = bool(value)
            return
        values, checked = (value if isinstance(value, list) else [value]), []
        for x in values:
            assert math.isfinite(x), (preset.get('name'), key, x)
            y = clamp(x, meta['min'], meta['max']) if 'min' in meta else x
            if abs(y - x) > 1e-5:
                rep.clipped.append(dict(control=key, wanted=round(x, 5), used=y))
            checked.append(int(round(y)) if typ == 'int' else float(y))
        state[key] = checked if typ == 'vector' else checked[0]

    def route(source, target, amount, swing=False):
        """`amount` in the target's own units (semitones, 0..1 ...) for the source's whole travel; `swing`: the
        route swings around the value by that much each way (bipolar) instead of adding up from it."""
        i = source * len(TARGETS) + T[target]
        matrix[i] += amount / SPAN[T[target]]
        if swing:
            bipolar.add(i)

    n = int(clamp(round(g('voices', 24) * max_voices / 24.0), 1, 32))
    if max_voices > 32:
        rep.limit('voices_max')

    # ── POLY LFO 1 / 2: the ends of their 0..1 output ──
    lo1, hi1 = lfo_span(g('lfo1scale', 1.0), g('lfo1offset', 0.0))
    lo2, hi2 = lfo_span(g('lfo2scale', 1.0), g('lfo2offset', 0.0))
    for k, (lo, hi) in ((1, (lo1, hi1)), (2, (lo2, hi2))):
        sc, off = g('lfo%dscale' % k, 1.0), g('lfo%doffset' % k, 0.0)
        if (off < 0 or off + sc > 1 or off > 1 or off + sc < 0) and hi != lo:
            rep.limit('lfo_clipped', 'LFO %d: scale %g, offset %g' % (k, sc, off))

    def share(s, lo, hi):
        """(1 - s) + s x u at the LFO's two ends."""
        return (1.0 - s) + s * lo, (1.0 - s) + s * hi

    # ── pitch: every voice's note at rest (held note 60) ──
    # Mapping Rndm (a random index per voice on every note): with a Step the node's map can scatter its index around the
    # middle (u = 0.5 here, the scatter added below); with Step 0 it cannot (its scatter rides on the Interval): then
    # one fixed, even draw, written out per voice
    draw, scatter = {}, {}
    for i, pre in enumerate(('osc', 'comb')):
        loose = int(round(g(pre + 'mode', 0))) in (0, 1) and g(pre + 'rand', 0.0) > 0
        scatter[pre] = loose and int(round(g(pre + 'mode', 0))) == 0 and g(pre + 'step', 0.0) >= 1
        draw[pre] = ensemble_pitch.even_draw(n, (7, 11)[i]) if (loose and not scatter[pre]) else [0.5] * n
    ref = ensemble_pitch.notes(P, n, draw)
    osc_ref = [p + g('osclfo2', 0.0) * lo2 for p in ref['osc']]
    comb_ref = [p + g('comblfo2', 0.0) * lo2 for p in ref['comb']]
    for text in ref['random']:
        rep.limit('pitch_random', text)
    for text in ref['moving']:
        rep.limit('pitch_moving', text)
    gp = g('transpose', 0.0) + g('gpitch', 0.0) + (g('fine', 0.5) - 0.5) * 2 + (g('bend', 0.5) - 0.5) * 24
    add = {pre: gp + g(pre + 'pitch', 0.0) + 12 * g(pre + 'oct8', 0.0) + g(pre + 'fine', 0.0) + g(pre + 'lfo2', 0.0) * lo2 for pre in ('osc', 'comb')}
    for pre in ('osc', 'comb'):
        if g(pre + 'quant', 0.0) > 0 and (g(pre + 'det', 0.0) + g(pre + 'detrnd', 0.0)) > 0:
            rep.limit('pitch_quantize')
        if int(round(g(pre + 'mode', 0))) in (0, 5, 6):
            row = ensemble_pitch.table(g(pre + 'scale', 0))[1]
            if any(abs(t - round(t)) > 1e-6 for t in row) or sorted(set(row)) != list(row):
                rep.limit('pitch_table', '%s: %s' % (pre, ensemble_pitch.table(g(pre + 'scale', 0))[0]))

    # ── resonator (its k: what the mix translation asks of the source level) ──
    mix_lo, mix_hi = 1.0, 1.0
    lfo1_to = int(round(g('comblfo1to', 0)))
    s1 = g('combmixlfo1', 0.0)
    if s1 and lfo1_to in (0, 1):
        mix_lo, mix_hi = share(s1, lo1, hi1)
        if lfo1_to == 1:
            rep.limit('mix_lfo_wet')
    elif s1 and lfo1_to == 2:
        rep.limit('color_lfo')
    s2 = g('combmixmod', 0.0)
    a2, b2 = share(s2, lo2, hi2)
    rest = clamp(g('combmix', 0.0) * mix_lo * a2, 0.0, 1.0)             # the position with the LFOs at rest
    Pm = dict(P, combmix=rest)
    comb, k_mix, comb_tune, pre_gain = resonator(Pm, comb_ref, n, rep, resonator_model, staging)
    exact_comb = comb.get('Resonator_Model', 0) != 0
    if comb_tune:
        comb_ref = [p + d for p, d in zip(comb_ref, comb_tune)]
    for key, value in comb.items():
        put(key, value)
    # the LFOs on the mix position: the travel of the linear position between the two ends
    top = clamp(g('combmix', 0.0) * mix_hi * b2, 0.0, 1.0)
    if abs(top - rest) > 1e-6:
        wet_gain = g('combgain', 0.99) if int(round(g('combtype', 0))) == 0 else 0.0
        travel = (top - rest) if exact_comb else mix_linear(top, wet_gain)[0] - mix_linear(rest, wet_gain)[0]
        d1, d2 = g('combmix', 0.0) * (mix_hi - mix_lo) * a2, g('combmix', 0.0) * mix_lo * (b2 - a2)
        for source, part in ((0, d1), (1, d2)):
            if abs(part) > 1e-9:
                route(source, 'Comb Mix', travel * part / (d1 + d2))
        if not exact_comb:
            rep.limit('mix_modulated')

    # ── the voices' pitches as the node's controls ──
    maps = {pre: fit_map(P, pre, n, target, add[pre]) for pre, target in (('osc', osc_ref), ('comb', comb_ref))}
    if comb_tune:
        maps['comb'] = None
    for pre in ('osc', 'comb'):
        if draw[pre] != [0.5] * n:
            maps[pre] = None
    lo_osc, lo_comb = min(osc_ref), min(comb_ref)
    if lo_comb < 15.49:
        rep.limit('comb_low', '%d of %d resonators' % (sum(1 for p in comb_ref if p < 15.49), n))
    if lo_osc < 0:
        rep.limit('osc_range', '%d of %d oscillators below pitch 0' % (sum(1 for p in osc_ref if p < 0), n))
    for pre, key in (('osc', 'Osc_Map_'), ('comb', 'Comb_Map_')):
        for k2, x in map_controls(maps[pre] or base_map()).items():
            if key + k2 in schema:
                put(key + k2, x)
    put('Transpose', 0.0)
    put('Comb_Transpose', 0.0)
    put('Comb_Pitch', 0.0)
    put('Scramble', False)
    if maps['osc'] and maps['comb']:
        pitch_mode = 'maps'
        put('Pitch_External', False)
        put('Pitch_Shift', 0)
        put('Comb_Map_On', True)
        put('Comb_Mode', 1)
        osc_box, comb_box = pitchmap.generate(maps['osc'], n), pitchmap.generate(maps['comb'], n)
        for pre in ('osc', 'comb'):
            if scatter[pre]:
                # Rndm: a random 0..R on every voice's index, on every note: the map's scatter around the middle,
                # a new seed on every gate (the map scatters before x Interval and holds the index in 1..voices)
                key = 'Osc_Map_' if pre == 'osc' else 'Comb_Map_'
                put(key + 'Index_Random', g(pre + 'rand') / (2.0 * maps[pre]['interval']))
                put(key + 'New_Seed_On_Gate', True)
    else:
        # the notes written out: Pitch External (the played note for every voice) + Transpose per oscillator (0.25 st
        # steps); the resonators follow their oscillator at Comb Pitch per voice (continuous)
        pitch_mode = 'per voice'
        put('Pitch_External', True)
        put('Comb_Map_On', False)
        put('Comb_Mode', 0)
        for key in ('Osc_Map_', 'Comb_Map_'):
            for k2, x in map_controls(base_map()).items():
                if key + k2 in schema:
                    put(key + k2, x)
        # a set that is a straight line over the voices (any step): the Voice source on the pitch, no rounding
        mid = (n - 1) / 2.0
        slope = (osc_ref[-1] - osc_ref[0]) / (n - 1) if n > 1 else 0.0
        line = n > 2 and max(abs(osc_ref[i] - (osc_ref[0] + slope * i)) for i in range(n)) < 1e-4
        quarter = max(abs(p * 4 - round(p * 4)) for p in osc_ref) < 1e-3
        if line and not quarter and abs(slope * mid) <= 48:
            centre = osc_ref[0] + slope * mid
            base = clamp(round((centre - 60.0) * 4) / 4.0, -48.0, 48.0)
            put('Transpose', base)
            route(SRC_VOICE, 'Pitch', slope * mid)
            osc_box = [60.0 + base + slope * (i - mid) for i in range(n)]
            follow = [60.0 + base] * n                       # (the resonator reads the note before modulation)
            if abs(centre - 60.0 - base) > 1e-3:
                rep.limit('pitch_quarter', 'the set\'s centre is %.3f st off a quarter tone' % (centre - 60.0 - base))
        else:
            tr = [clamp(round((p - 60.0) * 4) / 4.0, -48.0, 48.0) for p in osc_ref]
            put('Transpose', tr)
            osc_box = [60.0 + t for t in tr]
            follow = osc_box
            off = [abs(a - b) for a, b in zip(osc_box, osc_ref)]
            if any(abs(p - 60.0) > 48.125 for p in osc_ref):
                rep.limit('osc_range', '%d of %d oscillators beyond +-48 st of the played note' % (sum(1 for p in osc_ref if abs(p - 60.0) > 48.125), n))
            elif max(off) > 1e-3:
                rep.limit('pitch_quarter', 'up to %.3f st' % max(off))
        cp = [c - f for c, f in zip(comb_ref, follow)]
        put('Comb_Pitch', [clamp(x, -48.0, 127.0) for x in cp])
        comb_box = [f + clamp(x, -48.0, 127.0) for f, x in zip(follow, cp)]
    # detune: a draw -1..1 per voice x the set's amount; the ensemble uses ONE draw for a voice's oscillator and its
    # resonator. The node: Detune (drawn when the voices are built; up to 1 st), which the resonators inherit where
    # they follow the oscillators, and Comb Detune (their own draw); beyond 1 st the Random source on the pitch (a
    # draw per note, each target its own)
    det = {pre: g(pre + 'det', 0.0) + g(pre + 'detrnd', 0.0) + g('detune', 0.0) for pre in ('osc', 'comb')}
    follows = pitch_mode == 'per voice'
    put('Detune', min(1.0, det['osc']))
    if follows:
        own = math.sqrt(max(0.0, min(1.0, det['comb']) ** 2 - min(1.0, det['osc']) ** 2))
        put('Comb_Detune', own)
        if abs(det['comb'] - det['osc']) > 1e-6 and (det['osc'] > 0 or det['comb'] > 0):
            rep.limit('detune_shared', 'oscillators %g st, resonators %g st' % (det['osc'], det['comb']))
    else:
        put('Comb_Detune', min(1.0, det['comb']))
        if det['osc'] > 0 and det['comb'] > 0:
            rep.limit('detune_shared', 'the resonators have their own map: two draws')
    for pre, target in (('osc', 'Pitch'), ('comb', 'Comb Pitch')):
        if det[pre] > 1.0:
            route(SRC_RND, target, det[pre] - 1.0)
            rep.limit('detune_shared', '%s detune %g st: beyond 1 st from the Random source' % (pre, det[pre]))
    if det['osc'] > 0 or det['comb'] > 0:
        rep.limit('detune_draws')
    # LFO 2 on the pitches (the resonator has its own amount: it reads the note before modulation)
    if g('osclfo2', 0.0):
        route(1, 'Pitch', g('osclfo2') * (hi2 - lo2))
    if g('comblfo2', 0.0):
        route(1, 'Comb Pitch', g('comblfo2') * (hi2 - lo2))
    # vibrato: Global Pitch's (one sine, both sets), the set's own (1.7: one sine; later Tr-Poly: a slow sine per voice)
    rate = 0.0625 + 15.9375 * g('vibf', 0.0)
    for pre, keys in (('osc', ('Vib_Amount', 'Vib_Rate', 'Vib_Rate_Random')), ('comb', ('Comb_Vib_Amount', 'Comb_Vib_Rate', 'Comb_Vib_Rate_Random'))):
        choices = [(g('viba', 0.0), rate, 0.0)]
        if g(pre + 'vib', 0.0) > 0:
            choices.append((g(pre + 'vib'), g(pre + 'vibrate', 1.375) / 2.0, 1.0))        # each voice at a random 0 .. rate
        if pre == 'osc' and g('oscsinevib', 0.0) > 0:
            choices.append((g('oscsinevib'), g('oscsinevibrate', 6.0), 0.0))
        live = [c for c in choices if c[0] > 0]
        if len(live) > 1:
            rep.limit('two_vibratos')
        amount, hz, rnd = max(choices)
        put(keys[0], amount)
        put(keys[1], hz)
        put(keys[2], rnd)
        if amount > 0 and rnd == 0:
            rep.limit('vibrato_phase')
    # Glide: the ensemble's one-pole time constant -> the node's lag time (to -60 dB: 6.9 time constants)
    put('Glide', 6.9 * g('glide', 0.0017) if g('glide', 0.0017) > 0.003 else 0.0)
    if 'Comb_Glide' in schema:
        put('Comb_Glide', state['Glide'])

    # ── source ──
    wave = int(round(g('oscwave', 0)))
    names = {0: 'Saw', 1: 'Saw', 2: 'Pulse', 3: 'Tri', 4: 'Sine', 5: 'White', 6: 'Dust', 7: 'Impulse', 8: 'Saw'}
    for key in ('Saw', 'SuperSaw', 'Pulse', 'Tri', 'Sine', 'White', 'Pink', 'Impulse', 'Dust'):
        put(key, 1.0 if names.get(wave) == key else 0.0)
    pw = g('oscpw', 0.0)
    put('Pulse_Width', clamp((pw + 1.0) / 2.0, 0.01, 0.99))
    if wave == 5:
        rep.limit('source_noise')
    if wave == 6:
        rep.limit('source_geiger')
        # clicks below the lowest note the Box plays: Dust Density (octaves under the note, for all voices: their average)
        short = [(a - b) / 12.0 for a, b in zip(osc_ref, [clamp(q, 0.0, 135.0) for q in osc_box])]
        put('Dust_Density', clamp(sum(short) / len(short), -10.0, 0.0))
    if wave == 8:
        rep.limit('source_two_saws')
    exponent = (1.0 + min(pw, 0.0)) + 15.0 * max(pw, 0.0)
    if g('oscshape', 0) and wave != 2 and abs(exponent - 1.0) > 0.1:
        rep.limit('source_shaper', 'exponent %.2f' % exponent)
    freqs = [440.0 * 2.0 ** ((clamp(p, 0.0, 135.0) - 69.0) / 12.0) for p in osc_box]
    # FM: depth in Hz; the node: 8 x Amount x the voice's frequency
    ratio = 2.0 ** (g('fmratio', 0.0) / 12.0)
    depth = g('fmamp', 0.0) + g('fmlfo2', 0.0) * lo2
    fm_on = wave in (1, 2, 3, 4, 8) and (depth > 1e-6 or abs(g('fmlfo2', 0.0)) > 1e-6 or (g('mono1dest', 0) == 2 and g('mono1amt', 0) > 0) or (g('mono2dest', 0) == 2 and g('mono2amt', 0) > 0))
    # Saw and Pulse: the Box's are band-limited (Saw.ar / Pulse.ar: 5 dB under the ensemble's and duller at the top);
    # with FM On it plays its plain ramp / pulse, which has the ensemble's amplitude and all its partials: so FM is
    # switched on for them, with no depth where the preset has none
    # (Not for voices that stay phase-locked an exact octave apart: every voice of both instruments starts its cycle
    # with the note, the Box's plain ramp half a cycle away from the ensemble's, and octave-related voices then add
    # up differently: 7 dB less for a stack of minor thirds over six octaves. The band-limited Saw matched there; it
    # is 6 dB under the ensemble's, which Osc Amp cannot always make up: the resonator then sees less.)
    drifting = det['osc'] > 0 or g('oscvib', 0.0) > 0 or (abs(g('osclfo2', 0.0)) > 0 and hi2 != lo2 and g('lfo2spread', 0.0) != 0)
    distinct = sorted({round(p, 3) for p in osc_box})
    octaves = any(abs((b - a) / 12.0 - round((b - a) / 12.0)) < 1e-3 for i, a in enumerate(distinct) for b in distinct[i + 1:])
    drifting = drifting or not octaves
    plain = names.get(wave) in ('Saw', 'Pulse') and (fm_on or drifting)
    put('FM_On', bool(fm_on or plain))
    put('FM_Ratio', clamp(ratio, 0.0625, 32.0))
    put('FM_Ratio_Snap', False)
    put('FM_Feedback', 0.0)
    put('FM_Amount', [clamp(depth / (8.0 * f), 0.0, 1.0) for f in freqs] if fm_on else 0.0)
    mean_f = math.exp(sum(math.log(f) for f in freqs) / len(freqs))
    if fm_on:
        rep.limit('fm_depth')
        if g('fmlfo2', 0.0):
            route(1, 'FM Amt', g('fmlfo2') * (hi2 - lo2) / (8.0 * mean_f))

    # ── filters ──
    put('Filter_Model', 1)
    put('Post_Filter_Model', 1)
    put('Filter_On', True)
    put('Post_Filter_On', True)
    put('Filter_Type', FILTER_TYPES[int(clamp(round(g('pretype', 2)), 0, 5))])
    put('Post_Type', FILTER_TYPES[int(clamp(round(g('posttype', 2)), 0, 5))])
    pre_kind, post_kind = int(clamp(round(g('pretype', 2)), 0, 5)), int(clamp(round(g('posttype', 2)), 0, 5))
    pre_cut = g('precut', 120.0) + g('premod1', 0.0) * lo1 + g('premod2', 0.0) * lo2
    post_cut = 20.0 + 100.0 * g('cut', 1.0) + g('postmod1', 0.0) * lo1 + g('postmod2', 0.0) * lo2
    fit_pre = filter_fit(pre_kind, pre_cut, g('preres', 0.0)) if calibrate_filters else (pre_cut, g('preres', 0.0), 0.0)
    fit_post = filter_fit(post_kind, post_cut, g('postres', 0.0)) if calibrate_filters else (post_cut, g('postres', 0.0), 0.0)
    put('Cutoff', fit_pre[0])
    put('Resonance', fit_pre[1])
    put('Post_Cutoff', fit_post[0])
    put('Post_Resonance', fit_post[1])
    put('Key_Track', 0.0)
    put('Post_Key_Track', 0.0)
    rep.limit('filter_model')
    for source, (pre_amt, post_amt, lo, hi) in ((0, (g('premod1', 0.0), g('postmod1', 0.0), lo1, hi1)), (1, (g('premod2', 0.0), g('postmod2', 0.0), lo2, hi2))):
        if pre_amt:
            route(source, 'Cutoff', pre_amt * (hi - lo))
        if post_amt:
            route(source, 'Post Cut', post_amt * (hi - lo))
    if g('postrnd', 0):
        rep.limit('post_rndm')
    # the POST-CUT envelope (x velocity): Env 1
    seven = lambda tau, top: min(top, 7.0 * tau)
    if g('postenv', 0.0):
        route(SRC_ENV, 'Post Cut', g('postenv'))
    put('Env1_Attack', g('postenva', 0.001))
    put('Env1_Decay', seven(g('postenvd', 0.28), 10.0))
    put('Env1_Sustain', g('postenvs', 1.0))
    put('Env1_Release', seven(g('postenvr', 0.5), 20.0))
    for key, curve in (('Env1_Attack_Curve', 0.0), ('Env1_Decay_Curve', -7.0), ('Env1_Release_Curve', -7.0), ('Env1_Vel', 1.0)):
        if key in schema:
            put(key, curve)

    # ── RingMod ──
    ring = g('ringamt', 0.0)
    mono_ring = any(int(round(g('mono%ddest' % k, 0))) == d and g('mono%damt' % k, 0.0) > 0 for k, d in ((1, 10), (2, 9)))
    put('Ring_Model', 1)
    put('Ring_Pitch_Source', 1)
    put('Ring_Ratio', g('ringratio', 1.0))
    put('Ring_Width', g('ringshape', 0.0))
    put('Ring_Mix', ring)
    put('Ring_Detune', g('ringdet', 0.0))
    put('Ring_On', bool(ring > 1e-6 or mono_ring))
    if ring > 1e-6 or mono_ring:
        rep.limit('ring_place')
        if g('ringdet', 0.0) > 0:
            rep.limit('ring_detune')

    # ── level ──
    # before the resonator: key scaling (Osc "Damp"), LFO 1's share of the source and of the pre tremolo (their
    # averages), the pre tremolo's average; Damp2 scales the whole voice by the resonator set's pitch: per voice
    avg1 = (lo1 + hi1) / 2.0
    pre_share = ((1.0 - g('osclfo1', 0.0)) + g('osclfo1', 0.0) * avg1) * ((1.0 - g('pretremlfo1', 0.0)) + g('pretremlfo1', 0.0) * avg1)
    if (g('osclfo1', 0.0) or g('pretremlfo1', 0.0)) and hi1 != lo1:
        rep.limit('level_before_resonator', 'average %.2f' % pre_share)
    if g('pretrem', 0.0) > 0:
        rep.limit('pre_tremolo', 'depth %g: its average %.2f in Osc Amp' % (g('pretrem'), 1.0 - g('pretrem') / 2.0))
        pre_share *= 1.0 - g('pretrem') / 2.0
    voice = []
    for i in range(n):
        key = max(0.0, 1.0 - g('osckey', 0.0) * ref['osc'][i] / 127.0)
        damp2 = max(0.0, 1.0 - g('combkey', 0.0) * (clamp(ref['comb_tm'][i], 36.0, 96.0) - 36.0) / 60.0)
        # a Saw / Pulse / Triangle / Sine far below hearing (under pitch -12: 4 Hz) is as good as standing still in the
        # ensemble (its pitch has no floor); the Box's would buzz at the lowest note it can play: silent here.
        # (Not the clicks and impulses: a low pitch is their slow rate.)
        still = 0.0 if (osc_ref[i] < -12.0 and wave in (0, 1, 2, 3, 4, 8)) else 1.0
        voice.append(key * damp2 * still)
    if all(w == 0.0 for w in voice):
        voice = [1e-6] * n
    # after POST-CUT: LFO 1's shares (before the saturator; of the post tremolo): the Amp route swings around the middle
    post_lo, post_hi = 1.0, 1.0
    shares = [s for s in (g('presatlfo1', 0.0), g('posttremlfo1', 0.0)) if s > 0]
    for s in shares:
        a, b = share(s, lo1, hi1)
        post_lo, post_hi = post_lo * a, post_hi * b
    if len(shares) > 1 and hi1 != lo1:
        rep.limit('two_level_lfo')
    post_mean = (post_lo + post_hi) / 2.0
    if post_hi != post_lo and post_mean > 1e-9:
        route(0, 'Amp', (post_hi - post_lo) / 2.0 / post_mean, swing=True)
    # the post tremolo: the node's (one sine per voice, each at a random 0 .. rate)
    put('Trem_Depth', g('posttrem', 0.0))
    put('Trem_Rate', g('posttremrate', 2.75) / 2.0)
    put('Trem_Rate_Random', 1.0 if g('posttrem', 0.0) > 0 else 0.0)
    put('Trem_Roundness', 1.0)
    # Amp: (ADSR x velocity x level) ^ curve
    curve = max(0.1, g('ampcurve', 1.0))
    level = g('level', 1.0)
    mono_amp = g('mono1amt', 0.0) if int(round(g('mono1dest', 0))) == 9 else 0.0
    level_lo, level_hi = max(0.0, level), max(0.0, level + mono_amp)
    level_mean = ((level_lo ** curve) + (level_hi ** curve)) / 2.0
    if mono_amp > 0 and level_mean > 1e-9:
        route(2, 'Amp', ((level_hi ** curve) - (level_lo ** curve)) / 2.0 / level_mean, swing=True)
        rep.limit('mono_amp_level')
    if abs(curve - 1.0) > 0.01:
        rep.limit('amp_curve', 'curve %g' % curve)
    put('Amp_Attack', g('attack', 0.001))
    put('Amp_Decay', seven(g('decay', 0.001) / curve, 10.0))
    put('Amp_Sustain', clamp(g('sustain', 1.0), 0.0, 1.0) ** curve)
    put('Amp_Release', seven(g('release', 0.001) / curve, 20.0))
    put('Amp_Attack_Curve', clamp(2.0 * math.log(max(2.0 ** curve - 1.0, 1e-3)), -12.0, 12.0))
    put('Amp_Decay_Curve', -7.0)
    put('Amp_Release_Curve', -7.0)
    if 7.0 * g('decay', 0.001) / curve > 10.0 and g('sustain', 1.0) < 0.999:
        rep.limit('env_range', 'Amp decay time constant %.2f s' % (g('decay') / curve))
    if 7.0 * g('release', 0.001) / curve > 20.0:
        rep.limit('env_range', 'Amp release time constant %.2f s' % (g('release') / curve))
    put('Vel_Sens', 1.0)
    put('Drone', False)
    # panner
    line = channels > 2
    if int(round(g('panlaw', 0))) >= 1:
        pan = [v / n for v in range(1, n + 1)]
        if channels > 2:
            pan = [p / (channels - 1) for p in pan]      # the first two outputs of the line
        if g('stereo', 0.0) > 0:
            rep.limit('panner', '1.7: each place moved by a random +-%g drawn when the ensemble is loaded' % g('stereo'))
        else:
            rep.limit('panner')
    else:
        width = clamp(g('stereo', 1.0), 0.0, 1.0)
        pan = [0.5 * width] * n
        if width > 0 and n > 1:
            route(SRC_RND, 'Pan', 0.5 * width)           # a place 0 .. Stereo along the outputs, drawn on every note
        rep.limit('panner')
    put('Placement', 2)
    put('Pan', pan)
    put('Spread', 1.0)
    put('Spread_Center', 0.0)
    put('Speaker_Layout', 1 if line else 0)
    # the ensemble's level against the Box's, for voices of equal power: groups of voices at one pitch add in
    # amplitude when nothing detunes them
    detuned = det['osc'] > 0 or g('oscvib', 0.0) > 0 or (abs(g('osclfo2', 0.0)) > 0 and hi2 != lo2 and g('lfo2spread', 0.0) != 0)
    groups = {}
    for i, p in enumerate(osc_box):
        groups.setdefault(i if detuned else round(p * 100), []).append(i)
    groups = list(groups.values())
    if int(round(g('panlaw', 0))) >= 1:
        box_gains = box_pan_gains(pan, channels, line)
    else:
        # the Random source spreads the voices over 0 .. width: the average power of that draw
        width = clamp(g('stereo', 1.0), 0.0, 1.0)
        acc = [0.0] * max(1, channels)
        for i in range(200):
            for c, x in enumerate(box_pan_gains([(i + 0.5) / 200 * width], channels, line)[0]):
                acc[c] += x * x / 200
        box_gains = [[math.sqrt(x) for x in acc] for _ in range(n)]
    comp = 1.0 / math.sqrt(max(n / float(channels), 1.0))
    p_ens = power(ensemble_pan_gains(P, n, channels), voice, groups) / (n * n)
    p_box = power(box_gains, voice, groups) * comp * comp
    if len(groups) < n:
        rep.limit('level_law', '%d voices on %d pitches' % (n, len(groups)))
    if wave == 5 and n > 1:
        # Noise: one sequence for every voice: the ensemble's voices add in amplitude (before their resonators)
        p_ens = power(ensemble_pan_gains(P, n, channels), voice, [list(range(n))]) / (n * n)
        p_box = power(box_gains, voice, [[i] for i in range(n)]) * comp * comp
    # velocity: the ensemble's (velocity x level) ^ curve against the Box's velocity x level: right at `velocity`
    vel_curve = (velocity / 127.0) ** (curve - 1.0)
    amp = math.sqrt(p_ens / p_box) * level_mean * post_mean * vel_curve if p_box > 0 else 0.0
    # the source: the Box's oscillator against the ensemble's (amplitude 1 through its shaper)
    source = 10.0 ** (-(0.0 if plain else SOURCE_DB.get(names.get(wave), 0.0)) / 20.0)
    if g('oscshape', 0) and wave != 2:
        source *= shaper_level(wave, exponent)
    # the filters' levels (the Box's ladder against the ensemble's filter): PRE-CUT's before the resonator, POST-CUT's after
    source *= 10.0 ** (fit_pre[2] / 20.0)
    post_db = db(amp / (pre_gain * master)) + fit_post[2] + preset.get('gain_dB', 0.0) + g('outgain', 0.0) if amp > 0 else -200.0
    osc_amp = [pre_gain * source * k_mix * pre_share * w for w in voice]
    if staging != 'post':
        # everything in Osc Amp (no gain stage after the voice): the saturators then see another level
        osc_amp = [a * 10.0 ** (post_db / 20.0) for a in osc_amp]
        post_db = 0.0
    top_amp = max(osc_amp)
    if top_amp > 1.0:
        # Osc Amp ends at 1: the rest after the voice (the resonator then sees less than the ensemble's)
        post_db += db(top_amp)
        osc_amp = [a / top_amp for a in osc_amp]
    in_comb = max(osc_amp) / max(source * pre_share * max(voice + [1e-9]), 1e-9)      # the level in the Box's resonator over the ensemble's
    put('Comb_Sat_Level', P.get('combsat', 48.0) + db(in_comb))
    put('Osc_Amp', [round(a, 6) for a in osc_amp])
    report = dict(pitch_mode=pitch_mode, osc=osc_ref, comb=comb_ref, osc_box=osc_box, comb_box=comb_box, voices=n,
                  osc_amp=max(osc_amp), gain_dB=round(post_db, 2), k_mix=round(k_mix, 4))

    # ── POLY LFO 1 / 2 and MONO LFO 1 / 2 as the Box's LFO 1 .. 4 ──
    def lfo_wave(L, wave, width, smooth_s, rep_code):
        """waves: 0 Saw, 1 Saw Down, 2 Pulse, 3 Triangle, 4 Sine, 5 Random, 6 Brown."""
        model = 3 if wave in (5, 6) else 1
        put(L + 'Model', model)
        put(L + 'Random_Type', 1 if model == 3 else 0)
        put(L + 'Noise', False)
        put(L + 'S&H', 0.0)
        put(L + 'S&H_Glide', 0.0)
        put(L + 'Round', {2: 1.0, 3: 0.0, 0: 0.0, 1: 0.0}.get(wave, 0.5))
        put(L + 'Skew', -1.0 if wave == 0 else 1.0 if wave == 1 else 0.0)
        put(L + 'Width', pulse_duty(width) if wave == 2 else 0.5)
        put(L + 'Centered', True)
        put(L + 'Random_Smooth', clamp(smooth_s, 0.0, 10.0) if model == 3 else 0.0)
        if model == 3 and rep_code:
            rep.limit(rep_code)

    for k in (1, 2):
        L, name = 'LFO%d_' % k, 'lfo%d' % k
        wave = int(round(g(name + 'wave', 4)))
        beats = max(0.125, g(name + 'beats', 8.0))
        # Random: two levels a cycle (the Box's Random model: one per cycle); Brown: one, joined smoothly
        # the Random wave's own low-pass (1000 / rndlp Hz) as the Random model's smoothing time constant; the LFO's
        # smoothing (a one-pole at 1 / Smooth Hz) is the Box LFO's Smooth, the same law
        tau = g(name + 'rndlp', 0.0) / (2.0 * math.pi * 1000.0) if wave == 5 and 0 < g(name + 'rndlp', 0.0) < 9000 else 0.0
        put(L + 'Smooth', g(name + 'smooth', 0.0) if g(name + 'smooth', 0.0) > 0.0005 else 0.0)
        if wave == 6:
            tau = max(tau, beats * 0.25 * 60.0 / 120.0)
        lfo_wave(L, wave, g(name + 'width', 0.0), tau, 'lfo_random_levels')
        put(L + 'Sync', True)
        put(L + 'Beats', beats / 2.0 if wave == 5 else beats)
        spread = g(name + 'spread', 0.0)
        first = 1.0 if (k == 1 and not g('lfo1index', 0)) else 0.0        # LFO 1 counts the voices from 1 (1.7: from 0)
        phase = g(name + 'phase', 0.0) + first * spread / n + (0.5 - pulse_duty(g(name + 'width', 0.0)) / 2.0 if wave == 2 else 0.0)
        put(L + 'Phase', phase % 1.0)
        put(L + 'Spread', abs(spread))
        put(L + 'Invert', 1.0 if (bool(g(name + 'inv', 0)) != (spread < 0)) else 0.0)
        put(L + 'Quantize', n)
        put(L + 'Modulo', n)
        put(L + 'Symmetry', 0)
        put(L + 'Shuffle', 0.0)
        put(L + 'Random', clamp(g(name + 'phrand', 0.0) / n, 0.0, 1.0) if spread else 0.0)
        if g(name + 'symm', 80.0) < n - 1 or g(name + 'wrap', 80.0) < n:
            rep.limit('lfo_fold')
        put(L + 'Detune', g(name + 'rnd', 0.0))
        if g(name + 'rnd', 0.0) > 0:
            rep.limit('lfo_rate_random')
        put(L + 'Pow', [pow_amount(g(name + 'exp', 1.0))])
        put(L + 'BiPow', 0.0)
        steps = g(name + 'steps', 0.0)
        put(L + 'Steps', int(min(32, round(steps) + 1)) if steps >= 1 else 0)
        put(L + 'Gain', 1.0)
        put(L + 'Offset', 0.0)
        if g(name + 'am', 0.0) > 0:
            rep.limit('lfo_am')
        if wave in (5, 6) and g(name + 'exp', 1.0) > 8:
            rep.limit('lfo_random_levels', 'LFO %d: Random through Exp %g: the ensemble\'s fixed levels reach the top often enough to be heard, a uniform random almost never does: far quieter here' % (k, g(name + 'exp')))
        if g(name + 'smooth', 0.0) > 4.0:
            rep.limit('lfo_smooth', 'LFO %d: Smooth %.2f s' % (k, g(name + 'smooth')))
        if g(name + 'sync', 0):
            rep.limit('lfo_sync')
    if g('lfo1gated', 0):
        rep.limit('lfo_gated')

    mono_used = False
    for k in (1, 2):
        L, name, source = 'LFO%d_' % (k + 2), 'mono%d' % k, k + 1
        wave, amount = int(round(g(name + 'wave', 4))), clamp(g(name + 'amt', 0.0), 0.0, 1.0)
        beats = max(0.125, g(name + 'beats', 4.0))
        ease = g(name + 'ease', 0.0)
        hz = (3.0 - 2.0 * ease) if ease <= 1 else (1.0 - 0.99 * (ease - 1.0))
        lfo_wave(L, wave, g(name + 'width', 0.0), 0.0, None)
        put(L + 'Smooth', 1.0 / hz if ease > 0 else 0.0)        # Easing: a low-pass at 3 .. 1 .. 0.01 Hz
        put(L + 'Sync', True)
        put(L + 'Beats', beats)
        put(L + 'Phase', (0.5 - pulse_duty(g(name + 'width', 0.0)) / 2.0) if wave == 2 else 0.0)
        put(L + 'Spread', 0.0)
        put(L + 'Quantize', n)
        put(L + 'Modulo', n)
        y = (1.0 + min(g(name + 'width', 0.0), 0.0)) + 7.0 * max(g(name + 'width', 0.0), 0.0)
        put(L + 'Pow', [pow_amount(y) if wave != 2 else 0.0])
        steps = g(name + 'steps', 0.0)
        put(L + 'Steps', int(min(32, round(steps) + 1)) if steps >= 1 else 0)
        dest = int(round(g(name + 'dest', 0)))
        if dest == 0 or amount <= 0:
            continue
        mono_used = True
        if wave in (5, 6):
            rep.limit('mono_shape')
        if ease > 0 and 1.0 / hz > 4.0:
            rep.limit('lfo_smooth', 'MONO LFO %d easing at %.2f Hz' % (k, hz))
        if g(name + 'gate', 0):
            rep.limit('lfo_sync')
        # "send to" (mono1dest; MONO LFO 2's list has no Amp: its later entries are one lower)
        ring_d, am1_d, sub_d = (10, 11, 13) if k == 1 else (9, 10, 12)
        if dest == 1:
            route(source, 'Post Cut', 60.0 * amount)
        elif dest == 2:
            route(source, 'FM Amt', 5000.0 * amount / (8.0 * mean_f))
        elif dest == 3:
            route(source, 'Comb Mix', amount)
            rep.limit('mix_modulated')
        elif dest in (4, 5):
            rep.limit('pitch_mono_lfo', 'MONO LFO %d on %s' % (k, 'Transpose' if dest == 4 else 'Interval'))
        elif dest == 6:
            route(source, 'Pitch', 12.0 * amount)
            route(source, 'Comb Pitch', 12.0 * amount)
        elif dest == 7:
            route(source, 'PW', amount)
        elif dest == 8:
            route(source, 'Cutoff', 100.0 * amount)
        elif dest == 9 and k == 1:
            pass                                          # Amp: routed with the level above
        elif dest == ring_d:
            route(source, 'Ring Mix', amount)
        elif dest in (am1_d, am1_d + 1, sub_d):
            rep.limit('mono_dest')

    # ── DELTA: how fast LFO 1 x mix + LFO 2 x mix moves ──
    delta_to = [(g('oscdelta', 0.0), 'Pitch'), (g('combdelta', 0.0), 'Comb Pitch'), (g('postdelta', 0.0), 'Post Cut')]
    put('Delta_LFO_A', 0)
    put('Delta_LFO_B', 1)
    put('Delta_Mix_A', clamp(g('deltalfo1', 0.0) * (hi1 - lo1), 0.0, 1.0))
    put('Delta_Mix_B', clamp(g('deltalfo2', 0.0) * (hi2 - lo2), 0.0, 1.0))
    put('Delta_Window', clamp(1000.0 * g('deltatime', 1.0), 1.0, 1000.0))
    put('Delta_Gain', g('deltagain', 0.0))
    if g('deltagain', 0.0) > 0 and any(abs(a) > 1e-6 for a, t in delta_to):
        for amount, target in delta_to:
            if abs(amount) > 1e-6:
                route(SRC_DELTA, target, amount)
        if abs(g('deltapow', 1.0) - 1.0) > 0.01 or g('deltalp', 0.0) > 0:
            rep.limit('delta')

    # ── SubOSC ──
    sub = g('sublevel', 0.0)
    put('Sub_On', bool(sub > 1e-6))
    # its pitch: 12 x octave + 12 + semitones over the Global Pitch (0 at the played note 60): against the played note
    put('Sub_Transpose', 12.0 * g('suboct', 1.0) + 12.0 + g('subsemi', 0.0) + gp - 60.0)
    put('Sub_Attack', state['Amp_Attack'])
    put('Sub_Decay', state['Amp_Decay'])
    put('Sub_Sustain', state['Amp_Sustain'])
    put('Sub_Release', max(state['Amp_Release'], seven(g('subrelease', 1.0), 20.0)))
    for key, value in (('Sub_Attack_Curve', state['Amp_Attack_Curve']), ('Sub_Decay_Curve', -7.0), ('Sub_Release_Curve', -7.0)):
        put(key, value)
    sub_level = 0.0
    if sub > 1e-6:
        # the ensemble: Sub Level x the peak of each output (before Amp). The peak is taken as 3 x the RMS of N voices
        # of RMS 0.5 summed as above; the Box plays the sine on every voice lane (they add in amplitude) x Master.
        peak = 3.0 * 0.5 * math.sqrt(p_ens / max(1, channels))
        lanes = sum(box_gains[i][0] for i in range(n)) * comp
        sub_level = sub * peak * level_mean / max(lanes * master * 10.0 ** (post_db / 20.0), 1e-9)
        rep.limit('sub_follow', 'Sub Level %g x an estimated peak of %.3f' % (sub, peak))
        rep.inferred.append('Sub Level (the ensemble\'s follows the sound\'s peak: estimated)')
    put('Sub_Level', sub_level)

    # ── effects: the 1.7 stages fitted to the Box's (conv_fx17), then the level correction ──
    for key, value in fx.items():
        if key in schema:
            put(key, value)
    for key in ('Comp_On', 'EQ_On', 'Echo_On', 'Reverb_On', 'Blur_On', 'Shaper_On'):
        if key in schema and key not in fx:
            put(key, False)
    if any(fx.get(key) for key in ('Comp_On', 'EQ_On', 'Echo_On', 'Reverb_On')) or preset.get('notes'):
        if any('cabinet' in t or 'reverb' in t or 'compressor' in t or 'delay' in t or 'Micro Space' in t for t in preset.get('notes', [])):
            rep.limit('fx')
    left = post_db
    if abs(left) >= 0.05:
        if state.get('Comp_On'):
            # the level into the compressor is `left` dB off the ensemble's: its threshold moves with it and the
            # make-up takes the gain
            move = clamp(state['Comp_Threshold'] - left, -60.0, 0.0) - state['Comp_Threshold']
            put('Comp_Threshold', state['Comp_Threshold'] + move)
            gain = clamp(state['Comp_Makeup'] - move, -24.0, 24.0) - state['Comp_Makeup']
            put('Comp_Makeup', state['Comp_Makeup'] + gain)
            left -= gain
            if abs(move + gain) > 0.05:
                rep.notes.append('compressor: threshold moved %.1f dB, make-up %.1f dB: the two do not cancel' % (move, gain))
        if abs(left) >= 0.05 and not state.get('EQ_On'):
            # a flat gain: the high shelf from 20 Hz up, then the low shelf from 20 kHz down (24 dB each)
            shelf = clamp(left, -24.0, 24.0)
            put('EQ_On', True)
            for band in ('EQ_Low', 'EQ_Lo_Mid', 'EQ_Mid', 'EQ_Hi_Mid'):
                put(band, 0.0)
            put('EQ_High', shelf)
            put('EQ_High_Freq', 20.0)
            put('EQ_High_Slope', 1.0)
            left -= shelf
            if abs(left) >= 0.05:
                shelf = clamp(left, -24.0, 24.0)
                put('EQ_Low', shelf)
                put('EQ_Low_Freq', 20000.0)
                put('EQ_Low_Slope', 1.0)
                left -= shelf
        elif abs(left) >= 0.05 and not state.get('Comp_On'):
            # the EQ is the preset's own: the compressor at ratio 1 as a gain
            makeup = clamp(left, -24.0, 24.0)
            put('Comp_On', True)
            put('Comp_Ratio', 1.0)
            put('Comp_Threshold', 0.0)
            put('Comp_Knee', 0.0)
            put('Comp_Makeup', makeup)
            put('Comp_Auto_Makeup', False)
            put('Comp_Mix', 1.0)
            left -= makeup
        if left <= -0.05 and max(state['Osc_Amp']) > 0:
            # what is left of a cut: in Osc Amp (the resonator's saturator then sees that much less)
            put('Osc_Amp', [a * 10.0 ** (left / 20.0) for a in state['Osc_Amp']])
            put('Comb_Sat_Level', state['Comb_Sat_Level'] + left)
            rep.notes.append('%.1f dB of the level in Osc Amp (the gain stages were full)' % left)
            left = 0.0
        if abs(left) >= 0.05:
            rep.limit('level_range', '%.1f dB not placed' % left)
    report['gain_unplaced_dB'] = round(left, 2) if abs(left) >= 0.05 else 0.0

    # ── the slot ──
    for i, x in enumerate(matrix):
        if abs(x) > 1.0:
            rep.clipped.append(dict(control='route %s -> %s' % (i // len(TARGETS), TARGETS[i % len(TARGETS)]), wanted=round(x, 4), used=clamp(x, -1.0, 1.0)))
            matrix[i] = clamp(x, -1.0, 1.0)
    params.append({'key': '@routes', 'pol': 1, 'bipolar': sorted(bipolar)})
    params.append({'key': '@span'})
    for pre in ('Osc_Map_', 'Comb_Map_'):
        state[pre + 'Version'] = 2
    slot = dict(name=preset['name'], controls=state, matrix=matrix, params=params, lfos=4 if mono_used else 2, envs=1, exts=0, voices=n)
    report.update(limits=rep.limits, clipped=rep.clipped, inferred=sorted(set(rep.inferred)), notes=rep.notes)
    return slot, report
