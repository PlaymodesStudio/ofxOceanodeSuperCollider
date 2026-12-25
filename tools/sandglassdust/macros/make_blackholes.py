#!/usr/bin/env python3
"""Writes the library macro Macros/AUDIO/EFFECTS/BLACKHOLES: the project's "blackholes" Reaktor effect (sandglassdust ritme and
rhythm tracks) as SynthDef nodes, the same graph gen.py's blackholes() builds. On every step of a beat grid locked to the
transport a random roll decides whether the audio passes (probability Chance); one gate for every channel.
    python3 make_blackholes.py [--force]
Routers: In / Out (stereo audio), Chance (0..1), Grid (TransportPulse's list: 0 1/64, 1 1/32, 2 1/16 T, 3 1/16, 4 1/8 T, 5 1/8,
6 1/4 T, 7 1/8 dotted, 8 1/4, 9 1/2 T, 10 1/4 dotted, 11 1/2, 12 1 bar, 13 2 bars, 14 4 bars), Bar Beats, Seed (0: new
draws each time, > 0: the same sequence)."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from macrolib import Canvas, DATA, vf_router, bus_router, formula_node
OUT = os.path.join(DATA, 'Macros', 'AUDIO', 'EFFECTS', 'BLACKHOLES')
DX = 460.0
FORMULA = """$i1.label=chance; $o1.label=lo; $o2.label=hi;
lo = clamp(chance, 0, 1) - 1;
hi = clamp(chance, 0, 1)"""
if os.path.exists(OUT) and '--force' not in sys.argv: raise SystemExit('%s exists: --force to rewrite it' % OUT)
c = Canvas(); y0 = 40.0
rin = c.add('Router ScBus', 1, bus_router('In'), (0.0, y0), h=80.0)
R = [('Chance', 0.5, 0.0, 1.0), ('Grid', 1.0, 0.0, 14.0), ('Bar Beats', 4.0, 1.0, 16.0), ('Seed', 0.0, 0.0, 65536.0)]
rk = [c.add('Router v_f', k + 1, vf_router(n, v, lo, hi), (0.0, y0 + 120.0 * (k + 1)), h=80.0) for k, (n, v, lo, hi) in enumerate(R)]
bt = c.add('Beat Transport', 1, json.load(open(os.path.join(DATA, 'Presets', 'GENERATIVE_MUSIC', '196--SPACESYSTEM_GEIGER', 'Beat_Transport_1.json'))),
           (DX, y0 + 700.0), h=400.0)
fm = c.add('Formula', 1, formula_node(FORMULA, {"chance": 0.5}, 'blackholes chance', lines=4), (DX, y0 + 120.0), h=300.0)
tp = c.add('SC TransportPulse*', 1, {"Barbeats": 4.0, "Beattransport": 0.0, "Bpm": 120.0, "Division": 1, "N_Chan": "1", "On": "1", "Playing": 0.0,
                                     "expanded": True}, (2 * DX, y0 + 120.0))
rv = c.add('SC RandomValues*', 1, {"Bias": 0.5, "Duplicate": 0, "Iquantize": 0, "Max": 0.5, "Min": -0.5, "N_Chan": "1", "On": "1", "Reseed": 0,
                                   "Seed": 0, "Trigger": 0, "expanded": True}, (3 * DX, y0 + 120.0))
cd = c.add('SC ChannelDuplicator*', 1, {"Idx": [0, 0], "N_Chan": "2", "On": "1", "expanded": True}, (4 * DX, y0 + 120.0))
lg = c.add('SC LogicOps*', 1, {"N_Chan": "2", "On": "1", "Operation": 10, "Threshold": 0.0, "expanded": True}, (5 * DX, y0))
rout = c.add('Router ScBus', 2, bus_router('Out'), (6 * DX, y0), h=80.0)
for a, ap, b, bp in ((rk[0], 'Value', fm, 'chance'), (fm, 'lo', rv, 'Min'), (fm, 'hi', rv, 'Max'), (rk[1], 'Value', tp, 'Division'),
                     (rk[2], 'Value', tp, 'Barbeats'), (rk[3], 'Value', rv, 'Seed'),
                     (bt, 'Beat Transport', tp, 'Beattransport'), (bt, 'BPM', tp, 'Bpm'), (bt, 'Playing', tp, 'Playing'),
                     (tp, 'Out', rv, 'Trigger'), (rv, 'Out', cd, 'In'), (cd, 'Out', lg, 'In1'), (rin, 'Value', lg, 'In2'), (lg, 'Out', rout, 'Value')):
    c.cable(a, ap, b, bp)
c.comment("BLACKHOLES: the sandglassdust 'blackholes' Reaktor effect as SynthDef nodes. On every step of a transport-locked grid a "
          "random roll (Chance - 1 .. Chance) decides whether the audio passes while it is above 0: probability Chance, one gate "
          "for every channel. Grid = TransportPulse's list (1 = 1/32, 3 = 1/16, 5 = 1/8, 8 = 1/4, 12 = 1 bar). Seed 0 = new draws, "
          "> 0 = a repeatable sequence. The song used Chance 0.5 at 1/32 (rhythm) and an automated Chance at 1/16 (ritme).",
          0.0, -330.0, 1800.0, 280.0)
bad = c.overlaps()
assert not bad, bad
c.write(OUT, "Transport-locked random gate (sandglassdust 'blackholes'): each grid step passes or silences the audio with probability Chance. "
             "Routers: Chance, Grid (1/64 .. 4 bars), Bar Beats, Seed. Stereo In / Out.")
print('written', OUT)
