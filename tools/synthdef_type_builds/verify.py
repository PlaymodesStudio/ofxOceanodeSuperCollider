#!/usr/bin/env python3
"""Proof for a source converted to OceanodeTypeBuild.

    python3.14 tools/synthdef_type_builds/verify.py <app>/bin/data <Name> <source under synthdefs/> <control> <types> [--variables 4] [--time-channels 13]

1. The ordinary build from the converted source has the same bytes as the one
   from the committed source (git HEAD), at 2 channels and at --time-channels.
2. For every type: the ordinary build set to that type and the single-type
   build, rendered offline from the same score (an input signal, gates
   toggling, levels up), give the same samples. A synth with random UGens
   cannot (another seed order): then the levels are compared and it says so.
3. Cost of the ordinary build and of each single-type build at --time-channels.
Prints one line per type and a last line "VERDICT ...". Changes nothing.
"""
import argparse, math, os, pathlib, struct, subprocess, sys, tempfile, shutil
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parents[2]

def pad(b): return b + b'\0' * (4 - len(b) % 4)
def msg(addr, *args):
    tags = ','; data = b''
    for a in args:
        if isinstance(a, int): tags += 'i'; data += struct.pack('>i', a)
        elif isinstance(a, float): tags += 'f'; data += struct.pack('>f', a)
        else: tags += 's'; data += pad(a.encode())
    return pad(addr.encode()) + pad(tags.encode()) + data
def bundle(t, msgs):
    b = b'#bundle\0' + struct.pack('>Q', int(t * (1 << 32)))
    for m in msgs: b += struct.pack('>i', len(m)) + m
    return struct.pack('>i', len(b)) + b
def controls(path):
    b = open(path, 'rb').read(); p = [10]
    def i32(): v = struct.unpack('>i', b[p[0]:p[0]+4])[0]; p[0] += 4; return v
    def ps(): n = b[p[0]]; s = b[p[0]+1:p[0]+1+n].decode('latin1'); p[0] += 1 + n; return s
    ps(); nconst = i32(); p[0] += 4 * nconst; nparams = i32(); p[0] += 4 * nparams
    names = {}
    for _ in range(i32()):
        n = ps(); names[n] = i32()
    idx = sorted(names.values()) + [nparams]
    return {n: idx[idx.index(i) + 1] - i for n, i in names.items()}
def load(p):
    b = open(p, 'rb').read(); i = 12; ch = 1
    while i < len(b):
        cid = b[i:i+4]; sz = struct.unpack('<I', b[i+4:i+8])[0]
        if cid == b'fmt ': ch = struct.unpack('<H', b[i+10:i+12])[0]
        if cid == b'data' or i + 8 + sz > len(b):
            n = (len(b) - i - 8) // 4 // ch * ch
            return np.frombuffer(b[i+8:i+8+n*4], dtype='<f4').reshape(-1, ch)
        i += 8 + sz + (sz & 1)
    return np.zeros((0, ch), dtype='<f4')

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('data', type=pathlib.Path); ap.add_argument('name'); ap.add_argument('source'); ap.add_argument('control'); ap.add_argument('types', type=int)
    ap.add_argument('--variables', nargs='*', default=[]); ap.add_argument('--time-channels', type=int, default=13); ap.add_argument('--seconds', type=float, default=30); ap.add_argument('--set', nargs='*', default=[], metavar='control=value', help='controls to set on every channel, to make the synth sound'); ap.add_argument('--gate', nargs='*', default=[], help='more controls to toggle 0/1 four times a second'); ap.add_argument('--extensions', action='store_true', help='load every Extensions plugin too (slower start, noisier timing): for synths that use them')
    a = ap.parse_args()
    sc = a.data / 'Supercollider'; W = pathlib.Path(tempfile.mkdtemp(prefix='typeverify-')); (W / 'home').mkdir()
    conf = (sc / 'tmp/synthdefCompiler/sclang_conf.yaml').read_text().replace(str(sc / 'SynthdefSources/Oceanode'), str(ROOT / 'synthdefs/Oceanode'))
    (W / 'conf.yaml').write_text(conf)
    head = W / 'head.scd'; head.write_bytes(subprocess.run(['git', '-C', str(ROOT), 'show', 'HEAD:synthdefs/' + a.source], capture_output=True).stdout)
    (W / 'src.scd').write_text('''(
~synthCreator.value("TypeVerifySource", {|n|
	Out.ar(OceanodeOutput.kr(\\out), n.collect { |i| LFSaw.ar(41.3 * (i + 1) * 1.37, 0, 0.2) + Impulse.ar(3 + i, 0, 0.5) });
}, category: "Test");
)''')
    def comp(out, source, n, suffix=None, variables=True):
        args = [str(sc / 'Sclang/osx/sclang'), '-l', str(W / 'conf.yaml'), str(ROOT / 'synthdefs/Oceanode/compileExact.scd'), str(W / out), str(source), str(n)] + (list(a.variables) if variables else []) + ([suffix] if suffix else [])
        r = subprocess.run(args, env=dict(os.environ, HOME=str(W / 'home')), stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=900)
        if 'COMPILE_EXACT_OK' not in r.stdout: return None
        v = ''.join('_' + x for x in a.variables) if variables else ''
        f = W / out / (a.name if variables else 'TypeVerifySource') / ((a.name if variables else 'TypeVerifySource') + str(n) + v + (suffix or '') + '.scsyndef')
        return f if f.exists() else None
    nt = a.time_channels
    problems = []
    # 1. same bytes
    for n in (2, nt):
        h = comp('head', head, n); w = comp('new', ROOT / 'synthdefs' / a.source, n)
        if not h or not w: print('VERDICT FAIL: the ordinary build did not compile at', n); return
        if h.read_bytes() != w.read_bytes(): problems.append('ordinary build bytes differ at %d channels' % n)
    print('ordinary build bytes: %s' % ('same as the committed source' if not problems else problems[0]))
    for n in (2, nt): comp('new', W / 'src.scd', max(n, 2), variables=False)
    typed = {}
    for n in (2, nt):
        for k in range(a.types):
            typed[(n, k)] = comp('new', ROOT / 'synthdefs' / a.source, n, '@%s%d' % (a.control, k))
            if not typed[(n, k)]: print('VERDICT FAIL: single-type build %d did not compile at %d channels' % (k, n)); return
    plugins = str(sc / 'Scsynth/bin/plugins') + (':' + str(sc / 'Extensions') if a.extensions else '')
    def render(defname, n, k, dur, wav, play=True):
        v = ''.join('_' + x for x in a.variables)
        f = W / 'new' / a.name / (defname + '.scsyndef')
        ctl = controls(f)
        ev = [bundle(0, [msg('/d_load', str(W / ('new/TypeVerifySource/TypeVerifySource%d.scsyndef' % n))), msg('/d_load', str(f))])]
        m = [msg('/s_new', 'TypeVerifySource%d' % n, 1000, 0, 0, 'out', 600)]
        gates = [c for c in ctl if c in ('gate', 'trigger', 'trig', 't_trig', 'gatein') or c in a.gate]
        if play:
            m.append(msg('/s_new', defname, 1001, 1, 0, 'out', 0, *(['in', 600] if 'in' in ctl else [])))
            m.append(msg('/n_setn', 1001, a.control, ctl[a.control], *[float(k)] * ctl[a.control]))
            for c in ('levels', 'level', 'amp', 'mix', 'drywet', 'gain'):
                if c in ctl: m.append(msg('/n_setn', 1001, c, ctl[c], *[0.7] * ctl[c]))
            for pair in a.set:
                c, value = pair.split('=')
                if c in ctl: m.append(msg('/n_setn', 1001, c, ctl[c], *[float(value)] * ctl[c]))
        ev.append(bundle(0.1, m))
        t = 0.25; on = True
        while play and gates and t < dur:
            ev.append(bundle(t, [msg('/n_setn', 1001, g, ctl[g], *[1.0 if on else 0.0] * ctl[g]) for g in gates])); on = not on; t += 0.25
        ev.append(bundle(dur, [msg('/c_set', 0, 0.0)]))
        (W / 's.osc').write_bytes(b''.join(ev))
        t0 = os.times()
        subprocess.run([str(sc / 'Scsynth/bin/scsynth'), '-N', str(W / 's.osc'), '_', str(wav), '44100', 'WAV', 'float', '-o', str(max(n, 2)), '-i', '0', '-D', '0', '-z', '64', '-d', '131072', '-m', '2097152', '-w', '16384', '-n', '32768', '-a', '32768', '-c', '32768', '-U', plugins], capture_output=True)
        t1 = os.times(); return (t1.children_user + t1.children_system) - (t0.children_user + t0.children_system)
    v = ''.join('_' + x for x in a.variables)
    full2 = '%s2%s' % (a.name, v); fullN = '%s%d%s' % (a.name, nt, v)
    db = lambda x: 20 * math.log10(max(float(np.sqrt((x.astype(float) ** 2).mean())) if x.size else 0, 1e-9))
    render(full2, 2, 0, 3, W / 'a.wav'); render(full2, 2, 0, 3, W / 'a2.wav')
    deterministic = np.array_equal(load(W / 'a.wav'), load(W / 'a2.wav'))
    base = min(render(fullN, nt, 0, a.seconds, W / 't.wav', play=False) for _ in range(3))
    full = min(render(fullN, nt, 0, a.seconds, W / 't.wav') for _ in range(3))
    full_pct = 100 * (full - base) / a.seconds
    print('ordinary build at %d channels: %.2f %% of a core%s' % (nt, full_pct, '' if deterministic else '  (random UGens: samples cannot be compared, levels are)'))
    best = 0; ok = True
    for k in range(a.types):
        render(full2, 2, k, 3, W / 'a.wav'); x = load(W / 'a.wav')
        render('%s2%s@%s%d' % (a.name, v, a.control, k), 2, k, 3, W / 'b.wav'); y = load(W / 'b.wav')
        m = min(len(x), len(y)); x = x[:m]; y = y[:m]
        same = np.array_equal(x, y)
        level = abs(db(x) - db(y)) < 3.0
        t = min(render('%s%d%s@%s%d' % (a.name, nt, v, a.control, k), nt, k, a.seconds, W / 't.wav') for _ in range(3))
        pct = 100 * (t - base) / a.seconds; best = max(best, full_pct - pct)
        res = 'identical samples' if same else ('same level (%.1f dB)' % db(x) if (not deterministic and level) else 'DIFFERENT: %.1f dB vs %.1f dB' % (db(x), db(y)))
        if not same and not (not deterministic and level): ok = False
        if db(x) < -150: res += ' [silent: not a proof]'
        print('  type %d: %.2f %%  %s' % (k, pct, res))
    shutil.rmtree(W, ignore_errors=True)
    print('VERDICT %s | ordinary %.2f %% | largest saving %.2f points | %s' % ('OK' if ok and not problems else 'FAIL', full_pct, best, '; '.join(problems) or ('deterministic' if deterministic else 'random UGens')))
if __name__ == '__main__':
    main()
