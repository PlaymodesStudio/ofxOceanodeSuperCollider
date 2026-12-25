#!/usr/bin/env python3
"""How much a preset amplifies float rounding: the single synth against itself with only the order of the voice sum
reversed (Mix(... .reverse): the same numbers added in another order), draws off, compare.py's scenario. A preset whose
loops amplify rounding (feedback at or above 1, chaotic Color loops, SubOSC following the sum's peak) differs here as
much as Option A differs from the single synth: that difference is rounding, not structure.

    step2_rounding.py SINGLE_DEF REVERSED_DEF PLUGIN_DIR bank/slot ...
"""
import sys
from multiprocessing import Pool
import numpy as np
import h, compare as C
from derand import derandomize

A_DEF, B_DEF, PLUG = sys.argv[1:4]


def job(key):
    p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
    c = derandomize(p['controls'])
    a, _, _ = h.nrt(C.single_events('PolycombBetaBox2', c), [A_DEF], 2, PLUG, tag='ra_%s_%d' % key, seed=1234)
    b, _, _ = h.nrt(C.single_events('PolycombBetaBox2', c), [B_DEF], 2, PLUG, tag='rb_%s_%d' % key, seed=1234)
    m = min(len(a), len(b)); a, b = a[:m].astype('float64'), b[:m].astype('float64')
    pk = float(np.abs(a).max())
    return pk, 20 * np.log10(np.abs(a - b).max() / pk + 1e-30) if pk > 0 else float('nan')


if __name__ == '__main__':
    keys = [(k.split('/')[0], int(k.split('/')[1])) for k in sys.argv[4:]]
    with Pool(12) as pool: r = pool.map(job, keys)
    for k, (pk, db) in zip(keys, r): print('%-14s single vs single, voice sum reversed: largest difference %7.1f dB below the peak' % ('%s/%d' % k, db))
