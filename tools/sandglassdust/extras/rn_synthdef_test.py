# The RegisterNoise SynthDef's modes (2-channel build): Position + Resync with Sync To Transport off, a transport anchor
# with it on (the controls scSynthdef sends), Levels per channel.
#   python3.14 rn_synthdef_test.py <folder with RegisterNoise2.scsyndef> <plugin folder with the new OceanodePrimitives.scx>
import sys, numpy as np
from xlib import *
import rnmodel as M
DEFS, PLUG = sys.argv[1], sys.argv[2]
ev = [(0.0, msg('/s_new', 'RegisterNoise2', 1000, 0, 0, 'out', 0, 'position', 5000.0)),
      (0.0, msg('/n_setn', 1000, 'levels', 2, 1.0, 0.5)),
      ((64 * 50 + 7) / SR, msg('/n_set', 1000, 'tsync', 1.0, 'tbpm', 80.0, 'trate', 4 / 3, 'tposhi', 0.0, 'tposlo', 2.25, 'thard', 1.0, 'tanchor', 1.0)),
      ((64 * 100 + 7) / SR, msg('/n_set', 1000, 'tsync', 0.0)),
      ((64 * 120 + 7) / SR, msg('/n_set', 1000, 'resync', 1.0))]
y = render(ev, SCRATCH + '/rnsd.wav', 200 * 64 / SR, DEFS, nch=2, plugins=[SC + '/Scsynth/bin/plugins', PLUG])
s = np.sign(y[:, 0])     # Levels glide from 0 for 1/30 s after creation: compare signs
print('sync off, Position 5000: output = b[5000..]:', np.array_equal(s[640:3200], M.signs(5640, 2560)))
print('anchor at beat 2.25 (80 BPM: sample 74419): from its block on = b[74419..]:', np.array_equal(s[3200:7680], M.signs(74419, 4480)))
print('sync off again, Resync: from its block on = b[5000..]:', np.array_equal(s[7680:12160], M.signs(5000, 4480)))
print('channel 2 = 0.5 x channel 1 (Levels [1, 0.5]):', np.allclose(y[1280:, 1], 0.5 * y[1280:, 0]))
