# PRISM on ONE note lane: Reaktor Prism ("Farewell", the sandglassdust Arpegi state) for any pitch, 6 voices allocated by the note
# track, as a graph of existing SynthDefs plus one Formula node. Shared by make_macros.py (the library macro) and
# prism_onelane_snippet.py (a local copy inside the song's track macro). Design and measurements: README.md.
#
#   Pitch, Gate, Velocity (6 voices) ─► Formula ─► per voice and partial: frequency, decay (held while the gate is up, released
#                                                  after), amplitude; per voice: exciter trigger, decay time, HP / LP cutoffs
#   EventADSR (burst) ─► Delay (Onset Delay, 20 ms) ─► Noise.Levels                       ┐
#                     └► LinearGain (x 0.65) ─► AudioMerge ──┴► HPF ─► LPF ─► CustomResonatorFreqs (6 x 18) ─► ChannelMapper (sum)
#   ─► ChannelDuplicator (L = R) ─► MetaVerb ─► soft clip y = c - 4/27 c^3, c = clip(x, +-1.5) ─► LinearGain (Level) ─► Out
import os, json
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
TABLE = os.path.join(os.path.dirname(HERE), 'prism', 'onelane', 'prism_onelane.json')
T = json.load(open(TABLE))
V = 6                    # Prism's voices: the note track allocates them (free the longest, else the oldest taken)
NP = 18                  # resonators per voice: partials 1..13 and the cluster of 5 above the 13th
SR = 44100.0
REVERB = dict(size=0.73, locut=0.305, hicut=0.555, mix=0.65, lforate=1.046)   # the state's values (Prism's Metaverb 2.7b = the MetaVerb SynthDef); Lforate: Prism's LFO runs 1.046 x MetaVerb's
ONSET_DELAY = 20.0       # ms: the burst reaches the resonators this much after the note-on, once they and the exciter filters have retuned (their parameters glide over 1/30 s and 50 ms)
LAG_COMP = (1.0 / 30) / np.log(1000) * np.log(1 / T['hold'])   # s: a decay switching from hold to release glides (1/30 s Lag): the level then stands this x the release rate (dB/s) higher
# The amplitudes make the release (the bulk of a note's sound) Prism's: the burst comes Onset Delay late but the note-off does not
# (the release starts that much earlier in the voice's life: + release - hold rate x delay), the decay's glide (- release rate x LAG_COMP).
# While the key is held the faster partials then sit up to (release rate x 8 ms) dB above Prism.
CLIP = dict(limit=1.5, cubic=4.0 / 27.0)                           # Prism's output soft clip
DESCRIPTION = ("Reaktor Prism 'Farewell' (sandglassdust Arpegi) for any pitch: 6 voices on one note lane (Pitch, Gate, Velocity), a noise "
               "burst into 18 modal resonators per voice fitted on Prism from note 30 to 102 (held while the key is down), Prism's "
               "reverb and soft clip. Level, Decay, Brightness, Reverb Mix, Reverb Size.")


def _num(x):
    """a number the Formula's tokenizer reads: no exponent notation (1e-05 would be read as 1, e, -05)"""
    return np.format_float_positional(float(x), precision=10, unique=False, fractional=False, trim='-') if x != 0 else '0'


def _vec(xs):
    return '[' + ', '.join(_num(x) for x in xs) + ']'


def formula_text():
    """The Formula node's program. Inputs: pitch, gate, vel (6 each), decay (scale), bright (dB per octave / 6.02). Outputs (108 =
    voice-major 6 x 18, as CustomResonatorFreqs reads them): freqs, decays, amps; (6): trig, tau, hp, lp."""
    lv = np.array(T['level_poly'])          # [k][a3, a2, a1, a0] in the clamped pitch
    gp = np.array(T['g_poly'])              # [k][c6 .. c0] in x = (pitch - 66) / 42
    c = T['cents_poly']
    gx0, gxs = T['g_x']
    L = ["$i1.label=pitch; $i2.label=gate; $i3.label=vel; $i4.label=decay; $i5.label=bright; $i6.label=onset;",
         "$o1.label=freqs; $o2.label=decays; $o3.label=amps; $o4.label=trig; $o5.label=tau; $o6.label=hp; $o7.label=lp;",
         "idx = indices(repeat(0, %d)); v = floor(idx / %d); k = idx - v * %d;" % (V * NP, NP, NP),
         "p = at(pitch, v); g = at(gate, v); vl = clamp(at(vel, v) * 127, 1, 127);",
         # tuning: equal temperament, slightly stretched (cubic in cents), the same partial ratios at every pitch
         "f0 = 440 * 2 ^ ((p - 69) / 12 + (((%s * p + %s) * p + %s) * p + %s) / 1200);" % tuple(_num(x) for x in c),
         "f = f0 * at(%s, k);" % _vec(T['ratios']),
         # decay: x k_partial per partial, x k_semitone per semitone; while the gate is up the partial holds (hold x the rate)
         "rate = %s * %s ^ k * %s ^ (p - 61);" % (_num(T['rate1_61']), _num(T['k_partial']), _num(T['k_semitone'])),
         "rel = 60 / rate * decay;",
         "dc = if(g > 0, rel / %s, rel);" % _num(T['hold']),
         # level at the note-off (Prism, cubic in the pitch held to the measured range) - the resonator's gain (polynomial) - the filters
         "pc = clamp(p, %g, %g);" % tuple(T['level_clamp']),
         "pw = ((at(%s, k) * pc + at(%s, k)) * pc + at(%s, k)) * pc + at(%s, k);" % tuple(_vec(lv[:, j]) for j in range(4)),
         "x = (p - %g) / %g;" % (gx0, gxs),
         "gr = at(%s, k);" % _vec(gp[:, 0])]
    for j in range(1, gp.shape[1]):
        L.append("gr = gr * x + at(%s, k);" % _vec(gp[:, j]))
    L += ["fhp = %g * f0; flp = min(%g * f0, 20000);" % (T['hp'], T['lp']),
          "tf = tan(pi * min(f, 0.499 * %g) / %g); th = tan(pi * min(fhp, 0.499 * %g) / %g); tl = tan(pi * min(flp, 0.499 * %g) / %g);" % ((SR,) * 6),
          "fl = 10 * log(1 + (th / tf) ^ 4) / log(10) + 10 * log(1 + (tf / tl) ^ 4) / log(10);",
          # velocity: Prism's exciter gets darker and softer (measured at pitch 61, the same in ratio terms everywhere)
          "dv = at(%s, k) * ((127 - vl) / %s) ^ %s;" % (_vec(T['vel_tilt']), _num(127 - T['vel_ref']), _num(T['vel_gamma'])),
          "db = pw - gr + fl + dv + bright * 6.0206 * log(at(%s, k)) / log(2) + rate / decay * (%s * onset / 1000 - %s);" % (_vec(T['ratios']), _num(1 - T['hold']), _num(LAG_COMP)),
          "amps = 10 ^ (db / 20) * (f < %g);" % (0.45 * SR),
          "freqs = min(f, %g); decays = dc;" % (0.45 * SR),
          # per voice: the burst is triggered by the gate's rise and decays on its own (time constant shorter on high notes)
          "trig = ceil(clamp(gate, 0, 1));",
          "pv = pitch; f0v = 440 * 2 ^ ((pv - 69) / 12);",
          "tau = %g * 2 ^ (%g * (pv - 60) / 12);" % (T['tau0'], T['tau_oct']),
          "hp = %g * f0v; lp = min(%g * f0v, 20000)" % (T['hp'], T['lp'])]
    return '\n'.join(L)


def arrays(pitch, gate, vel, decay=1.0, bright=0.0, onset=ONSET_DELAY):
    """numpy mirror of formula_text() (float64): {name: values}. Used by the offline renders; checked against the real evaluator."""
    pitch = np.asarray(pitch, float); gate = np.asarray(gate, float); vel = np.asarray(vel, float)
    pick = lambda a, i: a[np.minimum(i, len(a) - 1)]
    idx = np.arange(V * NP); v = idx // NP; k = idx - v * NP
    p = pick(pitch, v); g = pick(gate, v); vl = np.clip(pick(vel, v) * 127, 1, 127)
    rat = np.array(T['ratios'])[k]
    f0 = 440 * 2 ** ((p - 69) / 12 + np.polyval(T['cents_poly'], p) / 1200); f = f0 * rat
    rate = T['rate1_61'] * T['k_partial'] ** k * T['k_semitone'] ** (p - 61); rel = 60 / rate * decay
    dc = np.where(g > 0, rel / T['hold'], rel)
    pc = np.clip(p, *T['level_clamp']); lv = np.array(T['level_poly'])[k]
    pw = ((lv[:, 0] * pc + lv[:, 1]) * pc + lv[:, 2]) * pc + lv[:, 3]
    x = (p - T['g_x'][0]) / T['g_x'][1]; gp = np.array(T['g_poly'])[k]
    gr = gp[:, 0]
    for j in range(1, gp.shape[1]): gr = gr * x + gp[:, j]
    fhp = T['hp'] * f0; flp = np.minimum(T['lp'] * f0, 20000.0)
    t = lambda y: np.tan(np.pi * np.minimum(y, 0.499 * SR) / SR)
    fl = 10 * np.log10(1 + (t(fhp) / t(f)) ** 4) + 10 * np.log10(1 + (t(f) / t(flp)) ** 4)
    dv = np.array(T['vel_tilt'])[k] * ((127 - vl) / (127 - T['vel_ref'])) ** T['vel_gamma']
    db = pw - gr + fl + dv + bright * 6.0206 * np.log2(rat) + rate / decay * ((1 - T['hold']) * onset / 1000 - LAG_COMP)
    f0v = 440 * 2 ** ((pitch - 69) / 12)
    return dict(freqs=np.minimum(f, 0.45 * SR), decays=dc, amps=10 ** (db / 20) * (f < 0.45 * SR), trig=np.ceil(np.clip(gate, 0, 1)),
                tau=T['tau0'] * 2 ** (T['tau_oct'] * (pitch - 60) / 12), hp=T['hp'] * f0v, lp=np.minimum(T['lp'] * f0v, 20000.0))


def build(c, x0, y0, routers=True, nums=None, add=None):
    """Adds the design to canvas `c` (macrolib.Canvas or gen.py's Canvas: add(typ, num, params, xy) -> key; cable(a, ap, b, bp)).
    routers=True: Pitch / Gate / Velocity and the sound controls as Router v_f / Router f, audio out as Router ScBus "Out" (the
    library macro); False: no routers for the notes (the timeline binds the Formula's pitch / gate / vel directly), the sound
    controls as routers all the same. Returns dict of the node keys (formula, out = the last audio node, router keys...).
    Grid: columns of 460, rows of 430; inputs on the left, output on the right."""
    DX, DY = 460.0, 430.0; pos = lambda col, row: (x0 + DX * col, y0 + DY * row)
    nums = {} if nums is None else nums
    def node(typ, params, xy, h=None):
        n = nums.setdefault(typ, 1); nums[typ] = n + 1
        p = dict(params); p.setdefault('expanded', True)
        try: return c.add(typ, n, p, xy, h=h)
        except TypeError: return c.add(typ, n, p, xy)        # gen.py's Canvas has no height hint
    vec = lambda x, n=V: [float(x)] * n
    a0 = arrays([60.0] * V, [0.0] * V, [1.0] * V)
    K = {}
    # ---- column 0: routers; column 1: the Formula
    def vf(name, value, lo, hi, row):
        v = value if isinstance(value, (list, tuple)) else [value]
        return node('Router v_f', {"Exclude_From_Snapshots": "0", "Name": name, "Value": [float(x) for x in v], "Min": [float(lo)] * len(v),
                                   "Max": [float(hi)] * len(v)}, (x0, y0 + 120.0 * row), h=80.0)
    def rf(name, value, lo, hi, row):
        return node('Router f', {"Exclude_From_Snapshots": "0", "Name": name, "Value": str(value), "Min": str(lo), "Max": str(hi)}, (x0, y0 + 120.0 * row), h=80.0)
    row = 0
    if routers:
        K['pitch'] = vf('Pitch', vec(60.0), 0, 127, 0); K['gate'] = vf('Gate', vec(0.0), 0, 1, 1); K['velocity'] = vf('Velocity', vec(1.0), 0, 1, 2); row = 3
    K['level'] = vf('Level', 1.0, 0.0, 4.0, row); K['decay'] = vf('Decay', 1.0, 0.1, 10.0, row + 1); K['bright'] = vf('Brightness', 0.0, -1.0, 1.0, row + 2)
    K['rmix'] = rf('Reverb Mix', REVERB['mix'], 0.0, 1.0, row + 3); K['rsize'] = rf('Reverb Size', REVERB['size'], 0.0, 1.0, row + 4)
    K['onset'] = vf('Onset Delay', ONSET_DELAY, 0.0, 100.0, row + 5)
    fm = node('Formula', {"Formula": formula_text(), "Formula_Name": "prism", "Editor_Lines": "10", "Editor_Width": "460", "Editor_Font_Size": "12",
                          "Auto_Line_Wrap": "1", "pitch": vec(60.0), "gate": vec(0.0), "vel": vec(1.0), "decay": [1.0], "bright": [0.0],
                          "onset": [ONSET_DELAY]}, pos(1, 0), h=760.0)
    K['formula'] = fm
    if routers:
        c.cable(K['pitch'], 'Value', fm, 'pitch'); c.cable(K['gate'], 'Value', fm, 'gate'); c.cable(K['velocity'], 'Value', fm, 'vel')
    c.cable(K['decay'], 'Value', fm, 'decay'); c.cable(K['bright'], 'Value', fm, 'bright')
    # ---- the voice (row 0) and the exciter (rows 1, 2)
    env = node('SC EventADSR*', {"N_Chan": str(V), "Trigger": [0] * V, "Gate": [1] * V, "Attack": vec(0.01), "Decay": [float(x) for x in a0['tau']],
                                 "Sustain": vec(0.0), "Release": vec(1.0), "Peak": vec(1.0)}, pos(2, 1))
    dly = node('SC Delay*', {"N_Chan": str(V), "Delayms": vec(ONSET_DELAY), "Mix": vec(1.0)}, pos(2, 2))   # the burst waits for the retune
    noi = node('SC Noise*', {"N_Chan": str(V), "Type": 0, "Density": vec(0.5), "Levels": vec(0.0)}, pos(3, 1))
    imp = node('SC LinearGain*', {"N_Chan": str(V), "Gain": vec(T['imp'])}, pos(3, 2))
    mrg = node('SC AudioMerge*', {"N_Chan": str(V), "On": "1", "nInputs": "2"}, pos(4, 1))
    hp = node('SC HPF*', {"N_Chan": str(V), "Freq": [float(x) for x in a0['hp']], "Drywet": vec(1.0)}, pos(5, 1))
    lp = node('SC LPF*', {"N_Chan": str(V), "Freq": [float(x) for x in a0['lp']], "Drywet": vec(1.0)}, pos(6, 1))
    res = node('SC CustomResonatorFreqs*', {"N_Chan": str(V), "Partials": str(NP), "Freqarray": [float(x) for x in a0['freqs']],
                                            "Decayarray": [float(x) for x in a0['decays']], "Amparray": [float(x) for x in a0['amps']],
                                            "Levels": vec(1.0), "Mix": vec(1.0), "Send": vec(1.0)}, pos(7, 0))
    mono = node('SC ChannelMapper*', {"N_Chan": str(V), "Mapping": [1] * V, "Gaincomp": [0] * V}, pos(8, 0))
    dup = node('SC ChannelDuplicator*', {"N_Chan": "2", "Idx": [0, 0]}, pos(9, 0))
    rev = node('SC MetaVerb*', {"N_Chan": "2", "On": "1", "Size": REVERB['size'], "Locut": REVERB['locut'], "Hicut": REVERB['hicut'], "Mix": REVERB['mix'],
                              "Lforate": REVERB['lforate']}, pos(10, 0))
    clp = node('SC ClipMinMax*', {"N_Chan": "2", "Min": [-CLIP['limit']] * 2, "Max": [CLIP['limit']] * 2}, pos(11, 0))
    cub = node('SC UnaryOps*', {"N_Chan": "2", "Operation": 4}, pos(11, 1))
    c3 = node('SC LinearGain*', {"N_Chan": "2", "Gain": [CLIP['cubic']] * 2}, pos(12, 1))
    sub = node('SC Arithmetic*', {"N_Chan": "2", "Operation": 1}, pos(12, 0))
    out = node('SC LinearGain*', {"N_Chan": "2", "Gain": [1.0, 1.0]}, pos(13, 0))
    for a, ap, b, bp in ((env, 'Out', dly, 'In'), (dly, 'Out', noi, 'Levels'), (dly, 'Out', imp, 'In'), (K['onset'], 'Value', dly, 'Delayms'), (K['onset'], 'Value', fm, 'onset'), (noi, 'Out', mrg, 'In1'), (imp, 'Out', mrg, 'In2'),
                         (mrg, 'Out', hp, 'In'), (hp, 'Out', lp, 'In'), (lp, 'Out', res, 'In'), (res, 'Out', mono, 'In'), (mono, 'Out', dup, 'In'),
                         (dup, 'Out', rev, 'In'), (rev, 'Out', clp, 'In'), (clp, 'Out', sub, 'In1'), (clp, 'Out', cub, 'In'), (cub, 'Out', c3, 'In'),
                         (c3, 'Out', sub, 'In2'), (sub, 'Out', out, 'In'),
                         (fm, 'freqs', res, 'Freqarray'), (fm, 'decays', res, 'Decayarray'), (fm, 'amps', res, 'Amparray'),
                         (fm, 'trig', env, 'Trigger'), (fm, 'tau', env, 'Decay'), (fm, 'hp', hp, 'Freq'), (fm, 'lp', lp, 'Freq'),
                         (K['level'], 'Value', out, 'Gain'), (K['rmix'], 'Value', rev, 'Mix'), (K['rsize'], 'Value', rev, 'Size')):
        c.cable(a, ap, b, bp)
    K.update(env=env, res=res, out=out, reverb=rev)
    if routers:
        K['router_out'] = node('Router ScBus', {"Exclude_From_Snapshots": "0", "Name": "Out"}, pos(14, 0), h=80.0)
        c.cable(out, 'Out', K['router_out'], 'Value')
    if hasattr(c, 'comment'):
        c.comment("PRISM: Reaktor Prism 'Farewell' (sandglassdust Arpegi) for any pitch. ONE note lane: Pitch / Gate / Velocity of 6 voices "
                  "(the note track allocates them: a 7th note takes the oldest voice, which goes on ringing at the new pitch, as in Prism). "
                  "Formula: per voice and partial the frequency, decay (held while the gate is up) and level, Prism's laws measured from note 30 to 102. "
                  "LIMITS: notes reach the graph on the frame (not timestamped) and the resonators retune with a 33 ms lag "
                  "(CustomResonatorFreqs): see README. Outside 30..102 the levels are those of 30 / 102.", x0, y0 - 330.0, 2200.0, 280.0)
    return K
