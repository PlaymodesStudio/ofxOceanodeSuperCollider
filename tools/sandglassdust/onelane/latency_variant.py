#!/usr/bin/env python3.14
# Variant, not delivered: the one-lane tracks with the timeline track's latency offset at -0.73 ms (half a control block), which
# centres Note On's 0..63-sample lateness on the written note. Per note against the exact drive.
import os, sys, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from rig import *; import graphs; from graphs import *; from analysis import *
def R(r, dur): p = tmp('lat'); x = r.render(p, dur)[:, 0].astype(float); os.remove(p); return x
for idx in (3, 4, 5):
    N = notes_of(idx); ns = in_song(N); dur = st(T1) + (2.0 if idx == 3 else TAIL)
    ex = R(noise_exact(N, locked='register') if idx == 3 else sinus_exact(idx, N), dur)
    for lat in (0.0, -32 / 44.1):
        graphs.LATENCY_MS = lat
        x = R(noise_onelane(N, locked='register') if idx == 3 else sinus_onelane(idx, N, ghosts='note' if idx == 5 else 'none'), dur)
        res = []
        for j, (a, b, p, v) in enumerate(ns):
            w0 = int(round(st(a) * SR)) - 220
            nxt = ns[j + 1][0] if j + 1 < len(ns) else T1 + 6
            w1 = int(round(min(st(nxt) - 0.005, st(b) + (0.08 if idx == 3 else 0.5 if idx == 4 else 2.5)) * SR))
            res.append(residual_db(ex[w0:w1], x[w0:w1]))
        print('track %d latency %+.3f ms: per note residual against the exact drive, no alignment: mean %.1f dB, worst %.1f dB' % (idx, lat, np.mean(res), np.max(res)))
    graphs.LATENCY_MS = 0.0
