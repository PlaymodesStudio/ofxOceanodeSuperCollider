#!/usr/bin/env python3
"""Proof 1c of DESIGN.md 5.1: the SynthDef's own notes against the node's pitch model.

    python3 probe.py PROBEDIR [--step N]

PROBEDIR: a probe build of polycombbetabox.scd (compiled with ~pitchProbe = true; never installed) with
PolycombBetaBox4.scsyndef. Every bank preset is rendered (NRT) with the arrays the node computes (pitch_native) and
the probe writes, every quarter second, each voice's oscillator and resonator pitch and what the SynthDef drew (random
index, random octave, random key / transpose, the step each set is on) to a buffer. The node's model (notes() of
scPolycombBetaPitch.h) is then fed with those draws and must give every voice's pitch within 1e-4 semitone.

What the probe leaves out so that a pitch is the law's note: detune amounts, vibratos, LFO 2 / DELTA pitch amounts and
the Mono LFOs are set to 0, the glides to their minimum. The clocks tick every second (1 beat at 60 bpm). Moments
read: after the first note (57) and the first tick, after the second and third ticks, after a second note (64) and
after the fourth tick.
"""
import argparse, os, pathlib, struct, subprocess, sys
from multiprocessing import Pool
import numpy as np
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import census, pitchlib
from nullrender import msg, bundle, SC, SR, WORK

NV = 24
CH = 6 * NV + 5
FRAMES = {3: 'note 57, tick 1', 7: 'tick 2', 8: 'tick 3', 11: 'note 64', 15: 'tick 4'}
STILL = dict(oscdet=0.0, oscdetrnd=0.0, combdet=0.0, combdetrnd=0.0, detune=0.0, viba=0.0, oscvib=0.0, combvib=0.0,
             oscsinevib=0.0, osclfo2=0.0, comblfo2=0.0, oscdelta=0.0, combdelta=0.0, mono1amt=0.0, mono2amt=0.0,
             glide=0.0005, oscgliss=0.0001, combgliss=0.0001, osctick=1.0, combtick=1.0)


def run(job):
    k, probedir, ctl = job
    out = str(WORK / ('p%d.wav' % k)); buf = str(WORK / ('p%d_buf.wav' % k))
    args = ['PolycombBetaBox4', 1000, 0, 0, 'out', 0, 'gate', 0.0, 'pitch', 57.0, 'probebuf', 0, 'bpm', 60.0]
    for name, v in ctl.items():
        args += [name, [float(x) for x in v] if isinstance(v, (list, tuple)) else float(v)]
    ev = [(0.0, msg('/b_alloc', 0, 64, CH)), (0.05, msg('/s_new', *args)), (0.2, msg('/n_set', 1000, 'gate', 1.0)),
          (2.5, msg('/n_set', 1000, 'pitch', 64.0)), (4.2, msg('/b_write', 0, buf, 'wav', 'float')),
          (4.3, msg('/g_freeAll', 0)), (4.31, msg('/c_set', 0, 0))]
    with open(out + '.osc', 'wb') as f:
        for t, m in ev:
            b = bundle(t, [m]); f.write(struct.pack('>i', len(b)) + b)
    E = SC + '/Extensions/'
    env = dict(os.environ); env['SC_SYNTHDEF_PATH'] = probedir
    r = subprocess.run([SC + '/Scsynth/bin/scsynth', '-N', out + '.osc', '_', out, str(SR), 'WAV', 'float', '-o', '4', '-U',
                        SC + '/Scsynth/bin/plugins:' + E + 'OceanodeAnalog:' + E + 'OceanodePrimitives:' + E + 'Oceanode', '-m', '262144'],
                       capture_output=True, text=True, timeout=900, env=env)
    data = open(buf, 'rb').read(); i = data.index(b'data')
    a = np.frombuffer(data[i + 8:], '<f4').reshape(-1, CH).copy()
    for f in (out, out + '.osc', buf): os.remove(f)
    return k, a


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('probedir'); ap.add_argument('--step', type=int, default=1)
    a = ap.parse_args()
    WORK.mkdir(parents=True, exist_ok=True)
    ps = census.presets()[::a.step]
    olds = [dict({k: v for k, v in p['P'].items() if k != 'bpm'}, **STILL) for p in ps]
    arrs = pitchlib.arrays(olds)
    jobs = [(k, a.probedir, pitchlib.new_controls(o, cached=arr)) for k, (o, arr) in enumerate(zip(olds, arrs))]
    rec = {}
    with Pool(max(1, (os.cpu_count() or 4) - 2)) as pool:
        for k, buf in pool.imap(run, jobs): rec[k] = buf
    # the model with the SynthDef's draws
    njobs, where = [], []
    for k, (p, o) in enumerate(zip(ps, olds)):
        for frame in FRAMES:
            v = rec[k][frame]
            u = list(v[48:96]); octs = list(v[96:144]); rest = list(v[144:149])
            draws = u + octs + [rest[0], rest[1], rest[2], int(round(rest[3])), int(round(rest[4]))]
            njobs.append((o, 'draws', draws, {'played': 64.0 if frame >= 11 else 57.0}))
            where.append((k, frame))
    model = pitchlib.notes(njobs)
    worst, bad, per = 0.0, [], {}
    stepped = 0
    for (k, frame), m in zip(where, model):
        v = rec[k][frame]; n = len(m['osc'])
        d = max(np.abs(np.array(m['osc']) - v[:n]).max(), np.abs(np.array(m['comb']) - v[24:24 + n]).max())
        stepped += (frame == 7 and (v[147] > 0.5 or v[148] > 0.5))
        p = ps[k]; key = '%s/%d' % (p['bank'], p['slot'])
        per[key] = max(per.get(key, 0.0), d); worst = max(worst, d)
        if d > 1e-4: bad.append((key, p['name'], FRAMES[frame], float(d)))
    print('presets %d, moments %d each: %d presets within 1e-4 st; largest difference %.3g st (sets on a later step at tick 2: %d presets)'
          % (len(per), len(FRAMES), sum(1 for x in per.values() if x <= 1e-4), worst, stepped))
    for b in bad[:20]: print('  DIFFERS', b)
    return 0 if not bad else 1


if __name__ == '__main__':
    sys.exit(main())
