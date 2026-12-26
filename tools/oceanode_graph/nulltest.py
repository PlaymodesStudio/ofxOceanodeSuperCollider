#!/usr/bin/env python3
"""Prove a converted ModLfoX / ModLfoXE build plays the original's samples.

    nulltest.py ORIGINAL.scsyndef CONVERTED.scsyndef [--quick]

Renders both with the app's scsynth -N (core UGens, OceanodeAnalog and
ugens/OceanodeGraph), the LFO's every output tapped, over a set of LFO settings
(each model, the shaping stages, trigger modes with a gate cable, transport lock,
random seeds, mid-run model switches; ModLfoXE: sequences, Restart, Gated, AM, Exp),
and compares the samples exactly. Exit 0 when every case is identical.
Also prints each case's instructions retired (load-independent CPU).
Needs numpy. Helper defs: testdefs/ (see its README).
"""
import os, re, struct, subprocess, sys, tempfile, pathlib
import numpy as np
import convert

HERE = pathlib.Path(__file__).resolve().parent
ADDON = HERE.parents[1]
APP = pathlib.Path(os.environ.get('OCEANODE_APP_DATA', ADDON.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider'))
SCSYNTH = APP / 'Scsynth/bin/scsynth'
PLUG = ':'.join(str(p) for p in [APP / 'Scsynth/bin/plugins', APP / 'Extensions/OceanodeAnalog', ADDON / 'ugens/OceanodeGraph'])
SR = 44100


def pad(b): return b + b'\0' * (4 - len(b) % 4)


def msg(addr, *args):
    tags, data = ',', b''
    for a in args:
        if isinstance(a, int): tags += 'i'; data += struct.pack('>i', a)
        elif isinstance(a, float): tags += 'f'; data += struct.pack('>f', a)
        elif isinstance(a, bytes): tags += 'b'; data += struct.pack('>i', len(a)) + (a + b'\0' * (-len(a) % 4))
        else: tags += 's'; data += pad(a.encode())
    return pad(addr.encode()) + pad(tags.encode()) + data


def bundle(t, msgs):
    secs = int(t); frac = int((t - secs) * 2 ** 32)
    b = b'#bundle\0' + struct.pack('>II', secs, frac)
    for m in msgs: b += struct.pack('>i', len(m)) + m
    return struct.pack('>i', len(b)) + b


def defaults(path):
    """The def's controls: name -> default value or list"""
    d = convert.parse(open(path, 'rb').read())
    vals = [struct.unpack('>f', p)[0] for p in d.params]
    names = sorted(((n.decode(), k) for n, k in d.pnames), key=lambda x: x[1])
    out = {}
    for i, (n, k) in enumerate(names):
        end = names[i + 1][1] if i + 1 < len(names) else len(vals)
        out[n] = vals[k] if end - k == 1 else vals[k:end]
    return d.name.decode(), out


def setmsgs(nid, d):
    ms = []
    for k, v in d.items():
        if isinstance(v, (list, tuple)): ms.append(msg('/n_setn', nid, k, len(v), *[float(x) for x in v]))
        else: ms.append(msg('/n_set', nid, k, float(v)))
    return ms


def score(defpath, name, cfg, events, dur, n):
    helpers = [HERE / 'testdefs' / f for f in ('BenchSeed.scsyndef', 'BenchTapK16.scsyndef', 'BenchGate16.scsyndef', 'BenchClock.scsyndef')]
    t0 = [msg('/d_recv', open(p, 'rb').read()) for p in [defpath] + helpers]
    t1 = [msg('/g_new', 1, 0, 0), msg('/s_new', 'BenchSeed', 999, 0, 1, 'seed', 1234.0),
          msg('/s_new', 'BenchClock', 998, 1, 1, 'out', 200.0, 'bpm', 132.0),
          msg('/s_new', 'BenchGate16', 997, 1, 1, 'out', 300.0), msg('/s_new', 'BenchGate16', 996, 1, 1, 'out', 316.0)]
    c = dict(cfg); c.update({'gate': 300, 'transportbus': 200, 'out': 400})
    t1.append(msg('/s_new', name, 1000, 1, 1)); t1 += setmsgs(1000, c)
    for k in range(0, n, 16): t1.append(msg('/s_new', 'BenchTapK16', 1100 + k, 1, 1, 'in', float(400 + k)))
    s = bundle(0, t0) + bundle(0, t1)
    for t, d in sorted(events, key=lambda e: e[0]): s += bundle(t, setmsgs(1000, d))
    return s + bundle(dur, [msg('/g_freeAll', 0)])


def render(s, dur, outs, tmp):
    osc, wav = tmp / 'n.osc', tmp / 'n.wav'
    osc.write_bytes(s)
    p = subprocess.run(['/usr/bin/time', '-l', str(SCSYNTH), '-N', str(osc), '_', str(wav), str(SR), 'WAVE', 'float', '-o', str(outs),
                        '-i', '0', '-U', PLUG, '-D', '0', '-c', '32768', '-a', '32768', '-m', '2097152'], capture_output=True, text=True)
    if 'FAILURE' in p.stdout or 'not installed' in p.stdout or 'OceanodeGraph:' in p.stdout:
        raise SystemExit(p.stdout[-1500:])
    m = re.search(r'(\d+)\s+instructions retired', p.stderr)
    d = wav.read_bytes(); i = d.find(b'data'); nb = struct.unpack('<I', d[i + 4:i + 8])[0]
    return (int(m.group(1)) / 1e9 if m else -1), np.frombuffer(d[i + 8:i + 8 + nb], dtype=np.float32)


def cases(name, base, n):
    ext = name.startswith('ModLfoXE')
    v = lambda x: [x] * n
    W = lambda *w: list(w)
    cs = [
        ('classic sine', dict(modeweights=W(1, 0, 0, 0, 0, 0), freq=v(1.3)), []),
        ('classic tri pw skew', dict(modeweights=W(1, 0, 0, 0, 0, 0), round=v(0.0), pw=v(0.3), skew=v(0.4), freq=v(0.7)), []),
        ('noise', dict(modeweights=W(0, 1, 0, 0, 0, 0), noise=1.0, nscale=3.0, seed=4322.0, freq=v(0.2)), []),
        ('random stepped smooth', dict(modeweights=W(0, 0, 1, 0, 0, 0), rsmooth=0.2, seed=77.0), []),
        ('random smooth', dict(modeweights=W(0, 0, 0, 1, 0, 0), seed=77.0), []),
        ('random jumps share', dict(modeweights=W(0, 0, 0, 0, 1, 0), rshare=0.5, seed=77.0), []),
        ('blend all + manual', dict(modeweights=W(0.2, 0.3, 0.1, 0.2, 0.2, 0.1), manualvalue=0.7, seed=9.0), []),
        ('pow bipow steps S&H smooth', dict(modeweights=W(1, 0, 0, 0, 0, 0), pow=v(0.5), bipow=v(-0.4), steps=3.5, sh=v(4.0), shglide=0.05, smooth=0.3), []),
        ('trigger 1 restart, detune', dict(modeweights=W(1, 0, 0, 0, 0, 0), trigmode=1.0, restartsec=0.5, freqdetune=v(0.3)), []),
        ('trigger 2 one-shot', dict(modeweights=W(1, 0, 0, 0, 0, 0), trigmode=2.0, phasepower=2.0), []),
        ('transport + S&H beats', dict(transport=1.0, cpb=v(0.5), sh=v(1.0), shcpb=v(2.0), repeatloop=0.0), []),
        ('seed 0, wander', dict(seed=0.0, wander=0.7, wanderrate=2.0, freqdetune=v(0.5), modeweights=W(1, 0, 0, 0, 0, 0)), []),
        ('mid-run switches', dict(modeweights=W(0, 1, 0, 0, 0, 0), seed=5.0), [(1.5, {'modeweights': W(1, 0, 0, 0, 0, 0)}),
                                                                             (3.0, {'modeweights': W(0, 0, 1, 0, 0, 0), 'rsmooth': 0.3}),
                                                                             (4.5, {'pow': v(0.6), 'rsmooth': 0.0}), (5.5, {'reset': 1.0})]),
    ]
    if ext:
        cs += [
            ('XE sequence 1..3, Restart, retrig', dict(modeweights=W(0, 0, 1, 0, 0, 0), rseq=1.0, trigmode=3.0), [(2.0, {'retrig': 1.0}), (3.0, {'rseq': 3.0}), (4.0, {'retrig': 2.0})]),
            ('XE gated depth', dict(modeweights=W(1, 0, 0, 0, 0, 0), gated=1.0, gthresh=0.2, gdecay=0.4, grelease=0.3, freq=v(2.0)), [(3.0, {'gdecay': 1.2, 'grelease': 0.05})]),
            ('XE AM, exp, out scale, step round', dict(amamt=0.7, amwave=1.0, amlen=2.0, ampow=1.8, exp=2.5, oscale=0.7, ooffset=0.2, stepround=1.0, steps=5.0, detunecurve=2.0, amvoices=float(n), freqdetune=v(0.3)), []),
        ]
    for label, kw, ev in cs:
        c = dict(base); c.update(kw)
        yield label, c, ev


def main():
    if len(sys.argv) < 3: raise SystemExit(__doc__)
    orig, conv = sys.argv[1], sys.argv[2]
    dur = 3.0 if '--quick' in sys.argv else 6.0
    name, base = defaults(orig)
    n = len(base['freq']) if isinstance(base['freq'], list) else 1
    outs = ((n + 15) // 16) * 16
    ok = total = 0
    with tempfile.TemporaryDirectory() as td:
        tmp = pathlib.Path(td)
        for label, cfg, ev in cases(name, base, n):
            ca, a = render(score(orig, name, cfg, ev, dur, n), dur, outs, tmp)
            cb, b = render(score(conv, name, cfg, ev, dur, n), dur, outs, tmp)
            same = len(a) == len(b) and bool((a == b).all())
            total += 1; ok += same
            print(f'{label:36s} {"identical" if same else "DIFFERS (max %.3g)" % float(np.abs(a[:min(len(a), len(b))] - b[:min(len(a), len(b))]).max())}'
                  f'   instructions {ca:.2f} -> {cb:.2f} G', flush=True)
    print(f'{name}: {ok} of {total} identical')
    sys.exit(0 if ok == total else 1)


if __name__ == '__main__':
    main()
