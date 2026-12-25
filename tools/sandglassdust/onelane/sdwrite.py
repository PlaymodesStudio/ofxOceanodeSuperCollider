# Minimal SynthDef (SCgf v2) writer for the test-rig helper defs (seed, taps, buffer players).
# Not delivered to the app: only used by the offline proofs.
import struct

def pstr(s): b = s.encode(); return bytes([len(b)]) + b

class Def:
    def __init__(s, name): s.name = name; s.consts = []; s.params = []; s.ugens = []
    def c(s, v):
        v = float(v)
        if v not in s.consts: s.consts.append(v)
        return (-1, s.consts.index(v))
    def control(s, rate, names_vals):          # one Control UGen holding the given (name, value) params
        start = len(s.params)
        for n, v in names_vals: s.params.append((n, float(v)))
        cls = {0: 'Control', 1: 'Control', 2: 'AudioControl'}[rate]
        idx = s.ug(cls, rate, [], len(names_vals), special=start)
        return [(idx, k) for k in range(len(names_vals))]
    def ug(s, cls, rate, ins, nout=1, special=0):
        ins = [i if isinstance(i, tuple) else s.c(i) for i in ins]
        s.ugens.append((cls, rate, ins, nout, special)); return len(s.ugens) - 1
    def o(s, idx, k=0): return (idx, k)
    def bytes(s):
        b = pstr(s.name) + struct.pack('>i', len(s.consts)) + b''.join(struct.pack('>f', v) for v in s.consts)
        b += struct.pack('>i', len(s.params)) + b''.join(struct.pack('>f', v) for n, v in s.params)
        b += struct.pack('>i', len(s.params)) + b''.join(pstr(n) + struct.pack('>i', i) for i, (n, v) in enumerate(s.params))
        b += struct.pack('>i', len(s.ugens))
        for cls, rate, ins, nout, sp in s.ugens:
            b += pstr(cls) + bytes([rate]) + struct.pack('>iih', len(ins), nout, sp)
            for a, k in ins: b += struct.pack('>ii', a, k)
            b += bytes([rate]) * nout
        b += struct.pack('>h', 0)
        return b
    def write(s, path):
        open(path, 'wb').write(b'SCgf' + struct.pack('>ih', 2, 1) + s.bytes())

def seed_def():
    d = Def('oneSeed'); (seed,) = d.control(1, [('seed', 1234)])
    imp = d.ug('Impulse', 1, [0.0, 0.0])
    d.ug('RandSeed', 1, [(imp, 0), seed])
    d.ug('FreeSelf', 1, [(imp, 0)])
    return d

def tap_def(n):
    """oneTap<n>: In.ar(in, n) -> Out.ar(out)"""
    d = Def('oneTap%d' % n); inb, out = d.control(1, [('in', 0), ('out', 0)])
    i = d.ug('In', 2, [inb], n)
    d.ug('Out', 2, [out] + [(i, k) for k in range(n)], 0)
    return d

def bufplay_def(n):
    """oneBuf<n>: PlayBuf.ar(n, buf, rate 1, trig 1, start 0, loop 0) -> Out.ar(out): sample-exact signals for the exact drive"""
    d = Def('oneBuf%d' % n); buf, out = d.control(1, [('buf', 0), ('out', 0)])
    p = d.ug('PlayBuf', 2, [buf, 1.0, 1.0, 0.0, 0.0, 0.0], n, special=0)
    d.ug('Out', 2, [out] + [(p, k) for k in range(n)], 0)
    return d

def locked_noise_def():
    """oneLockedNoise: a fixed noise buffer restarted when the trigger bus rises, x the level cable.
    Stands in for the Noise node so that two versions put the same noise under their own notes."""
    d = Def('oneLockedNoise'); buf, trig, lev, out = d.control(1, [('buf', 0), ('trig', 0), ('lev', 0), ('out', 0)])
    t = d.ug('In', 2, [trig], 1)
    l = d.ug('In', 2, [lev], 1)
    p = d.ug('PlayBuf', 2, [buf, 1.0, (t, 0), 0.0, 0.0, 0.0], 1)
    m = d.ug('BinaryOpUGen', 2, [(p, 0), (l, 0)], 1, special=2)     # 2 = '*'
    d.ug('Out', 2, [out, (m, 0)], 0)
    return d

def write_all(folder):
    for d in [seed_def(), tap_def(1), tap_def(2), bufplay_def(1), bufplay_def(2), locked_noise_def()]:
        d.write('%s/%s.scsyndef' % (folder, d.name))

if __name__ == '__main__':
    import sys; write_all(sys.argv[1])
