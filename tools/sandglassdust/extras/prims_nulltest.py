# The older OceanodePrimitives UGens in the rebuilt plugin (with RegisterNoise) against the plugin they replace:
# every one of them on a seeded input, moving parameters, block sizes 64 and 1, sample for sample.
#   python3.14 prims_nulltest.py <folder with the old OceanodePrimitives.scx> <folder with the new one>
import os, sys, shutil, numpy as np
from xlib import *
OLD, NEW = sys.argv[1], sys.argv[2]
W = SCRATCH + '/primsnull'; os.makedirs(W, exist_ok=True)
rng = np.random.default_rng(20261225)
x = rng.uniform(-0.5, 0.5, int(12 * SR)) * np.repeat(rng.uniform(0, 1, 120) > 0.4, int(0.1 * SR))[:int(12 * SR)]
x[::9000] += 0.9
wav_write(W + '/in.wav', x)
names = ['CompensatedSVF HP', 'CompensatedSVF BP', 'CompensatedSVF LP', 'ZdfSVF LP', 'ZdfSVF notch', 'FilteredFeedbackDelay',
         'EventADSRKernel', 'AsymmetricFollower', 'CongruentialRandomKernel trig', 'CongruentialRandomKernel sample']


def run(plug, block):
    ev = [(0.0, msg('/b_allocRead', 0, W + '/in.wav', 0, 0)), (0.0, msg('/s_new', 'xPrims', 1000, 0, 0, 'buf', 0))]
    return render(ev, W + '/r.wav', 12.0, SCRATCH + '/helpers', nch=10, plugins=[SC + '/Scsynth/bin/plugins', plug], block=block)


worst = 0.0
for block in (64, 1):
    a = run(OLD, block); b = run(NEW, block)
    for c, nm in enumerate(names):
        d = float(np.abs(a[:, c] - b[:, c]).max()); worst = max(worst, d)
        print('block %2d  %-32s rms %7.1f dB  max |new - old| %g' % (block, nm, 10 * np.log10(np.mean(a[:, c] ** 2) + 1e-30), d))
print('WORST: %g' % worst)
os.remove(W + '/r.wav')
