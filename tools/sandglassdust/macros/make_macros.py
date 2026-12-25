#!/usr/bin/env python3.14
"""Writes two library macros made from the sandglassdust Arpegi track (README.md in this folder):
    Macros/AUDIO/EFFECTS/OHMBOYZ   stereo echo: OhmBoyz Infinity's "Simple Delay - LPF LFO" as SynthDef nodes (../ohmboyz/REPORT.md)
    Macros/AUDIO/SYNTH/PRISM       Reaktor Prism "Farewell" for any pitch, 6 voices on ONE note lane (prism_design.py)
The song preset keeps its own local track macro; these are copies in the global library only.
    python3.14 make_macros.py [ohmboyz] [prism] [--out <folder for both>] [--force]
Without --force an existing macro folder is not touched (the script stops)."""
import os, sys, json, copy
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from macrolib import Canvas, DATA, gen_block, vf_router, bus_router, formula_node

DX, DY = 460.0, 430.0

# ======================================================================================================== OHMBOYZ
OHM_FORMULA = """$i1.label=bpm; $i2.label=time; $i3.label=lo; $i4.label=hi; $i5.label=q; $i6.label=wet; $i7.label=pan; $i8.label=panbeats; $i9.label=block; $i10.label=sr;
$o1.label=predelay; $o2.label=looptime; $o3.label=cutmin; $o4.label=cutmax; $o5.label=corrmax; $o6.label=resmin; $o7.label=resmax; $o8.label=panhz; $o9.label=panmin; $o10.label=panmax;
u = indices(repeat(0, 2001)) / 2000;
s = (1 - u) ^ 2;
fc = lo * (hi / lo) ^ (1 - u);
w0 = 2 * pi * fc / sr;
al = sin(w0) / (2 * q);
w = 2 * sin(w0 / 2) / sqrt(1 + al);
wd = 2 * al / (1 + al) / w;
d = 2 * wd * (2 - w) / (4 - w * w - 2 * w * wd);
c = 69 + 12 * log(w * sr / (2 * pi) / 440) / log(2) - 90;
r = 1 - d / 2;
n = 2001; su = sum(u); ss = sum(s); suu = sum(u * u); sus = sum(u * s); sss = sum(s * s);
sc = sum(c); suc = sum(u * c); ssc = sum(s * c);
det = n * (suu * sss - sus * sus) - su * (su * sss - sus * ss) + ss * (su * sus - suu * ss);
ka = (sc * (suu * sss - sus * sus) - su * (suc * sss - sus * ssc) + ss * (suc * sus - suu * ssc)) / det + 90;
kb = (n * (suc * sss - sus * ssc) - sc * (su * sss - sus * ss) + ss * (su * ssc - suc * ss)) / det;
kc = (n * (suu * ssc - sus * suc) - su * (su * ssc - suc * ss) + sc * (su * sus - suu * ss)) / det;
e1 = c - (ka - 90 + kb * u + kc * s);
sc = sum(e1); suc = sum(u * e1); ssc = sum(s * e1);
ka = ka + (sc * (suu * sss - sus * sus) - su * (suc * sss - sus * ssc) + ss * (suc * sus - suu * ssc)) / det;
kb = kb + (n * (suc * sss - sus * ssc) - sc * (su * sss - sus * ss) + ss * (su * ssc - suc * ss)) / det;
kc = kc + (n * (suu * ssc - sus * suc) - su * (su * ssc - suc * ss) + sc * (su * sus - suu * ss)) / det;
sr2 = sum(r); ssr = sum(s * r);
d2 = n * sss - ss * ss;
ke = (sr2 * sss - ss * ssr) / d2;
kf = (n * ssr - ss * sr2) / d2;
predelay = block * 1000 / sr;
looptime = clamp(time * 60000 / bpm - predelay, 0, 998);
cutmin = ka; cutmax = ka + kb; corrmax = kc; resmin = ke; resmax = ke + kf;
panhz = bpm / 60 / panbeats;
panmin = wet / 2 * 1.067 * (1 - pan); panmax = wet / 2 * 1.067 * (1 + pan)"""
# What it computes (the same as ohmboyz_params in gen.py, at any setting):
#   predelay / looptime: the loop is the Delay plus one server block (FeedbackNode), so the Delay is a block shorter and a
#   one-block Delay before the loop puts the first echo back in place. Time is in beats of the patch tempo (Beat Transport).
#   cutmin / cutmax / corrmax / resmin / resmax: CompensatedSVF settings that make its low pass the bilinear 2-pole of the
#   plugin at cutoff lo * (hi/lo)^(1-u), Q constant, as least-squares curves Cutp = a + b u + c (1-u)^2, Res = e + f (1-u)^2
#   over 2001 points of the LFO's triangle u (one refinement pass: float32 sums), the Mappers' output ranges.
#   panhz / panmin / panmax: the pan LFO (one cycle every Pan Beats), wet gain x pan law x the limiter's scaling 1.067.


def ohmboyz():
    O = gen_block('OHM_BPM = 80.0', 'HIRA=')
    p = O['ohmboyz_params']()                                    # loop made of nodes, limiter inside, 44.1 kHz, block 64
    o = O['OHM']; lo = 440 * 2 ** ((o['cut_lo'] - 69) / 12); hi = 440 * 2 ** ((o['cut_lo'] + o['cut_span'] - 69) / 12)
    c = Canvas(); x0 = 2 * DX; y0 = 40.0
    nums = {}
    out, ncol = O['ohmboyz_graph'](c, 'IN', p, x0, y0, nums)     # the track's nodes and values, unchanged (src cabled below)
    # --- the input router and the dry gain
    rin = c.add('Router ScBus', 1, bus_router('In'), (0.0, y0), h=80.0)
    dry = c.add('SC LinearGain*', nums.get('SC LinearGain*', 1), {"N_Chan": "2", "Gain": [1.0, 1.0], "expanded": True}, (x0 + DX * (ncol - 1), y0 + DY))
    srcs = c.conn.pop('IN')['Out']                               # ohmboyz_graph cabled its src: the mono mapper and the dry input of the sum
    for dst, ports in srcs.items():
        for dp in ports:
            if dst == out and dp == 'In1': c.cable(rin, 'Value', dry, 'In'); c.cable(dry, 'Out', out, 'In1')
            else: c.cable(rin, 'Value', dst, dp)
    rout = c.add('Router ScBus', 2, bus_router('Out'), (x0 + DX * ncol, y0), h=80.0)
    c.cable(out, 'Out', rout, 'Value')
    key = lambda typ, n: [k for k in c.nodes if c.nodes[k][0] == typ and c.nodes[k][1] == n][0]
    one, dly = key('SC Delay*', 1), key('SC Delay*', 2)
    cutm, resm, corrm = key('SC Mapper*', 1), key('SC Mapper*', 2), key('SC Mapper*', 3)
    fbn, comp, pan, ramp = key('SC FeedbackNode*', 1), key('SC CompressorPro*', 1), key('SC OceanodeLFO*', 1), key('SC Phasor*', 1)
    # --- tempo and the formula
    bt = c.add('Beat Transport', 1, json.load(open(os.path.join(DATA, 'Presets', 'GENERATIVE_MUSIC', '196--SPACESYSTEM_GEIGER', 'Beat_Transport_1.json'))),
               (DX, y0), h=400.0)
    defaults = dict(bpm=80.0, time=0.75, lo=lo, hi=hi, q=o['q'], wet=o['wet'], pan=o['pan'], panbeats=o['pan_beats'], block=64.0, sr=44100.0)
    fm = c.add('Formula', 1, formula_node(OHM_FORMULA, defaults, 'ohmboyz', lines=12), (DX, y0 + 3 * 160.0), h=780.0)
    c.cable(bt, 'BPM', fm, 'bpm')
    for port, dst, dp in (('predelay', one, 'Delayms'), ('looptime', dly, 'Delayms'), ('cutmin', cutm, 'Minoutput'), ('cutmax', cutm, 'Maxoutput'),
                          ('corrmax', corrm, 'Maxoutput'), ('resmin', resm, 'Minoutput'), ('resmax', resm, 'Maxoutput'), ('panhz', pan, 'Hz'),
                          ('panmin', pan, 'Min'), ('panmax', pan, 'Max')):
        c.cable(fm, port, dst, dp)
    # --- the controls (left column)
    R = [('Time', 0.75, 0.0625, 1.33, [(fm, 'time')]),                       # beats of the patch tempo (one Delay holds 1 s: Time x 60 / BPM <= 1 s)
         ('Feedback', p['feedback'], 0.0, 1.0, [(fbn, 'Gain')]),
         ('Cutoff Low', lo, 20.0, 20000.0, [(fm, 'lo')]),                     # Hz, the LFO's lowest cutoff
         ('Cutoff High', hi, 20.0, 20000.0, [(fm, 'hi')]),                    # Hz, its highest
         ('Resonance', o['q'], 0.5, 8.0, [(fm, 'q')]),                        # Q of the 2-pole low pass (2.18: +6.8 dB peak)
         ('LFO Beats', o['lfo_beats'], 0.25, 128.0, [(ramp, 'Beats')]),       # one cutoff sweep (triangle) every LFO Beats
         ('Pan Depth', o['pan'], 0.0, 1.0, [(fm, 'pan')]),
         ('Pan Beats', o['pan_beats'], 0.25, 128.0, [(fm, 'panbeats')]),
         ('Wet', o['wet'], 0.0, 2.0, [(fm, 'wet')]),
         ('Dry', 1.0, 0.0, 2.0, [(dry, 'Gain')]),
         ('Limiter', 1.0, 0.0, 1.0, [(comp, 'Mix')]),                         # 1 on, 0 off (the limiter inside the loop)
         ('Block Size', 64.0, 1.0, 2048.0, [(fm, 'block')]),                  # the server's: the loop is one block longer than its Delay
         ('Sample Rate', 44100.0, 8000.0, 192000.0, [(fm, 'sr')])]
    for k, (name, v, lo_, hi_, dsts) in enumerate(R):
        r = c.add('Router v_f', k + 1, vf_router(name, v, lo_, hi_), (0.0, y0 + 120.0 * (k + 1)), h=80.0)
        for d, dp in dsts: c.cable(r, 'Value', d, dp)
    c.comment("OHMBOYZ: Ohm Force OhmBoyz Infinity, patch 'Simple Delay - LPF LFO' (sandglassdust Arpegi track), as SynthDef nodes. "
              "A mono echo of L+R (Time beats), Feedback per repeat, a resonant 2-pole low pass inside the loop swept by a triangle "
              "(Cutoff Low..High every LFO Beats), the plugin's limiter inside the loop, a pan LFO. Defaults = the song's values "
              "(80 BPM, LFO phases aligned to the song). LIMITS: the loop is its Delay + one server block: set Block Size and Sample "
              "Rate to the server's (64 / 44100) or every repeat drifts. Time x 60 / BPM must stay under 1 s.",
              0.0, -330.0, 1800.0, 280.0)
    return c


OHM_DESC = ("Echo from OhmBoyz Infinity 'Simple Delay - LPF LFO' (sandglassdust Arpegi): mono echo of L+R in beats, feedback, resonant "
            "low pass in the loop swept by a triangle LFO, limiter in the loop, pan LFO. Stereo In/Out. The loop is its Delay plus one "
            "server block: Block Size / Sample Rate must be the server's (64 / 44.1 kHz by default).")


# ======================================================================================================== PRISM
def prism():
    import prism_design as PD
    c = Canvas()
    PD.build(c, 0.0, 40.0, routers=True)
    return c


# ======================================================================================================== main
if __name__ == '__main__':
    args = sys.argv[1:]
    which = [a for a in args if a in ('ohmboyz', 'prism')] or ['ohmboyz', 'prism']
    base = args[args.index('--out') + 1] if '--out' in args else None
    for w in which:
        c = ohmboyz() if w == 'ohmboyz' else prism()
        dest = os.path.join(base, w.upper()) if base else os.path.join(DATA, 'Macros', 'AUDIO', 'EFFECTS' if w == 'ohmboyz' else 'SYNTH', w.upper())
        bad = c.overlaps()
        if bad: raise SystemExit('%s: nodes overlap: %s' % (w, bad))
        if os.path.exists(dest) and '--force' not in args: raise SystemExit('%s exists: not written (--force to rewrite it)' % dest)
        c.write(dest, OHM_DESC if w == 'ohmboyz' else __import__('prism_design').DESCRIPTION)
        print('written', dest, '|', len(c.nodes), 'nodes,', sum(len(d) for s in c.conn.values() for p in s.values() for d in p.values()), 'cables')
