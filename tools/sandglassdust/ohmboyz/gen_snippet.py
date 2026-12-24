# OhmBoyz Infinity (track 11 "Arpegi HIRAJOSHI", patch "Simple Delay - LPF LFO") as a graph of existing SynthDef nodes.
# For gen.py (NOT applied): paste `ohmboyz_params` and `ohmboyz_graph` beside quadfx_graph, then in the `idx==11` branch
#
#     src = <the node that makes Prism's stereo signal>            # today: mc.add('SC VST',1,vst_node(1,F[1]),X(0))
#     nums = {}
#     last, cols = ohmboyz_graph(mc, src, ohmboyz_params(), X(1)[0], X(1)[1], nums)
#     mc.add('SC ChannelMapper*', nums.get('SC ChannelMapper*', 1), {"N_Chan":"2","Mapping":[1,1],"Gaincomp":[1,1],"expanded":True}, (X(1)[0] + 460.0 * cols, X(1)[1]))
#     ... cable last 'Out' -> that ChannelMapper 'In' -> Router, as the branch does now (the track is summed to mono and heard on the left)
#
# What it reproduces, how every number was measured and how close it is: REPORT.md in this folder.
# Offline proof of exactly these nodes and values (installed builds): graph.py / proof.py in this folder.
import numpy as np

OHM_BPM = 80.0
OHM_BEAT0 = 80.0          # REAPER's beat at the timeline's beat 0 (T0 = 60 s at 80 BPM): the plugin's LFOs follow the host position
OHM = dict(
    delay_ms=562.5,       # Delay 1 Tempo 0.75 beat at 80 BPM (measured 24806.25 samples at 44.1 kHz, first echo and every repeat)
    feedback=0.499,       # Delay 1 Fdbk 0.5 (measured -6.02 dB per repeat in the pass band; 0.499 after the fit of the whole loop)
    wet=0.446,            # Delay 1 Volume: echo of L + R, shared between the outputs by the pan
    pan=0.5041,           # Mod 2 (sine, 12 beats) on D1 Stereo Pan: gains (1 -/+ pan sin) / 2, measured
    pan_beats=12.0,
    lfo_beats=32.02856688318077,       # Mod 1 Period (triangle) on D1 Filt Freq
    cut_lo=69.98575, cut_span=43.597,  # the filter's cutoff as MIDI pitch: lo + span * triangle (467 Hz .. 5.80 kHz), fitted
    q=2.18325,            # 2-pole low pass, Q (resonance peak +6.8 dB), fitted (2.22 from single echoes)
    lfo_phase=-0.0001416, # cycles; the fit's small timing offset of the cutoff LFO (-3.4 ms)
    limit=1.067,          # the plugin's limiter on the delay's output, inside the loop: a sine's peak held at +0.56 dB
)


def _svf_targets(u, lo, span, q, sr):
    """CompensatedSVF settings (Cutp, Res) that give exactly the biquad of a bilinear 2-pole low pass at pitch lo + span (1 - u), Q constant."""
    fc = 440 * 2 ** ((lo + span * (1 - u) - 69) / 12); w0 = 2 * np.pi * fc / sr; al = np.sin(w0) / (2 * q)
    w = 2 * np.sin(w0 / 2) / np.sqrt(1 + al); wd = 2 * al / (1 + al) / w
    d = 2 * wd * (2 - w) / (4 - w * w - 2 * w * wd)
    return 69 + 12 * np.log2(w * sr / (2 * np.pi) / 440), 1 - d / 2


def ohmboyz_params(loop=True, limiter=True, sr=44100.0, block=64, o=OHM):
    """loop=True: the feedback loop is made of nodes (Delay -> CompensatedSVF -> CompressorPro -> FeedbackNode), with the plugin's
    limiter inside it, as in the plugin. The loop is the Delay's time plus ONE SERVER BLOCK: `block` and `sr` must be the server's
    (Block Size 64 and 44.1 kHz by default); a wrong value moves every repeat by the difference.
    loop=False: FilteredFeedbackDelay keeps the loop inside one UGen (no dependency on the block size); the limiter can then only sit
    after it. Sound for sound the same while the echo stays under 0 dBFS; 5 dB worse on this track's loudest phrases (REPORT.md)."""
    u = np.linspace(0, 1, 2001); c, r = _svf_targets(u, o['cut_lo'], o['cut_span'], o['q'], sr); s = (1 - u) ** 2
    kc = np.linalg.lstsq(np.stack([np.ones_like(u), u, s], 1), c, rcond=None)[0]     # Cutp = a + b u + c (1 - u)^2   (max error 0.10 semitone)
    kr = np.linalg.lstsq(np.stack([np.ones_like(u), s], 1), r, rcond=None)[0]        # Res  = e + f (1 - u)^2         (max error 0.002)
    smp = 1000.0 / sr; k = o['limit'] if limiter else 1.0; g2 = o['wet'] / 2 * k
    extra = block * smp if loop else smp              # what the loop adds to the delay time: a block (FeedbackNode) or a sample (the UGen)
    p = dict(loop=loop, limiter=limiter, feedback=float(o['feedback']), pregain=1.0 / k, predelay=extra, time=o['delay_ms'] - extra)
    p['phasor'] = {"Beats": o['lfo_beats'], "Bpm": OHM_BPM, "Min": -1.0, "Max": 1.0, "Reset": 0, "Fixednum": 0, "Loop": 1,
                   "Phoff": float(2 * ((OHM_BEAT0 / o['lfo_beats'] + o['lfo_phase']) % 1.0)),           # ramp = 2 frac(REAPER beat / period) - 1
                   "Sync_To_Transport": "1", "Time_Source": "auto"}
    p['cut'] = {"Mininput": 0.0, "Maxinput": 1.0, "Minoutput": float(kc[0]), "Maxoutput": float(kc[0] + kc[1]), "Iquantize": 0}
    p['cutcorr'] = {"Mininput": 0.0, "Maxinput": 1.0, "Minoutput": 0.0, "Maxoutput": float(kc[2]), "Iquantize": 0}
    p['res'] = {"Mininput": 0.0, "Maxinput": 1.0, "Minoutput": float(kr[0]), "Maxoutput": float(kr[0] + kr[1]), "Iquantize": 0}
    p['res0'] = float(kr[0])
    b2 = o['pan_beats']
    p['pan'] = {"Hz": OHM_BPM / 60.0 / b2, "Roundness": 0.5, "Pow": 0.0, "Bipow": 0.0, "Skew": 0.0, "Pw": 0.5, "Quant": 0, "Invert": 0.0, "Reset": 0,
                "Externalph": 0, "Extphinput": 0.0,
                "Offset": [float((OHM_BEAT0 / b2 - 0.25) % 1.0), float((OHM_BEAT0 / b2 + 0.25) % 1.0)],   # L = (1 - sin) / 2, R = (1 + sin) / 2 of the REAPER beat
                "Min": float(g2 * (1 - o['pan'])), "Max": float(g2 * (1 + o['pan'])),                     # wet gain x pan law (x the limiter's scale)
                "Sync_To_Transport": "1", "Time_Source": "auto"}
    # the limiter: RMS of 10 ms (one pole), threshold 0 dB on a signal divided by 1.067, ratio 100 = limiting, fastest ballistics
    p['comp'] = {"Threshold": 0.0, "Ratio": 100.0, "Knee": 0.0, "Attack": 0.1, "Release": 5.0, "Range": 40.0, "Makeup": 0.0, "Automakeup": 0, "Link": 1.0,
                 "Rms": 1.0, "Schpf": 20.0, "Keysource": 0, "Rmswindow": 0.0, "Sclpf": 20000.0, "Lookahead": 0, "Mix": 1.0}
    return p


def ohmboyz_graph(mc, src, p, x0, y0, nums):
    """OhmBoyz after the node `src` (its stereo Out). nums: first free instance number per node type. Returns (last node's key, columns used).
    Audio (row 0), all nodes 2 channels, the echo runs on channel 1:
        src -> ChannelMapper (L + R) -> LinearGain 1/1.067 -> Delay (one block) -> AudioMerge <- FeedbackNode (x Feedback) <-+
                                                                                  |                                          |
                                                                                  +-> Delay -> CompensatedSVF -> CompressorPro (limiter) -+-> ChannelDuplicator -> LinearGain (pan LFO) -+
        src ------------------------------------------------------------------------------------------------------------------------------------------- dry, unity -> AudioMerge -> out
    Modulation (row 2): Phasor (32.03 beats, synced) -> |x| -> Mapper = Cutp ; 1 - |x| -> squared -> Mapper = Res, Mapper = Cutp correction (added)."""
    DX, DY = 460.0, 430.0
    P = lambda c, r: (x0 + DX * c, y0 + DY * r)
    two = lambda v: [float(v), float(v)]

    def add(typ, params, xy):
        n = nums.setdefault(typ, 1); k = mc.add(typ, n, dict(params, N_Chan="2", expanded=True), xy); nums[typ] = n + 1; return k

    # ---- modulation: the cutoff's triangle, shaped into the CompensatedSVF's Cutp and Res
    ramp = add('SC Phasor*', p['phasor'], P(0, 2))                                   # 2 frac(beat / 32.03) - 1
    u = add('SC UnaryOps*', {"Operation": 0}, P(1, 2))                               # Abs: u = 1 at the lowest cutoff, 0 at the highest
    cut = add('SC Mapper*', p['cut'], P(2, 2))                                       # a + b u
    v = add('SC UnaryOps*', {"Operation": 2}, P(3, 2))                               # Invert: 1 - u
    s = add('SC UnaryOps*', {"Operation": 3}, P(4, 2))                               # Square: (1 - u)^2
    res = add('SC Mapper*', p['res'], P(5, 2))                                       # e + f (1 - u)^2
    corr = add('SC Mapper*', p['cutcorr'], P(6, 2))                                  # c (1 - u)^2
    cutsum = add('SC Arithmetic*', {"Operation": 0}, P(7, 2))                        # Addition
    mc.cable(ramp, 'Out', u, 'In'); mc.cable(u, 'Out', cut, 'In'); mc.cable(u, 'Out', v, 'In'); mc.cable(v, 'Out', s, 'In')
    mc.cable(s, 'Out', res, 'In'); mc.cable(s, 'Out', corr, 'In'); mc.cable(cut, 'Out', cutsum, 'In1'); mc.cable(corr, 'Out', cutsum, 'In2')

    # ---- audio
    mono = add('SC ChannelMapper*', {"Mapping": [1, 1], "Gaincomp": [0, 0]}, P(0, 0))           # L + R on channel 1 (no gain compensation)
    last = mono; col = 1
    mc.cable(src, 'Out', mono, 'In')
    if p['limiter']:
        pre = add('SC LinearGain*', {"Gain": two(p['pregain'])}, P(col, 0)); mc.cable(last, 'Out', pre, 'In'); last = pre; col += 1
    one = add('SC Delay*', {"Delayms": two(p['predelay']), "Mix": two(1.0)}, P(col, 0)); mc.cable(last, 'Out', one, 'In'); last = one; col += 1
    filt = []
    if p['loop']:
        merge = add('SC AudioMerge*', {"On": "1", "nInputs": "2"}, P(col, 0))
        fbn = add('SC FeedbackNode*', {"Gain": two(p['feedback']), "On": "1"}, P(col, 1))        # reads the loop's end one server block later
        dly = add('SC Delay*', {"Delayms": two(p['time']), "Mix": two(1.0)}, P(col + 1, 0))
        svf = add('SC CompensatedSVF*', {"Cutp": two(100.0), "Res": two(p['res0']), "Type": 2}, P(col + 2, 0))
        mc.cable(last, 'Out', merge, 'In1'); mc.cable(fbn, 'Out', merge, 'In2'); mc.cable(merge, 'Out', dly, 'In'); mc.cable(dly, 'Out', svf, 'In')
        last = svf; col += 3; filt = [svf]
        if p['limiter']:
            comp = add('SC CompressorPro*', p['comp'], P(col, 0)); mc.cable(last, 'Out', comp, 'In'); last = comp; col += 1
        mc.cable(last, 'Out', fbn, 'In')                                                         # the loop closes after the limiter
    else:
        ffd = add('SC FilteredFeedbackDelay*', {"Time": two(p['time']), "Feedback": two(p['feedback']), "Cutp": two(100.0), "Res": two(p['res0']),
                                                "Type": 2, "Mix": two(1.0)}, P(col, 0))
        svf = add('SC CompensatedSVF*', {"Cutp": two(100.0), "Res": two(p['res0']), "Type": 2}, P(col + 1, 0))   # the UGen's output is taken before its filter
        mc.cable(last, 'Out', ffd, 'In'); mc.cable(ffd, 'Out', svf, 'In'); last = svf; col += 2; filt = [ffd, svf]
        if p['limiter']:
            comp = add('SC CompressorPro*', p['comp'], P(col, 0)); mc.cable(last, 'Out', comp, 'In'); last = comp; col += 1
    for f in filt:                                                                               # audio cables: the parameters follow sample by sample
        mc.cable(cutsum, 'Out', f, 'Cutp'); mc.cable(res, 'Out', f, 'Res')
    dup = add('SC ChannelDuplicator*', {"Idx": [0, 0]}, P(col, 0)); mc.cable(last, 'Out', dup, 'In')        # the echo on both channels
    wet = add('SC LinearGain*', {"Gain": two(0.0)}, P(col + 1, 0)); mc.cable(dup, 'Out', wet, 'In')
    pan = add('SC OceanodeLFO*', p['pan'], P(col + 1, 1)); mc.cable(pan, 'Out', wet, 'Gain')                # per channel: wet gain x pan
    out = add('SC AudioMerge*', {"On": "1", "nInputs": "2"}, P(col + 2, 0))
    mc.cable(src, 'Out', out, 'In1'); mc.cable(wet, 'Out', out, 'In2')                                      # dry at unity + echo
    return out, max(col + 3, 8)


if __name__ == '__main__':
    # the values, and a layout check (no two nodes on the same cell)
    class _C:
        def __init__(s): s.nodes = {}; s.pos = {}; s.conn = []
        def add(s, typ, num, params, xy): k = '%s_%d' % (typ.replace(' ', '_'), num); s.nodes[k] = params; s.pos[k] = xy; return k
        def cable(s, a, ap, b, bp): s.conn.append((a, ap, b, bp))
    for loop in (True, False):
        c = _C(); p = ohmboyz_params(loop=loop); last, cols = ohmboyz_graph(c, 'SRC', p, 0.0, 0.0, {})
        assert len(set(c.pos.values())) == len(c.pos), 'overlapping nodes'
        print('loop' if loop else 'FilteredFeedbackDelay', ':', len(c.nodes), 'nodes,', len(c.conn), 'cables, last', last, 'columns', cols)
        for k, v in c.nodes.items(): print('  %-30s %s' % (k, {a: (round(b, 6) if isinstance(b, float) else b) for a, b in v.items() if a not in ('expanded',)}))
