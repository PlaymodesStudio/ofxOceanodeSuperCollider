#!/usr/bin/env python3.14
# NOISE: the Mapper / Arithmetic nodes of the one-lane graph against the ensemble's law, for every pitch 0..127
# (HP cutoff, LP cutoff, level), rendered through the installed builds.
import os, sys, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from rig import *

r = Rig(nout=4)
r.node('pit', 'SampleAndHold1', 1, dict(input=[0.0], gate=[1.0], edge=0.0), outs=('output', 'last_mono'))
r.node('lev', 'Mapper1', 1, dict(mininput=[64.0], maxinput=[64.001], minoutput=[0.5], maxoutput=[0.25], iquantize=[0]))
r.node('mhp', 'Mapper1', 1, dict(mininput=[64.0], maxinput=[128.0], minoutput=[0.0], maxoutput=[127.0], iquantize=[0]))
r.node('mlp', 'Mapper1', 1, dict(mininput=[0.0], maxinput=[64.0], minoutput=[0.0], maxoutput=[127.0], iquantize=[0]))
r.node('top', 'Mapper1', 1, dict(mininput=[64.0], maxinput=[64.001], minoutput=[127.0], maxoutput=[120.0], iquantize=[0]))
r.node('lpc', 'Arithmetic1', 1, dict(operation=6.0))
for m in ('lev', 'mhp', 'mlp', 'top'): r.inp('pit', m, port='output')
r.inp('mlp', 'lpc', 'in1'); r.inp('top', 'lpc', 'in2')
r.tap('mhp', 0); r.tap('lpc', 1); r.tap('lev', 2)
step = 0.01
for p in range(128): r.set(p * step, 'pit', 'input', [float(p)])
x = r.render(tmp('law'), 128 * step + 0.01); os.remove(tmp('law'))
worst = [0, 0, 0]
for p in range(128):
    i = int((p + 0.5) * step * SR)
    hp, lp, lv = x[i, 0], x[i, 1], x[i, 2]
    eh, el = ((p - 64) / 64.0 * 127.0, 120.0) if p > 64 else (0.0, p / 64.0 * 127.0)
    ev = 0.25 if p > 64 else 0.5
    worst = [max(worst[0], abs(hp - eh)), max(worst[1], abs(lp - el)), max(worst[2], abs(lv - ev))]
    if p in (0, 28, 30, 31, 60, 61, 63, 64, 65, 100, 120, 127):
        print('pitch %3d: HP %8.4f (law %8.4f)  LP %8.4f (law %8.4f)  level %.4f (law %.4f)' % (p, hp, eh, lp, el, lv, ev))
print('every pitch 0..127, largest difference from the law: HP %.2g, LP %.2g semitones, level %.2g' % tuple(worst))
