#!/usr/bin/env python3
"""The WaspBox SynthDef with the shared modulation inputs must sound exactly as
before while \\modon is 0, and move when it is 1 and a target bus holds an offset.

  python3.14 tools/waspbox/mod_null_test.py [work dir]

Compiles waspBox.scd as it was before the modulation (commit 7c8edb2) and as it is now, for 4 voices x 2
outputs, plays the same notes on both (NRT) and compares sample by sample.
"""
import sys, pathlib, subprocess
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import sc

work = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '/tmp/waspbox_mod_test')
N, CH, DUR = 4, 2, 3.0
old_text = subprocess.run(['git', 'show', '7c8edb2:synthdefs/boxSynths/waspBox.scd'], cwd=sc.ROOT,
                          capture_output=True, text=True, check=True).stdout
old = sc.compile(work / 'old', N, CH, old_text)
new = sc.compile(work / 'new', N, CH)
print('compiled', old.name, new.name)


def score(defpath, extra=(), cbus=()):
    m = sc.message
    s = [sc.bundle(0, m('/d_load', str(defpath)))]
    msgs = [m('/c_set', *[v for pair in cbus for v in pair])] if cbus else []
    # two notes on voices 0 and 1, a resonant filter, some FM
    args = ['out', 0, 'cutoff', 200.0, 'resonance', 60.0, 'fm', 10.0, 'filterenv', 80.0, *extra]
    msgs.append(m('/s_new', new.stem if defpath == new else old.stem, 1000, 0, 0, *args))
    s.append(sc.bundle(0.01, *msgs))
    s.append(sc.bundle(0.1, m('/n_setn', 1000, 'pitch', N, 48.0, 55.0, 60.0, 60.0),
                            m('/n_setn', 1000, 'gate', N, 1.0, 0.7, 0.0, 0.0)))
    s.append(sc.bundle(1.6, m('/n_setn', 1000, 'gate', N, 0.0, 0.0, 0.0, 0.0)))
    return s


a = sc.render(score(old), work / 'old.wav', CH, DUR)
b = sc.render(score(new), work / 'new.wav', CH, DUR)
peak = float(np.max(np.abs(a)))
diff = float(np.max(np.abs(a - b)))
print(f'modon 0: peak {peak:.4f}, max difference {diff:.3g}')
ok = peak > 1e-3 and diff == 0.0

# modon 1: control buses 100.. hold the offsets (stride 16); cutoff (target 1) +200 on voice 0
STRIDE, BASE = 16, 100
offsets = [(BASE + 1 * STRIDE + 0, 200.0)]
c = sc.render(score(new, ['modon', 1.0, 'modbus', float(BASE), 'modstride', float(STRIDE), 'modgate', 20.0],
                    offsets), work / 'mod.wav', CH, DUR)
moved = float(np.max(np.abs(c - a)))
print(f'modon 1, cutoff +200 on voice 0: max difference {moved:.3g}')
ok = ok and moved > 1e-3
# modon 1 with every offset 0 must equal modon 0 (only the clip, values in range)
d = sc.render(score(new, ['modon', 1.0, 'modbus', float(BASE), 'modstride', float(STRIDE), 'modgate', 20.0]),
              work / 'mod0.wav', CH, DUR)
same = float(np.max(np.abs(d - a)))
print(f'modon 1, offsets 0: max difference {same:.3g}')
ok = ok and same == 0.0
# Level (target 11) scales the gain: offset -1 silences the synth
e = sc.render(score(new, ['modon', 1.0, 'modbus', float(BASE), 'modstride', float(STRIDE), 'modgate', 20.0],
                    [(BASE + 11 * STRIDE + v, -1.0) for v in range(N)]), work / 'mute.wav', CH, DUR)
print(f'modon 1, Level -1 on every voice: peak {float(np.max(np.abs(e))):.3g}')
ok = ok and float(np.max(np.abs(e))) == 0.0
print('PASS' if ok else 'FAIL')
sys.exit(0 if ok else 1)
