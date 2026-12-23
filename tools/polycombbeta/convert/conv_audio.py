"""PolyComb 10 -> PolycombBetaBox, the audio path: sound source, shaper, FM amounts, PRE-CUT / POST-CUT (types, resonance,
LFO amounts, the cutoff envelope), tremolos, resonator (both circuits, mix, shares, Damp2), voices, panning, Amp.

    convert(reader) -> {SynthDef control name: value}

Laws: ens/spec/osc_filters.md (each checked on Reaktor); fader values go through Reaktor's quantization (quant.py).
Not here: pitch sets and sequencers (conv_pitch), the LFOs and where the mono LFOs go (conv_mod).
"""
import math

from quant import fader

C = '/Instrument#5/Comb_oscillator#60'
OSC, FM, PRE, POST = C + '/Osc#94', C + '/Osc#94/FM#15398', C + '/PRE-CUT#79', C + '/POST-CUT#110'
PRET, POSTT, RES, AMP = C + '/Pre-trem#122767', C + '/Post-trem#66341', C + '/Reson#50166', '/Instrument#5/Amp#7228'

# Switch#29388 (second "Shape"): these entries pass the source through the x^y shaper, the others pass it directly
SHAPED = (1, 4, 5, 6, 8)
# the Comb2's own loss per turn beyond its Feed table, measured on Reaktor by ring-out (-0.0045 dB at two pitches)
COMB2_TURN = 0.9995
VELOCITY = 96      # the sandglassdust project plays these presets at velocity 96


def seconds(knob):
    """The ensemble's ADSR time knobs (0..80): 1 ms * 10^(x / 20)."""
    return round(0.001 * 10 ** (knob / 20.0), 6)


def comb2_table(feed):
    """Comb2: Feed -> the loop gain its Scanner and "Scale convex" macro give (1.000387 from Feed 0.875 up)."""
    points = [0, 0.25, 0.6, 0.81, 0.88, 0.98, 0.99, 1.012]
    p = min(7.0, max(0.0, 8.0 * feed))
    k = min(6, int(p))
    x = 0.989 * (points[k] + (p - k) * (points[k + 1] - points[k]))
    return 1.0 - 10 ** (-7.0 * x / 20.0) * (1.0 - x)


def comb2_gain(feed):
    """The SynthDef's combgain: the loop gain that plays (the UGen stops at 0.9999)."""
    return round(min(0.9999, max(0.0, comb2_table(feed) * COMB2_TURN)), 6)


def entry(reader, path, default):
    v = reader.value(path, default)
    return default if v is None else int(round(v))


def on(reader, path):
    """A Button: stored as 0.5 (or 1) when on."""
    v = reader.value(path, 0)
    return 1 if (v or 0) > 0 else 0


def convert(reader):
    f = lambda path, default=0.0: fader(reader, path, default)
    out = {}
    # ── source ──
    out['oscwave'] = min(7, max(0, entry(reader, OSC + '/Switch#104', 1) - 1))     # ids 1..8 = Saw SawFM Pulse Triangle Sine Noise Geiger Impulse
    out['oscshape'] = 1 if entry(reader, OSC + '/Switch#29388', 1) in SHAPED else 0
    out['oscpw'] = f(OSC + '/Fader#15422')
    out['fmratio'] = f(FM + '/Fader#15399')
    out['fmamp'] = f(FM + '/Fader#15416')
    out['fmlfo2'] = f(FM + '/Fader#122764')
    out['osclfo1'] = f(OSC + '/Fader#106726', 1.0)
    out['osckey'] = f(OSC + '/Fader#118565')
    out['osclevel'] = 1.0
    # ── PRE-CUT ──
    out['pretype'] = min(5, max(0, entry(reader, PRE + '/List#85', 3) - 1))        # ids 1..6 = hp2 bp2 lp2 bp4 bl4 lp4
    out['precut'] = f(PRE + '/Fader#83', 120.0)
    out['preres'] = f(PRE + '/Fader#84')
    out['premod2'] = f(PRE + '/Fader#72773')
    out['premod1'] = f(PRE + '/Fader#118464')
    # ── POST-CUT ──
    out['posttype'] = min(5, max(0, entry(reader, POST + '/List#115', 3) - 1))
    out['cut'] = round((f(POST + '/Fader#128', 120.0) - 20.0) / 100.0, 6)
    out['postres'] = f(POST + '/Fader#114')
    out['postmod2'] = f(POST + '/Fader#553')
    out['postmod1'] = f(POST + '/Fader#118460')
    out['postenv'] = f(POST + '/Fader#5425')
    out['postenva'] = seconds(f(POST + '/Fader#5417', 60.0))
    out['postenvd'] = seconds(f(POST + '/Fader#5418', 49.0))
    out['postenvs'] = f(POST + '/Fader#5419', 1.0)
    out['postenvr'] = seconds(f(POST + '/Fader#5420', 54.0))
    out['postrnd'] = on(reader, POST + '/Button#45633')
    # (D>C, Fader#36839, multiplies a Receive without a Send: no effect in any preset)
    # ── tremolos ──
    out['pretrem'] = f(PRET + '/Fader#122769')
    out['pretremrate'] = f(PRET + '/Fader#122778')
    out['pretremlfo1'] = f(PRET + '/Fader#122792')
    out['posttrem'] = f(POSTT + '/Fader#66343')
    out['posttremrate'] = f(POSTT + '/Fader#66352')
    out['posttremlfo1'] = f(POSTT + '/Fader#106789', 1.0)
    # ── resonator ──
    feed = f(RES + '/Fader#106781')
    out['combtype'] = 0 if on(reader, RES + '/Button#70972') else 1            # "carbon" on = Comb2, off = Color
    out['combgain'] = comb2_gain(feed)
    out['combfb'] = feed
    out['combshelf'] = -0.5
    out['combsat'] = f(RES + '/Sat Lvl#50177', 48.0)
    out['color'] = f(RES + '/Fader#68452')
    out['combmix'] = f(RES + '/Fader#106782')
    out['combmixlfo1'] = f(RES + '/Fader#81121')
    out['combmixmod'] = f(RES + '/Fader#126985')
    out['combkey'] = f(RES + '/Fader#106735')
    out['mixlaw'] = 1                                                            # the ensemble's Crossfade is equal power
    # ── voices, panning, Amp ──
    out['voices'] = int(min(24, max(1, math.floor(24.0 * f('/Instrument#5/Fader#47742', 1.0) + 0.5))))
    out['stereo'] = f('/Instrument#5/Fader#15427', 1.0)
    out['attack'] = seconds(f(AMP + '/Fader#7233'))
    out['decay'] = seconds(f(AMP + '/Fader#7234'))
    out['sustain'] = f(AMP + '/Fader#7235', 1.0)
    out['release'] = seconds(f(AMP + '/Fader#7236'))
    out['level'] = f(AMP + '/Fader#7975', 1.0)
    out['ampcurve'] = f(AMP + '/Fader#21444', 1.0)
    out['velocity'] = VELOCITY
    return out
