#!/usr/bin/env python3
"""WaspBox's server chain as scWaspBox wires it, offline (NRT):

    WaspBox synth (\\modon 1, \\modbus, \\modgate)  -> FX in bus
    root group after it:  ModGate (the synth's gates) -> ModEnv -> ModRoute (Env 1 -> Cutoff)
                          -> mixerProRvb (FX in -> out 0)

Checks: an envelope routed to Cutoff changes the sound (the gates reach the
envelope through ModGate); route amount 0 equals the synth without modulation;
the reverb stage gives wet signal on the node's bus and a tail after the note.

  python3.14 tools/waspbox/chain_test.py [WaspBox4_2.scsyndef] [work dir]
"""
import sys, pathlib
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import sc

DATA = sc.ROOT.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider/Synthdefs'
defpath = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 and sys.argv[1] else None
work = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else '/tmp/waspbox_chain_test')
work.mkdir(parents=True, exist_ok=True)
if defpath is None:
    defpath = sc.compile(work / 'build', 4, 2)
N, CH, DUR = 4, 2, 4.0
MOD, STRIDE = 100, 16             # target buses (control)
SRC = 300                         # source block: Env 1 at SRC, velocity at SRC + 16, random at SRC + 32
GATE_IN, GATE_OUT, FX_IN = 64, 72, 80   # audio buses
m = sc.message


def score(route_amount, fx, modulation=True):
    s = [sc.bundle(0, m('/d_load', str(defpath)), m('/d_loadDir', str(DATA / 'Defaults/Modulation')),
                   m('/d_loadDir', str(DATA / 'Defaults/MixerPro')))]
    out = FX_IN if fx else 0
    syn = ['out', out, 'cutoff', 120.0, 'resonance', 50.0, 'filterenv', 0.0]
    if modulation:
        syn += ['modon', 1.0, 'modbus', MOD, 'modstride', STRIDE, 'modgate', GATE_IN]
    msgs = [m('/s_new', defpath.stem, 1000, 0, 0, *syn),
            m('/g_new', 2000, 3, 1000)]   # the root, after the synth
    if modulation:
        msgs += [m('/s_new', 'ModGate4', 2001, 1, 2000, 'gate_sel', 1.0, 'out', GATE_OUT, 'vel', SRC + 16, 'rnd', SRC + 32),
                 m('/n_mapan', 2001, 'gate_ar', GATE_IN, N),
                 m('/s_new', 'ModEnv4', 2002, 1, 2000, 'gate', GATE_OUT, 'out', SRC, 'velbus', SRC + 16),
                 m('/n_setn', 2002, 'atk', N, *[0.4] * N), m('/n_setn', 2002, 'dec', N, *[0.5] * N),
                 m('/n_setn', 2002, 'sus', N, *[0.3] * N), m('/n_setn', 2002, 'rel', N, *[0.3] * N),
                 m('/s_new', 'ModRoute4', 2003, 1, 2000, 'src', SRC, 'out', MOD + 1 * STRIDE, 'scale', 512.0,
                   'amount', float(route_amount), 'bipolar', 0.0)]
    if fx:
        msgs += [m('/s_new', 'mixerProRvb2', 2004, 1, 2000, 'in', FX_IN, 'out', 0, 'on', 1.0, 'mix', 0.5,
                   'decay', 2.0, 'size', 30.0)]
    s.append(sc.bundle(0.01, *msgs))
    s.append(sc.bundle(0.2, m('/n_setn', 1000, 'pitch', N, 45.0, 52.0, 60.0, 60.0),
                            m('/n_setn', 1000, 'gate', N, 1.0, 1.0, 0.0, 0.0)))
    s.append(sc.bundle(1.6, m('/n_setn', 1000, 'gate', N, 0.0, 0.0, 0.0, 0.0)))
    return s


ok = True
# ModGate's held gates carry each note's level (velocity): gates 1.0 and 0.7 on
# voices 0 and 1, read on hardware buses 2..5 of a 6-channel render
levels = sc.render([sc.bundle(0, m('/d_load', str(defpath)), m('/d_loadDir', str(DATA / 'Defaults/Modulation'))),
                    sc.bundle(0.01, m('/s_new', defpath.stem, 1000, 0, 0, 'out', 0, 'modon', 1.0, 'modbus', MOD,
                                      'modstride', STRIDE, 'modgate', GATE_IN),
                              m('/g_new', 2000, 3, 1000),
                              m('/s_new', 'ModGate4', 2001, 1, 2000, 'gate_sel', 1.0, 'out', 2, 'vel', SRC + 16,
                                'rnd', SRC + 32),
                              m('/n_mapan', 2001, 'gate_ar', GATE_IN, N)),
                    sc.bundle(0.2, m('/n_setn', 1000, 'pitch', N, 45.0, 52.0, 60.0, 60.0),
                              m('/n_setn', 1000, 'gate', N, 1.0, 0.7, 0.0, 0.0))], work / 'levels.wav', 6, 1.0)
held = levels[int(0.5 * sc.SR), 2:4]
print(f'ModGate held levels: {held[0]:.4f}, {held[1]:.4f} (gates 1.0, 0.7)')
ok &= abs(held[0] - 1.0) < 1e-4 and abs(held[1] - 0.7) < 1e-4
dry = sc.render(score(0, False, modulation=False), work / 'dry.wav', CH, DUR)
zero = sc.render(score(0, False), work / 'route0.wav', CH, DUR)
env = sc.render(score(0.5, False), work / 'env.wav', CH, DUR)
d0 = float(np.max(np.abs(zero - dry)))
d1 = float(np.max(np.abs(env - dry)))
print(f'dry peak {np.max(np.abs(dry)):.4f}; route amount 0 vs no modulation: {d0:.3g}; Env 1 -> Cutoff 0.5: {d1:.3g}')
ok &= np.max(np.abs(dry)) > 1e-3 and d0 == 0.0 and d1 > 1e-2
# the envelope opens the filter: more high-frequency energy while it is up (attack .4 s)
def hf(x, a, b):
    seg = x[int(a * sc.SR):int(b * sc.SR), 0]
    return float(np.sqrt(np.mean(np.diff(seg) ** 2)))
print(f'HF energy 0.5-1.2 s: dry {hf(dry, .5, 1.2):.4f}, env {hf(env, .5, 1.2):.4f}')
ok &= hf(env, .5, 1.2) > hf(dry, .5, 1.2) * 1.2
wet = sc.render(score(0, True), work / 'wet.wav', CH, DUR)
tail = float(np.sqrt(np.mean(wet[int(2.4 * sc.SR):int(3.0 * sc.SR)] ** 2)))
drytail = float(np.sqrt(np.mean(dry[int(2.4 * sc.SR):int(3.0 * sc.SR)] ** 2)))
print(f'reverb: peak {np.max(np.abs(wet)):.4f}, tail rms 2.4-3.0 s {tail:.5f} (dry {drytail:.5f})')
ok &= tail > drytail * 3 and tail > 1e-4
print('PASS' if ok else 'FAIL')
sys.exit(0 if ok else 1)
