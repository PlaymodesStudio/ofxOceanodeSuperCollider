#!/usr/bin/env python3
"""Render the same score with two builds of one SynthDef in scsynth -N and compare the samples.

    nulltest.py <old.scsyndef> <new.scsyndef>

A seeded noise + sine + impulse source feeds the SynthDef's `in`; at 1 s every other control moves off its
default. 3 s, 32 channels (16 audio outputs, then control buses 0..15). NULL means every sample is equal.
equivalence.py leaves the two builds under <tmp>/oceanode_synthdef_share/out/{base,new}/.
"""
import sys, struct, subprocess, pathlib, hashlib
import equivalence as eq
from equivalence import S, OA
SCSYNTH = OA / 'Scsynth/bin/scsynth'
SR, DUR, NCH = 48000, 3.0, 32

def string(s): b = s.encode() + b'\0'; return b + b'\0' * ((-len(b)) % 4)
def message(address, *args):
    tags = ','; data = b''
    for v in args:
        if isinstance(v, str): tags += 's'; data += string(v)
        elif isinstance(v, bytes): tags += 'b'; data += struct.pack('>I', len(v)) + v + b'\0' * ((-len(v)) % 4)
        elif isinstance(v, int): tags += 'i'; data += struct.pack('>i', v)
        else: tags += 'f'; data += struct.pack('>f', v)
    return string(address) + string(tags) + data
def bundle(t, messages):
    b = b'#bundle\0' + struct.pack('>Q', round(t * 2**32))
    for m in messages: b += struct.pack('>I', len(m)) + m
    return struct.pack('>I', len(b)) + b

def controls(path):
    b = path.read_bytes(); r = eq.R(b); r.p = 4
    ver = r.i32(); r.i16(); I = r.i32 if ver >= 2 else r.i16
    name = r.pstr(); K = I(); r.p += 4 * K
    P = I(); vals = [r.f32() for _ in range(P)]
    N = I(); names = [(r.pstr(), I()) for _ in range(N)]
    names.sort(key=lambda x: x[1]); out = []
    for k, (n, i) in enumerate(names):
        end = names[k + 1][1] if k + 1 < len(names) else P
        out.append((n, vals[i:end]))
    return name, out

def helpers():
    d = S / 'nt'; d.mkdir(exist_ok=True)
    if not (d / 'NTSrc.scsyndef').exists():
        (d / 'run.scd').write_text('''
SynthDef(\\NTSeed, { RandSeed.ir(1, 4711) }).writeDefFile("%s");
SynthDef(\\NTSrc, { Out.ar(\\out.kr(100), Array.fill(16, {|i| WhiteNoise.ar(0.2) + SinOsc.ar(110 * (i + 1), 0, 0.2) + Impulse.ar(3 + i) })) }).writeDefFile("%s");
SynthDef(\\NTKr, { Out.ar(16, K2A.ar(In.kr(0, 16))) }).writeDefFile("%s");
"NT_DONE".postln; 0.exit;''' % (d, d, d))
        log = eq.sclang([str(d / 'run.scd')], 'new'); assert 'NT_DONE' in log, log[-2000:]
    return [d / f for f in ('NTSeed.scsyndef', 'NTSrc.scsyndef', 'NTKr.scsyndef')]

def render(defpath, tag):
    name, ctl = controls(defpath)
    t0 = [message('/d_recv', p.read_bytes()) for p in helpers()] + [message('/d_recv', defpath.read_bytes())]
    score = bundle(0, t0)
    args = []
    for n, v in ctl:
        if n == 'in': args += ['in', 100.0]
        elif n == 'out': args += ['out', 0.0]
    score += bundle(0.05, [message('/s_new', 'NTSeed', 1000, 0, 0), message('/s_new', 'NTSrc', 1001, 1, 0),
                           message('/s_new', name, 1002, 1, 0, *args), message('/s_new', 'NTKr', 1003, 1, 0)])
    moved = []
    for n, v in ctl:
        if n in ('in', 'out') or 'bus' in n or 'buf' in n or n.startswith('voice'): continue
        moved.append(message('/n_setn', 1002, n, len(v), *[float(x * 0.9 + 0.05) for x in v]))
    if moved: score += bundle(1.0, moved)
    score += bundle(DUR, [message('/c_set', 0, 0.0)])
    sp = S / 'nt' / f'{tag}.osc'; wav = S / 'nt' / f'{tag}.wav'; sp.write_bytes(score); wav.unlink(missing_ok=True)
    plug = f"{OA / 'Scsynth/bin/plugins'}:{OA / 'Scsynth/plugins'}:{OA / 'Extensions'}"
    r = subprocess.run([str(SCSYNTH), '-N', str(sp), '_', str(wav), str(SR), 'WAV', 'float', '-o', str(NCH), '-i', '0', '-z', '64',
                        '-D', '0', '-w', '16384', '-m', '2097152', '-a', '4096', '-U', plug], capture_output=True, text=True, timeout=1200)
    assert wav.exists(), (r.stdout[-1500:], r.stderr[-1500:])
    bad = [l for l in r.stdout.split('\n') if 'FAILURE' in l or 'not found' in l or 'exception' in l.lower()]
    return wav.read_bytes(), bad

def nulltest(a, b):
    wa, ba = render(pathlib.Path(a), 'a'); wb, bb = render(pathlib.Path(b), 'b')
    da = wa[wa.index(b'data') + 8:]; db = wb[wb.index(b'data') + 8:]
    fa = struct.unpack('<%df' % (len(da) // 4), da[:len(da) // 4 * 4])
    peak = max((abs(x) for x in fa[::7] if x == x), default=0.0)
    same = da == db and len(da) > 1000
    print(f"{'NULL ' if same else 'DIFFERENT '} {pathlib.Path(a).stem}: {len(wa)} bytes, peak {peak:.3f}{' SILENT' if peak == 0 else ''}{' server: ' + '; '.join((ba + bb)[:2]) if ba or bb else ''}")
    return same, peak

if __name__ == '__main__':
    nulltest(sys.argv[1], sys.argv[2])
