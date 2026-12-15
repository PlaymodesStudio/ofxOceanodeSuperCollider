#!/usr/bin/env python3
"""Do the installed SynthDefs sound the same on two scsynth versions?

    run.py <app>/bin/data <Scsynth folder A> <Scsynth folder B> [--out DIR] [--only REGEX] [--jobs N] [--all-builds]

Renders one build of every installed SynthDef (the lowest channel count of each
family, unless --all-builds) offline with both servers, from the same
.scsyndef file, the same score and the same Extensions, and compares the
samples. Nothing is compiled and nothing in the app is changed.

The score: a seeded noise + sine + impulse source on the SynthDef's `in`, four
buffers of sines, gate-like controls switched on and off twice, and at 1 s every
other control moved off its default. 3 s, 8 audio outputs then control buses 0..7.

Each SynthDef is also rendered twice with server A: one that differs from
itself (unseeded noise, the clock) cannot be judged and is listed as "unstable".

Results go to DIR/report.json and a summary is printed:
    same      every sample equal
    start     differs only within the first 64 samples after a start or a gate
    shift     B is A moved by one sample
    rounding  the difference is more than 100 dB below the signal
    small     the difference is 60 to 100 dB below the signal
    differs   anything else (with the peak and RMS of the difference)
    unstable  A differs from A
    failed    a server wrote no file

Limits: the Boxes' own note logic runs in the app, not here; a SynthDef that is
silent with this score shows nothing. Needs numpy.
"""
import argparse, json, os, pathlib, re, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np

SR, DUR, NOUT, NKR = 48000, 3.0, 8, 8
GATE = re.compile(r'gate|trig|^t_|play|reset|bang|hit|strike|noteon|^go$', re.I)
INPUT = re.compile(r'^(in|in1|in2|input|inbus|sidechain|carrier|modulator)$', re.I)
SKIP = re.compile(r'bus|buf|^out|^voice|^in$', re.I)
GATE_TIMES = [(0.3, 1.0), (0.8, 0.0), (1.3, 1.0), (2.0, 0.0)]


class Reader:
    def __init__(self, b): self.b, self.p = b, 0
    def i8(self): v = self.b[self.p]; self.p += 1; return v
    def i16(self): v = struct.unpack_from('>h', self.b, self.p)[0]; self.p += 2; return v
    def i32(self): v = struct.unpack_from('>i', self.b, self.p)[0]; self.p += 4; return v
    def f32(self): v = struct.unpack_from('>f', self.b, self.p)[0]; self.p += 4; return v
    def pstr(self): n = self.i8(); v = self.b[self.p:self.p + n].decode('latin1'); self.p += n; return v


def read_def(path):
    """(name, [(control, [defaults])], {UGen class names}) of the first SynthDef in the file."""
    r = Reader(path.read_bytes())
    if r.b[:4] != b'SCgf': raise ValueError('not a SynthDef file')
    r.p = 4; version = r.i32(); r.i16()
    count = r.i32 if version >= 2 else r.i16
    if version >= 3: r.i32()
    name = r.pstr()
    constants = count(); r.p += 4 * constants
    values = [r.f32() for _ in range(count())]
    names = sorted(((r.pstr(), count()) for _ in range(count())), key=lambda x: x[1])
    controls = [(n, values[i:(names[k + 1][1] if k + 1 < len(names) else len(values))])
                for k, (n, i) in enumerate(names)]
    ugens = set()
    for _ in range(count()):
        cls = r.pstr(); r.i8(); nin = count(); nout = count(); special = r.i16()
        r.p += nin * (8 if version >= 2 else 4) + nout
        ugens.add(cls if cls not in ('BinaryOpUGen', 'UnaryOpUGen') else f'{cls}:{special}')
    return name, controls, ugens


def osc_string(s): b = s.encode() + b'\0'; return b + b'\0' * ((-len(b)) % 4)
def message(address, *args):
    tags, data = ',', b''
    for v in args:
        if isinstance(v, str): tags += 's'; data += osc_string(v)
        elif isinstance(v, bytes): tags += 'b'; data += struct.pack('>I', len(v)) + v + b'\0' * ((-len(v)) % 4)
        elif isinstance(v, int): tags += 'i'; data += struct.pack('>i', v)
        else: tags += 'f'; data += struct.pack('>f', v)
    return osc_string(address) + osc_string(tags) + data
def bundle(t, messages):
    b = b'#bundle\0' + struct.pack('>Q', round(t * 2 ** 32))
    for m in messages: b += struct.pack('>I', len(m)) + m
    return struct.pack('>I', len(b)) + b


def helper_defs(folder, sclang):
    """NTSeed, NTSrc and NTKr, built once with the bundled sclang."""
    names = ['NTSeed', 'NTSrc', 'NTKr']
    if all((folder / f'{n}.scsyndef').exists() for n in names): return [folder / f'{n}.scsyndef' for n in names]
    folder.mkdir(parents=True, exist_ok=True)
    script = folder / 'helpers.scd'
    script.write_text('''
SynthDef(\\NTSeed, { RandSeed.ir(1, 4711) }).writeDefFile("%(d)s");
SynthDef(\\NTSrc, { Out.ar(\\out.kr(100), Array.fill(16, {|i| WhiteNoise.ar(0.2) + SinOsc.ar(110 * (i + 1), 0, 0.2) + Impulse.ar(3 + i) })) }).writeDefFile("%(d)s");
SynthDef(\\NTKr, { Out.ar(%(o)d, K2A.ar(In.kr(0, %(k)d))) }).writeDefFile("%(d)s");
"NT_DONE".postln; 0.exit;''' % dict(d=folder, o=NOUT, k=NKR))
    home = folder / 'home'; home.mkdir(exist_ok=True)
    conf = folder / 'conf.yaml'
    conf.write_text('includePaths:\n    - %s\nexcludePaths: []\npostInlineWarnings: false\n' % (sclang.parent.parent / 'SCClassLibrary'))
    log = subprocess.run([str(sclang), '-l', str(conf), str(script)], env=dict(os.environ, HOME=str(home)),
                         stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120).stdout
    if 'NT_DONE' not in log: sys.exit('sclang could not build the helper SynthDefs:\n' + log[-2000:])
    return [folder / f'{n}.scsyndef' for n in names]


def make_score(defpath, helpers):
    name, controls, _ = read_def(defpath)
    start = [message('/d_recv', p.read_bytes()) for p in helpers] + [message('/d_recv', defpath.read_bytes())]
    for b in range(4):
        start.append(message('/b_alloc', b, 48000, 2))
    score = bundle(0, start)
    score += bundle(0.02, [message('/b_gen', b, 'sine1', 7, 1.0, 0.5 / (b + 1), 0.25) for b in range(4)])
    args, gates, moved = [], [], []
    for n, v in controls:
        if INPUT.match(n): args += [n, 100.0]
        elif n == 'out': args += [n, 0.0]
        elif GATE.search(n): gates.append((n, len(v)))
        elif not SKIP.search(n):
            moved.append(message('/n_setn', 1002, n, len(v), *[float(x * 0.9 + 0.05) for x in v]))
    score += bundle(0.05, [message('/s_new', 'NTSeed', 1000, 0, 0), message('/s_new', 'NTSrc', 1001, 1, 0),
                           message('/s_new', name, 1002, 1, 0, *args), message('/s_new', 'NTKr', 1003, 1, 0)])
    events = [(1.0, moved)] if moved else []
    for t, value in GATE_TIMES:
        if gates: events.append((t, [message('/n_setn', 1002, n, size, *([value] * size)) for n, size in gates]))
    for t, messages in sorted(events, key=lambda e: e[0]): score += bundle(t, messages)
    # (free everything before the end: scsynth 3.14 unloads its plugins before the
    # nodes still alive, and then ends every render with a segmentation fault)
    return score + bundle(DUR, [message('/c_set', 0, 0.0), message('/g_freeAll', 0)])


def render(scsynth_folder, extensions, score_path, wav):
    wav.unlink(missing_ok=True)
    plugins = f"{scsynth_folder / 'bin/plugins'}:{extensions}"
    command = [str(scsynth_folder / 'bin/scsynth'), '-N', str(score_path), '_', str(wav), str(SR), 'WAVE', 'float',
               '-o', str(NOUT + NKR), '-i', '2', '-a', '32768', '-c', '16384', '-w', '16384', '-m', '2097152',
               '-b', '1024', '-n', '4096', '-d', '4096', '-r', '64', '-z', '64', '-D', '0', '-U', plugins]
    try:
        log = subprocess.run(command, capture_output=True, text=True, timeout=300, errors='replace')
        text = log.stdout + log.stderr
    except subprocess.TimeoutExpired:
        return None, 'timeout'
    if not wav.exists(): return None, text[-400:]
    raw = wav.read_bytes()
    at = raw.find(b'data')
    data = np.frombuffer(raw, dtype='<f4', offset=at + 8, count=(len(raw) - at - 8) // 4)
    return data.reshape(-1, NOUT + NKR), '\n'.join(l for l in text.splitlines() if 'FAILURE' in l or 'ERROR' in l or 'exception' in l)[:400]


def compare(a, b):
    """('same' | 'start' | 'shift' | 'differs', details)"""
    n = min(len(a), len(b))
    a, b = a[:n], b[:n]
    equal = (a == b) | (np.isnan(a) & np.isnan(b))
    if len(a) == len(b) and equal.all(): return 'same', {}
    wrong = np.where(~equal.all(axis=1))[0]
    with np.errstate(invalid='ignore'):
        diff = np.nan_to_num(a.astype(np.float64) - b, nan=1.0, posinf=1.0, neginf=1.0)
        peak = float(np.abs(diff).max())
        level = float(np.sqrt(np.mean(np.nan_to_num(a.astype(np.float64), nan=0, posinf=0, neginf=0) ** 2)))
        rms = float(np.sqrt(np.mean(diff ** 2)))
    details = dict(first=int(wrong[0]), frames=int(len(wrong)), peak=peak, rms=rms, level=level)
    starts = [round(0.05 * SR / 64) * 64] + [round(t * SR / 64) * 64 for t, _ in GATE_TIMES] + [round(1.0 * SR / 64) * 64]
    if all(any(0 <= w - s < 64 + 64 for s in starts) for w in wrong): return 'start', details
    for lag in (1, -1):
        x, y = (a[lag:], b[:-lag]) if lag > 0 else (a[:lag], b[-lag:])
        if np.array_equal(x, y, equal_nan=True): details['lag'] = lag; return 'shift', details
    # rounding: the two servers were built with different compilers, and float
    # results differ in the last bits (more where a synth feeds back on itself)
    relative = rms / level if level > 0 else float('inf')
    details['relative_db'] = round(20 * np.log10(relative), 1) if 0 < relative < float('inf') else None
    if relative < 1e-5: return 'rounding', details
    if relative < 1e-3: return 'small', details
    return 'differs', details


def family(name):
    """SynthDef name without its trailing channel / size numbers, and those numbers."""
    m = re.match(r'^(.*?)((?:_?\d+)*)$', name)
    numbers = tuple(int(x) for x in re.findall(r'\d+', m.group(2)))
    return (m.group(1) or name), numbers


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('data'); ap.add_argument('a'); ap.add_argument('b')
    ap.add_argument('--out', default=None); ap.add_argument('--only', default=None)
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 4) - 2))
    ap.add_argument('--all-builds', action='store_true')
    o = ap.parse_args()
    sc = pathlib.Path(o.data).resolve() / 'Supercollider'
    A, B = pathlib.Path(o.a).resolve(), pathlib.Path(o.b).resolve()
    out = pathlib.Path(o.out or tempfile.mkdtemp(prefix='scsynth_version_test_')).resolve()
    (out / 'work').mkdir(parents=True, exist_ok=True)
    sclang = next((p for p in (sc / 'Sclang/osx/sclang', pathlib.Path(__file__).resolve().parents[2] / 'sclang/osx/sclang') if p.exists()), None)
    if sclang is None: sys.exit('no bundled sclang found')
    helpers = helper_defs(out / 'helpers', sclang)

    chosen = {}
    for path in sorted((sc / 'Synthdefs').rglob('*.scsyndef')):
        if '_retired' in str(path) or '_backup' in str(path): continue
        key = path.stem if o.all_builds else family(path.stem)[0]
        rank = family(path.stem)[1]
        if key not in chosen or rank < chosen[key][0]: chosen[key] = (rank, path)
    paths = [p for _, p in sorted(chosen.values(), key=lambda x: str(x[1]))]
    if o.only: paths = [p for p in paths if re.search(o.only, p.stem)]
    print(f'{len(paths)} SynthDefs, {o.jobs} at a time, results in {out}', flush=True)

    def one(path):
        tag = path.stem
        try:
            name, controls, ugens = read_def(path)
            score = out / 'work' / f'{tag}.osc'
            score.write_bytes(make_score(path, helpers))
        except Exception as e:
            return dict(file=str(path), name=tag, result='failed', note=f'unreadable: {e}')
        a1, la = render(A, sc / 'Extensions', score, out / 'work' / f'{tag}.a1.wav')
        a2, _ = render(A, sc / 'Extensions', score, out / 'work' / f'{tag}.a2.wav')
        b1, lb = render(B, sc / 'Extensions', score, out / 'work' / f'{tag}.b.wav')
        entry = dict(file=str(path.relative_to(sc)), name=name, ugens=sorted(ugens), logA=la, logB=lb)
        if a1 is None or a2 is None or b1 is None: entry.update(result='failed')
        else:
            stable, _ = compare(a1, a2)
            result, details = compare(a1, b1)
            entry.update(result=result if stable == 'same' or result == 'same' else 'unstable', **details,
                         silent=bool(not np.any(a1[:, :NOUT])), lengthA=len(a1), lengthB=len(b1))
        if entry['result'] in ('same', 'failed'):
            for suffix in ('a1.wav', 'a2.wav', 'b.wav'): (out / 'work' / f'{tag}.{suffix}').unlink(missing_ok=True)
        else: (out / 'work' / f'{tag}.a2.wav').unlink(missing_ok=True)
        return entry

    results = []
    with ThreadPoolExecutor(o.jobs) as pool:
        for k, entry in enumerate(pool.map(one, paths), 1):
            results.append(entry)
            if entry['result'] != 'same': print(f"  {entry['result']:8} {entry['name']}", flush=True)
            if k % 100 == 0: print(f'{k}/{len(paths)}', flush=True)
    (out / 'report.json').write_text(json.dumps(results, indent=1))
    counts = {}
    for e in results: counts[e['result']] = counts.get(e['result'], 0) + 1
    print('\n' + ', '.join(f'{k}: {v}' for k, v in sorted(counts.items())))
    print(f"silent with this score: {sum(1 for e in results if e.get('silent'))}")
    print(out / 'report.json')


if __name__ == '__main__':
    main()
