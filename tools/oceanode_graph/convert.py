#!/usr/bin/env python3
"""Convert a compiled SynthDef's control-rate graph into one OceanodeGraph UGen.

    convert.py IN.scsyndef OUT.scsyndef

The new def keeps the original's name, controls (names, defaults, variants), its
leaf UGens (controls, InFeedback, A2K, ControlRate) and its Out UGens; every other
UGen goes into the OceanodeGraph program (ugens/OceanodeGraph/OceanodeGraph.cpp),
which computes them with SuperCollider 3.13.0's own control-rate code, in graph
order, skipping what the outputs do not need. Refuses (exit 2) a def with an op the
UGen does not implement, an audio-rate op, or a leaf fed by a converted op.
"""
import struct, sys

MAGIC, VERSION = 7310, 2
OPS = {'BinaryOpUGen': 0, 'UnaryOpUGen': 1, 'MulAdd': 2, 'Sum3': 3, 'Sum4': 4, 'Clip': 5, 'Wrap': 6,
       'Select': 7, 'Sanitize': 8, 'HPZ1': 9, 'OnePole': 10, 'Lag': 11, 'Latch': 12, 'Sweep': 13,
       'RunningMax': 14, 'Impulse': 15, 'TRand': 16, 'LFNoise2': 17, 'In': 18,
       'InRange': 19, 'Delay1': 20, 'PulseCount': 21, 'EnvGen': 22}
BIN_OK = {0, 1, 2, 4, 5, 8, 9, 10, 11, 12, 13, 19, 25}      # + - * / % < > <= >= min max round pow
UN_OK = {0, 5, 8, 9, 10, 15, 28, 29}                        # neg abs ceil floor frac exp sin cos
LEAVES = {'Control', 'TrigControl', 'AudioControl', 'LagControl', 'InFeedback', 'A2K', 'ControlRate'}
STATIC_LEAVES = {'Control', 'ControlRate'}   # change only when set (or never): what depends on them alone is recomputed only then
SINKS = {'Out'}
SCALAR, CONTROL, AUDIO = 0, 1, 2


class Def:
    pass


def parse(data):
    i = 0
    def i32():
        nonlocal i; v = struct.unpack('>i', data[i:i + 4])[0]; i += 4; return v
    def i16():
        nonlocal i; v = struct.unpack('>h', data[i:i + 2])[0]; i += 2; return v
    def f32():
        nonlocal i; v = data[i:i + 4]; i += 4; return v          # raw bytes: exact
    def pstr():
        nonlocal i; n = data[i]; s = data[i + 1:i + 1 + n]; i += 1 + n; return s
    assert data[:4] == b'SCgf', 'not a SynthDef file'
    i = 4
    ver = i32(); assert ver == 2, 'SynthDef version %d' % ver
    nd = i16(); assert nd == 1, 'one def per file'
    d = Def()
    d.name = pstr()
    d.consts = [f32() for _ in range(i32())]
    d.params = [f32() for _ in range(i32())]
    d.pnames = [(pstr(), i32()) for _ in range(i32())]
    d.ugens = []
    for _ in range(i32()):
        cls = pstr().decode(); rate = data[i]; i += 1
        ni = i32(); no = i32(); sp = i16()
        ins = [(i32(), i32()) for _ in range(ni)]
        outs = list(data[i:i + no]); i += no
        d.ugens.append([cls, rate, sp, ins, outs])
    d.variants = []
    for _ in range(i16()):
        d.variants.append((pstr(), [f32() for _ in range(len(d.params))]))
    assert i == len(data), 'trailing bytes'
    return d


def write(d):
    out = bytearray(b'SCgf') + struct.pack('>ih', 2, 1)
    def pstr(s): out.extend(bytes([len(s)]) + s)
    pstr(d.name)
    out += struct.pack('>i', len(d.consts)) + b''.join(d.consts)
    out += struct.pack('>i', len(d.params)) + b''.join(d.params)
    out += struct.pack('>i', len(d.pnames))
    for n, k in d.pnames: pstr(n); out += struct.pack('>i', k)
    out += struct.pack('>i', len(d.ugens))
    for cls, rate, sp, ins, outs in d.ugens:
        pstr(cls.encode()); out += bytes([rate]) + struct.pack('>iih', len(ins), len(outs), sp)
        for a, b in ins: out += struct.pack('>ii', a, b)
        out += bytes(outs)
    out += struct.pack('>h', len(d.variants))
    for n, vals in d.variants: pstr(n); out += b''.join(vals)
    return bytes(out)


def fval(b):
    return struct.unpack('>f', b)[0]


def convert(d):
    ug = d.ugens
    prog_nodes = []
    for idx, (cls, rate, sp, ins, outs) in enumerate(ug):
        if cls in LEAVES or cls in SINKS: continue
        if cls not in OPS: raise SystemExit(2, 'unsupported UGen %s' % cls)
        if rate not in (SCALAR, CONTROL): raise SystemExit(2, '%s at rate %d' % (cls, rate))
        if cls == 'BinaryOpUGen' and sp not in BIN_OK: raise SystemExit(2, 'BinaryOp %d' % sp)
        if cls == 'UnaryOpUGen' and sp not in UN_OK: raise SystemExit(2, 'UnaryOp %d' % sp)
        for a, b in ins:
            if a >= 0 and ug[a][1] == AUDIO: raise SystemExit(2, '%s reads audio' % cls)
        if cls == 'In' and rate != CONTROL: raise SystemExit(2, 'In.ar')
        prog_nodes.append(idx)
    in_prog = set(prog_nodes)
    for idx, (cls, rate, sp, ins, outs) in enumerate(ug):
        if cls in LEAVES and any(a in in_prog for a, b in ins):
            raise SystemExit(2, 'leaf %s fed by a converted op' % cls)
    # the leaves the program reads
    leaves = []
    leaf_slot = {}
    for idx in prog_nodes:
        for a, b in ug[idx][3]:
            if a >= 0 and a not in in_prog and (a, b) not in leaf_slot:
                leaf_slot[(a, b)] = len(leaves); leaves.append((a, b))
    L, K = len(leaves), len(d.consts)
    out_slot = {}
    at = L + K
    for idx in prog_nodes:
        for o in range(len(ug[idx][4])): out_slot[(idx, o)] = at; at += 1
    def slot(a, b):
        if a == -1: return L + b
        if a in in_prog: return out_slot[(a, b)]
        return leaf_slot[(a, b)]
    def rate_of(a):
        return SCALAR if a == -1 else ug[a][1]
    nodes = []
    for idx in prog_nodes:
        cls, rate, sp, ins, outs = ug[idx]
        op = OPS[cls]
        special = sp if cls in ('BinaryOpUGen', 'UnaryOpUGen') else 0
        if cls == 'Impulse':        # 0 next_ii, 1 next_ki, 2 next_kk
            r0, r1 = rate_of(ins[0][0]), rate_of(ins[1][0])
            special = 0 if r0 == SCALAR and r1 == SCALAR else 1 if r1 == SCALAR else 2
            if r0 == SCALAR and r1 != SCALAR: raise SystemExit(2, 'Impulse next_ik')
        if cls == 'PulseCount':      # 0 next_0 (reset a scalar), 1 next_k
            r1 = rate_of(ins[1][0])
            special = 0 if r1 == SCALAR else 1
        if cls == 'EnvGen' and not (ins[4][0] == -1 and fval(d.consts[ins[4][1]]) == 0):
            raise SystemExit(2, 'EnvGen with a doneAction')
        if cls == 'Sweep' and not (rate_of(ins[0][0]) == CONTROL and rate_of(ins[1][0]) == CONTROL):
            raise SystemExit(2, 'Sweep with a scalar input (not next_kk)')
        assert len(ins) < 64 and len(outs) < 64 and special < 64
        nodes.append(((op | special << 5 | len(ins) << 11 | len(outs) << 17), [slot(a, b) for a, b in ins]))
    # the program's outputs: what the sinks read from it
    outputs = []
    for idx, (cls, rate, sp, ins, outs) in enumerate(ug):
        if cls in SINKS:
            for a, b in ins:
                if a in in_prog and (a, b) not in outputs: outputs.append((a, b))
    body = [float(fval(c)) for c in d.consts]
    body += [1 if ug[a][0] in STATIC_LEAVES else 0 for a, b in leaves]
    for h, s in nodes: body += [h] + s
    body += [out_slot[o] for o in outputs]
    program = [MAGIC, VERSION, L, K, len(nodes), len(outputs), 0] + body
    program[6] = len(program)
    for v in program[7 + K:]:
        assert float(v).is_integer() and 0 <= v < (1 << 24), v
    # the new def: leaves in their order, OceanodeGraph, the sinks
    nd = Def()
    nd.name, nd.params, nd.pnames, nd.variants = d.name, d.params, d.pnames, d.variants
    nd.consts = list(d.consts)
    cindex = {}
    for k, c in enumerate(nd.consts): cindex.setdefault(c, k)
    def const(v):
        b = struct.pack('>f', v)
        assert fval(b) == v or v != v
        if b not in cindex: cindex[b] = len(nd.consts); nd.consts.append(b)
        return (-1, cindex[b])
    keep = [idx for idx, u in enumerate(ug) if u[0] in LEAVES]
    newidx = {old: k for k, old in enumerate(keep)}
    nd.ugens = []
    for old in keep:
        cls, rate, sp, ins, outs = ug[old]
        nd.ugens.append([cls, rate, sp, [(newidx[a] if a >= 0 else -1, b) for a, b in ins], outs])
    g = len(nd.ugens)
    ginputs = [const(float(v)) for v in program] + [(newidx[a], b) for a, b in leaves]
    nd.ugens.append(['OceanodeGraph', CONTROL, 0, ginputs, [CONTROL] * len(outputs)])
    gout = {o: k for k, o in enumerate(outputs)}
    for idx, (cls, rate, sp, ins, outs) in enumerate(ug):
        if cls in SINKS:
            m = []
            for a, b in ins:
                if a == -1: m.append((-1, b))
                elif a in in_prog: m.append((g, gout[(a, b)]))
                else: m.append((newidx[a], b))
            nd.ugens.append([cls, rate, sp, m, outs])
    stats = {'nodes': len(nodes), 'leaves': L, 'outputs': len(outputs), 'ugens_before': len(ug), 'ugens_after': len(nd.ugens)}
    return nd, stats


if __name__ == '__main__':
    src, dst = sys.argv[1], sys.argv[2]
    d = parse(open(src, 'rb').read())
    nd, stats = convert(d)
    data = write(nd)
    assert parse(data).name == d.name
    open(dst, 'wb').write(data)
    print(d.name.decode(), stats)
