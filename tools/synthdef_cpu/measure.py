#!/usr/bin/env python3
"""How much CPU does each SynthDef cost? Offline (NRT) renders, timed.

    measure.py                                  # the plan beside this file (preset 79), every SynthDef
    measure.py --only RichReverb13 SuperSaw13   # only these entries of the plan (after optimizing them)
    measure.py --defs LPF2 Echo8                # any installed SynthDefs, default controls, generic drive
    measure.py --only RichReverb13 --defs-dir /path/CompiledSynthdefs   # a fresh build, not installed yet
    measure.py --only Comb13 --compare before.json                     # before / after columns
    measure.py --together --compare results.json                       # the whole server in one render, against the sum

For each entry: scsynth -N renders `--seconds` of audio with one synth of the
SynthDef (K copies when one is too cheap to time; the result is divided by K)
and again without it; everything else in the two scores is the same (helper
sources, the SynthDef loaded, the output tap). The cost is

    (cpu time with - cpu time without) / K / seconds * 100   = % of one core

with the process CPU time (user + system, from wait4) and the minimum of
`--reps` runs of each. CPU time, not wall time: other programs on the machine
slow the wall clock, not the work done.

The server runs as the app runs it (44100 Hz, block 64, same memory and bus
sizes, the app's own scsynth and plugins; of the Extensions only the folders
the SynthDef needs, found by asking scsynth: loading them all takes 3 s per
start, --all-plugins does it anyway). Nothing is compiled except the
helper sources (bundled sclang, once per work folder), nothing in the app's data
is written and no running server is contacted.

A plan (JSON, see melodic_mutations_79.json) lists the synths of one preset on
one server:
    def      SynthDef name with its channel count
    count    instances on the server (the total is cost * count)
    node     the node's JSON in the data folder ("M7/SC_Panner*_1.json", with the
             plan's "paths" short names): controls are set from it (key lower-cased,
             a single value fills every channel, a vector is sent as it is)
    set      controls set by hand after that (a number, a list, or a generator:
             {"ramp": [a, b]}, {"sine": [lo, hi, waves]}, {"json": [file, key]})
    in       what feeds the inputs: "src" (16 channels of noise + sine + impulses,
             default), "src2" (the same on 2 channels, the rest silent), "trig"
             (impulses), "gate" (pulses), "mod" (smooth random 0..1)
    cables   controls fed by an audio cable in the preset: {"cutp": {"kind":
             "step", "lo": 60, "hi": 120, "rate": 2}} sets cutp_sel and maps
             cutp_ar to a bus with that signal (kinds: mod, step, gate, trig)
    pulse    control-rate gates switched on and off: {"gate": {"rate": 4, "width": 0.3}}
    move     vectors re-sent while playing, as Oceanode does with a moving
             vector: {"amparray": {"rate": 30, "depth": 0.5}}
    partconv a PartConv spectrum made from a generated impulse response:
             {"control": "specbuf", "seconds": 4.6, "fft": 2048}
    kr_fill  control buses filled before the start: [[bus, count, value]]

The render's file has two channels: the sum of the SynthDef's first 16 output
channels, and the sum of 64 control buses from 100 (meters, analyzers). Their
levels are printed: a silent or NaN render is not a measurement of the sound.

Needs numpy (python3.14 here).
"""
import argparse, json, math, os, pathlib, re, struct, subprocess, sys, tempfile, threading, time
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DATA = ROOT.parents[1] / 'apps/Playmodes/OceanAudio/bin/data'
SR, BLOCK = 44100, 64
SRC, TRIG, GATE, MOD, SRC2, CABLES, OUT, KR = 1024, 1056, 1088, 1120, 1152, 1200, 2048, 100   # buses, all private
SOURCES = {'src': ('CpuSrc', SRC), 'src2': ('CpuSrc2', SRC2), 'trig': ('CpuTrig', TRIG), 'gate': ('CpuGate', GATE), 'mod': ('CpuMod', MOD)}
CABLE_DEFS = {'mod': 'CpuMod', 'step': 'CpuStep', 'gate': 'CpuGate', 'trig': 'CpuTrig'}
SERVER = ['-o', '2', '-i', '0', '-z', str(BLOCK), '-d', '131072', '-m', '2097152', '-w', '16384', '-n', '32768', '-a', '32768',
          '-c', '32768', '-b', '1024', '-r', '1024', '-D', '0']   # the app's sizes
INPUT = re.compile(r'^(in|ina|inb|in\d+|input)$')
GENERIC_GATE = re.compile(r'^(gate|trigger|trig)$')
HELPERS = r'''
SynthDef(\CpuSeed, { RandSeed.ir(1, 4711) }).writeDefFile("%(d)s");
SynthDef(\CpuSrc, { Out.ar(\out.kr(0), Array.fill(16, {|i| WhiteNoise.ar(0.2) + SinOsc.ar(110 * (i + 1), 0, 0.2) + Impulse.ar(3 + i) })) }).writeDefFile("%(d)s");
SynthDef(\CpuSrc2, { Out.ar(\out.kr(0), Array.fill(2, {|i| WhiteNoise.ar(0.2) + SinOsc.ar(110 * (i + 1), 0, 0.2) + Impulse.ar(3 + i) })) }).writeDefFile("%(d)s");
SynthDef(\CpuMod, { Out.ar(\out.kr(0), Array.fill(16, { LFDNoise1.ar(\rate.kr(4)).range(\lo.kr(0), \hi.kr(1)) })) }).writeDefFile("%(d)s");
SynthDef(\CpuStep, { Out.ar(\out.kr(0), Array.fill(16, {|i| TRand.ar(\lo.kr(0), \hi.kr(1), Impulse.ar(\rate.kr(4), i / 16)) })) }).writeDefFile("%(d)s");
SynthDef(\CpuGate, { Out.ar(\out.kr(0), Array.fill(16, {|i| LFPulse.ar(\rate.kr(4), i / 16, 0.3) })) }).writeDefFile("%(d)s");
SynthDef(\CpuTrig, { Out.ar(\out.kr(0), Array.fill(16, {|i| Impulse.ar(\rate.kr(4), i / 16) })) }).writeDefFile("%(d)s");
SynthDef(\CpuTap, { Out.ar(0, [Mix(In.ar(\in.kr(0), 16)), K2A.ar(Mix(In.kr(\kr.kr(0), 64)))]) }).writeDefFile("%(d)s");
"CPU_HELPERS_DONE".postln; 0.exit;
'''
HELPER_NAMES = ['CpuSeed', 'CpuSrc', 'CpuSrc2', 'CpuMod', 'CpuStep', 'CpuGate', 'CpuTrig', 'CpuTap']


# ── SynthDef files, OSC ────────────────────────────────────────────────────────
class Reader:
    def __init__(self, b): self.b, self.p = b, 0
    def i8(self): v = self.b[self.p]; self.p += 1; return v
    def i16(self): v = struct.unpack_from('>h', self.b, self.p)[0]; self.p += 2; return v
    def i32(self): v = struct.unpack_from('>i', self.b, self.p)[0]; self.p += 4; return v
    def f32(self): v = struct.unpack_from('>f', self.b, self.p)[0]; self.p += 4; return v
    def pstr(self): n = self.i8(); v = self.b[self.p:self.p + n].decode('latin1'); self.p += n; return v


def read_def(path):
    """(name, {control: [defaults]}, number of UGens) of the first SynthDef in the file."""
    r = Reader(path.read_bytes())
    if r.b[:4] != b'SCgf': raise ValueError(f'{path}: not a SynthDef file')
    r.p = 4; version = r.i32(); r.i16()
    count = r.i32 if version >= 2 else r.i16
    name = r.pstr()
    constants = count(); r.p += 4 * constants
    values = [r.f32() for _ in range(count())]
    names = sorted(((r.pstr(), count()) for _ in range(count())), key=lambda x: x[1])
    controls = {n: values[i:(names[k + 1][1] if k + 1 < len(names) else len(values))] for k, (n, i) in enumerate(names)}
    return name, controls, count()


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


def helper_defs(folder):
    """The Cpu* sources and the tap, built once per work folder with the bundled sclang."""
    paths = [folder / f'{n}.scsyndef' for n in HELPER_NAMES]
    if all(p.exists() for p in paths): return paths
    folder.mkdir(parents=True, exist_ok=True)
    sclang = next((p for p in (ROOT / 'sclang/osx/sclang', DATA / 'Supercollider/Sclang/osx/sclang') if p.exists()), None)
    if sclang is None: sys.exit('no bundled sclang found for the helper SynthDefs')
    (folder / 'helpers.scd').write_text(HELPERS % dict(d=folder))
    (folder / 'conf.yaml').write_text('includePaths:\n    - %s\nexcludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n'
                                      % (sclang.parent.parent / 'SCClassLibrary'))
    home = folder / 'home'; home.mkdir(exist_ok=True)
    # (clean HOME and no stdin: otherwise sclang reads the user's setup and waits)
    log = subprocess.run([str(sclang), '-l', str(folder / 'conf.yaml'), str(folder / 'helpers.scd')], capture_output=True, text=True,
                         timeout=300, stdin=subprocess.DEVNULL, env={'HOME': str(home), 'PATH': '/usr/bin:/bin'}).stdout
    if 'CPU_HELPERS_DONE' not in log or not all(p.exists() for p in paths): sys.exit('sclang could not build the helpers:\n' + log[-2000:])
    return paths


def write_ir(path, seconds, seed=7):
    """A decaying sparse-noise impulse response (what Velvet Reverb makes), mono float WAV."""
    frames = int(seconds * SR) + 512
    rng = np.random.default_rng(seed)
    ir = (rng.random(frames) < 0.05) * rng.choice([-1.0, 1.0], frames) * np.exp(-6.9 * np.arange(frames) / frames) * 0.05
    data = ir.astype('<f4').tobytes()
    header = b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 3, 1, SR, SR * 4, 4, 32) + b'data' + struct.pack('<I', len(data))
    path.write_bytes(header + data)
    return frames


# ── One entry -> the values, the scores ────────────────────────────────────────
def floats(value):
    if isinstance(value, bool): return [float(value)]
    if isinstance(value, (int, float)): return [float(value)]
    if isinstance(value, str):
        try: return [float(value)]
        except ValueError: return None
    if isinstance(value, list) and value and all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in value):
        return [float(x) for x in value]
    return None


def generated(spec, size, data, plan):
    if 'ramp' in spec: return list(np.linspace(spec['ramp'][0], spec['ramp'][1], size))
    if 'sine' in spec:
        lo, hi, waves = spec['sine']
        return list(lo + (hi - lo) * (0.5 + 0.5 * np.sin(2 * np.pi * waves * np.arange(size) / size)))
    if 'json' in spec:
        file, key = spec['json']
        return floats(json.loads((data / resolve(plan, file)).read_text())[key])
    raise ValueError(f'unknown generator {spec}')


def resolve(plan, path):
    """ "M7/SC_Panner*_1.json" -> the plan's "paths" short name, then the data folder."""
    head, _, rest = path.partition('/')
    return (plan.get('paths', {}).get(head, head) + '/' + rest) if rest else path


def control_values(entry, plan, controls, data, generic):
    """{control: [values]} for the synth under test, and the notes of what was skipped."""
    values = {}
    if entry.get('node'):
        node = json.loads((data / resolve(plan, entry['node'])).read_text())
        for key, value in node.items():
            name = key.lower().replace(' ', '_')
            if name not in controls or name == 'out' or INPUT.match(name): continue
            v = floats(value)
            if v is not None: values[name] = v
    if generic:   # no plan: open what is closed by default, so the SynthDef sounds
        for name in ('levels', 'level', 'amp'):
            if name in controls and max(controls[name]) == 0: values[name] = [1.0]
    for name, value in entry.get('set', {}).items():
        if name not in controls: raise ValueError(f"{entry['def']}: no control '{name}' (it has: {', '.join(controls)})")
        values[name] = generated(value, len(controls[name]), data, plan) if isinstance(value, dict) else floats(value)
    for name in list(values):
        size = len(controls[name])
        v = values[name]
        values[name] = (v * size if len(v) == 1 else v)[:size]
    return values


def make_scores(jobs, plan, data, helpers, seconds, work):
    """(score without the synths under test, score with them). jobs: [(entry, SynthDef file, copies)];
    one job measures a SynthDef, all of a plan's jobs together measure the whole server."""
    start = [message('/d_recv', p.read_bytes()) for p in helpers]
    prepare, cables, synth, events = [], [], [], []   # events: (time, message), only for the synths under test
    common = [message('/s_new', 'CpuSeed', 900, 0, 0)]
    loaded, used = set(), set()
    next_id, buffer = 2000, 10
    rng = np.random.default_rng(1)
    for entry, defpath, copies in jobs:
        name, controls, _ = read_def(defpath)
        if defpath not in loaded: loaded.add(defpath); start.append(message('/d_recv', defpath.read_bytes()))
        generic = not entry.get('node') and not entry.get('set')
        values = control_values(entry, plan, controls, data, generic)
        ids = list(range(next_id, next_id + copies)); next_id += copies
        source = entry.get('in', 'src')
        args = ['out', OUT]
        for c in controls:
            if INPUT.match(c): args += [c, SOURCES[source][1] if isinstance(source, str) else int(source)]
        if isinstance(source, str) and any(INPUT.match(c) for c in controls): used.add(source)
        if entry.get('partconv'):
            pc = entry['partconv']
            ir = work / f'ir{buffer}.wav'
            frames = write_ir(ir, pc['seconds'])
            fft = pc.get('fft', 2048)
            start += [message('/b_allocRead', buffer, str(ir), 0, 0), message('/b_alloc', buffer + 1, math.ceil(frames / (fft // 2)) * fft, 1)]
            prepare.append(message('/b_gen', buffer + 1, 'PreparePartConv', buffer, fft))
            args += [pc['control'], buffer + 1]
            buffer += 2
        for b, n, v in entry.get('kr_fill', []): common.append(message('/c_fill', int(b), int(n), float(v)))
        cable_sets = []
        for param, c in entry.get('cables', {}).items():
            if param + '_ar' not in controls: raise ValueError(f"{entry['def']}: no audio input '{param}_ar'")
            bus = CABLES + 16 * len(cables)
            cables.append(message('/s_new', CABLE_DEFS[c['kind']], 1000 + len(cables), 1, 0, 'out', bus, 'lo', float(c.get('lo', 0)),
                                  'hi', float(c.get('hi', 1)), 'rate', float(c.get('rate', 4))))
            cable_sets.append((param, bus))
        for nid in ids:
            synth.append(message('/s_new', name, nid, 1, 0, *args))
            for c, v in values.items(): synth.append(message('/n_setn', nid, c, len(v), *v))
            for param, bus in cable_sets:   # as scSynthdef does for an audio cable
                synth += [message('/n_set', nid, param + '_sel', 1),
                          message('/n_mapan', nid, param + '_ar', bus, min(16, len(controls[param + '_ar'])))]
        pulses = dict(entry.get('pulse', {}))
        if generic:
            for c in controls:
                if GENERIC_GATE.match(c): pulses[c] = {'rate': 4, 'width': 0.3}
        for param, p in pulses.items():
            size, period = len(controls[param]), 1.0 / p.get('rate', 4)
            t = 0.1
            while t < seconds - period:
                for nid in ids:
                    events.append((t, message('/n_setn', nid, param, size, *([1.0] * size))))
                    events.append((t + period * p.get('width', 0.3), message('/n_setn', nid, param, size, *([0.0] * size))))
                t += period
        for param, m in entry.get('move', {}).items():
            base = np.array(values.get(param, controls[param]))
            period, depth = 1.0 / m.get('rate', 30), m.get('depth', 0.5)
            t = 0.1
            while t < seconds - period:
                v = [float(x) for x in base * (1 + depth * (rng.random(len(base)) - 0.5))]
                for nid in ids: events.append((t, message('/n_setn', nid, param, len(v), *v)))
                t += period
    for i, s in enumerate(sorted(used)): common.append(message('/s_new', SOURCES[s][0], 901 + i, 1, 0, 'out', SOURCES[s][1]))
    common += cables
    tap = [message('/s_new', 'CpuTap', 1999, 1, 0, 'in', OUT, 'kr', KR)]

    def score(with_synths):
        s = bundle(0, start)
        if prepare: s += bundle(0.02, prepare)
        s += bundle(0.05, common + (synth if with_synths else []) + tap)
        if with_synths:
            times = {}
            for t, m in events: times.setdefault(round(t * SR / BLOCK) * BLOCK / SR, []).append(m)
            for t in sorted(times): s += bundle(t, times[t])
        # (free everything before the end: scsynth 3.14 unloads its plugins before the
        # nodes still alive, and then ends the render with a segmentation fault)
        return s + bundle(seconds, [message('/g_freeAll', 0)]) + bundle(seconds + 0.01, [message('/c_set', 0, 0.0)])
    return score(False), score(True)


# ── Running scsynth ────────────────────────────────────────────────────────────
def render(scsynth, plugins, score, wav, log, timeout=900):
    """(cpu seconds, wall seconds, exit code) of one offline render."""
    wav.unlink(missing_ok=True)
    command = [str(scsynth), '-N', str(score), '_', str(wav), str(SR), 'WAV', 'float'] + SERVER + ['-U', plugins]
    with open(log, 'wb') as out:
        began = time.perf_counter()
        p = subprocess.Popen(command, stdout=out, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        timer = threading.Timer(timeout, p.kill); timer.start()   # only ever our own process
        _, status, usage = os.wait4(p.pid, 0)
        timer.cancel()
        wall = time.perf_counter() - began
    p.returncode = os.waitstatus_to_exitcode(status)
    return usage.ru_utime + usage.ru_stime, wall, p.returncode


def plugin_path(defpath, sc, work, everything=False):
    """The plugin folders this SynthDef needs: scsynth's own, plus the Extensions folders
    that hold its other UGens. Loading all of Extensions costs about 3 s of CPU per start,
    which would be the largest and noisiest part of every render; the UGens' code is the same."""
    core, extensions = sc / 'Scsynth/bin/plugins', sc / 'Extensions'
    if everything: return f'{core}:{extensions}'
    cache_file = work / 'ugen_folders.json'
    cache = json.loads(cache_file.read_text()) if cache_file.exists() else {}
    score, wav = work / 'probe.osc', work / 'probe.wav'
    score.write_bytes(bundle(0, [message('/d_recv', defpath.read_bytes())]) + bundle(0.01, [message('/c_set', 0, 0.0)]))

    def missing(folders):
        log = subprocess.run([str(sc / 'Scsynth/bin/scsynth'), '-N', str(score), '_', str(wav), str(SR), 'WAV', 'float'] + SERVER
                             + ['-U', ':'.join(str(f) for f in folders)], capture_output=True, text=True, errors='replace',
                             stdin=subprocess.DEVNULL, timeout=120).stdout
        m = re.search(r"UGen '([^']+)' not installed", log)
        return m.group(1) if m else None

    chosen = [core]
    for _ in range(12):
        ugen = missing(chosen)
        if ugen is None: return ':'.join(str(f) for f in chosen)
        folder = cache.get(ugen)
        if folder is None:
            folder = next((str(f) for f in sorted(extensions.iterdir()) if f.is_dir() and f not in chosen and missing(chosen + [f]) != ugen), None)
            if folder is None: break
            cache[ugen] = folder; cache_file.write_text(json.dumps(cache, indent=1))
        if pathlib.Path(folder) in chosen: break
        chosen.append(pathlib.Path(folder))
    return f'{core}:{extensions}'   # could not work it out: everything, as the app has it


def listen(wav, seconds):
    """What the render holds: frames, levels of the audio and control taps, bad samples."""
    if not wav.exists(): return dict(frames=0, whole=False)
    raw = wav.read_bytes()
    at = raw.find(b'data')
    x = np.frombuffer(raw, dtype='<f4', offset=at + 8, count=(len(raw) - at - 8) // 4)
    x = x[:len(x) // 2 * 2].reshape(-1, 2)
    bad = int((~np.isfinite(x)).sum())
    y = np.nan_to_num(x[SR // 2:].astype(np.float64), nan=0, posinf=0, neginf=0)
    rms = np.sqrt(np.mean(y ** 2, axis=0)) if len(y) else np.zeros(2)
    return dict(frames=len(x), whole=len(x) >= int(seconds * SR) - BLOCK, audio_rms=float(rms[0]), kr_rms=float(rms[1]),
                audio_peak=float(np.abs(y[:, 0]).max()) if len(y) else 0.0, bad_samples=bad)


def find_def(name, folders):
    for folder in folders:
        hit = next(iter(sorted(folder.rglob(name + '.scsyndef'))), None)
        if hit: return hit
    return None


def measure(entry, plan, o, helpers, folders, scsynth, sc, work):
    label = entry['def'] + (f" ({entry['label']})" if entry.get('label') else '')
    defpath = find_def(entry['def'], folders)
    if defpath is None: return dict(label=label, error='no .scsyndef found', **{'def': entry['def']})
    _, _, ugens = read_def(defpath)
    plugins = plugin_path(defpath, sc, work, o.all_plugins)
    files = dict(base=(work / 'base.osc', work / 'base.wav', work / 'base.log'), test=(work / 'test.osc', work / 'test.wav', work / 'test.log'))
    times = dict(base=[], test=[]); walls = dict(base=[], test=[]); codes = []

    def run_pair(copies):
        base, test = make_scores([(entry, defpath, copies)], plan, o.data, helpers, o.seconds, work)
        files['base'][0].write_bytes(base); files['test'][0].write_bytes(test)
        for kind in ('base', 'test'):
            cpu, wall, code = render(scsynth, plugins, *files[kind])
            times[kind].append(cpu); walls[kind].append(wall); codes.append(code)

    copies = 1
    run_pair(1)   # a first look: is one synth enough to time?
    first = times['test'][0] - times['base'][0]
    wanted = 1.0 * o.seconds / 60
    if first < wanted and not entry.get('single'):
        copies = int(min(o.max_copies, max(2, math.ceil(wanted / max(first, wanted / o.max_copies)))))
        times = dict(base=[], test=[]); walls = dict(base=[], test=[])
        for _ in range(o.reps): run_pair(copies)
    else:
        for _ in range(o.reps - 1): run_pair(1)
    heard = listen(files['test'][1], o.seconds)
    text = files['test'][2].read_text(errors='replace')
    problems = sorted({l.strip()[:160] for l in text.splitlines() if re.search(r'FAILURE|ERROR|exception|not found|ailed', l)})[:6]
    cost = (min(times['test']) - min(times['base'])) / copies / o.seconds * 100
    spread = (sorted(times['test'])[len(times['test']) // 2] - min(times['test'])) / copies / o.seconds * 100
    return dict({'def': entry['def']}, label=label, count=entry.get('count', 1), copies=copies, ugens=ugens, percent=cost,
                total=cost * entry.get('count', 1), median_minus_min=spread, cpu_base=times['base'], cpu_test=times['test'],
                wall_base=walls['base'], wall_test=walls['test'], exit_codes=codes, problems=problems,
                note=entry.get('note', ''), file=str(defpath), plugins=[pathlib.Path(f).name for f in plugins.split(':')[1:]], **heard)


def together(entries, plan, o, helpers, folders, scsynth, sc, work):
    """Every synth of the plan in one server at once: does the sum of the parts hold?"""
    jobs = []
    for e in entries:
        if e.get('variant'): continue
        defpath = find_def(e['def'], folders)
        if defpath is None: sys.exit(f"{e['def']}: no .scsyndef found")
        jobs.append((e, defpath, e.get('count', 1)))
    plugins = set()
    for _, defpath, _ in jobs: plugins.update(plugin_path(defpath, sc, work, o.all_plugins).split(':'))
    core = str(sc / 'Scsynth/bin/plugins')
    plugins = ':'.join([core] + sorted(plugins - {core}))
    base, test = make_scores(jobs, plan, o.data, helpers, o.seconds, work)
    files = dict(base=(work / 'all_base.osc', work / 'all_base.wav', work / 'all_base.log'), test=(work / 'all_test.osc', work / 'all_test.wav', work / 'all_test.log'))
    files['base'][0].write_bytes(base); files['test'][0].write_bytes(test)
    times = dict(base=[], test=[]); codes = []
    for _ in range(o.reps):
        for kind in ('base', 'test'):
            cpu, _, code = render(scsynth, plugins, *files[kind])
            times[kind].append(cpu); codes.append(code)
    heard = listen(files['test'][1], o.seconds)
    percent = (min(times['test']) - min(times['base'])) / o.seconds * 100
    return dict(synths=sum(j[2] for j in jobs), percent=percent, cpu_base=times['base'], cpu_test=times['test'], exit_codes=codes, **heard)


def table(results, previous=None):
    rows = {}
    for r in results:
        if 'error' in r: continue
        if r.get('variant'): continue
        row = rows.setdefault(r['def'], dict(count=0, total=0.0, ugens=r['ugens']))
        row['count'] += r['count']; row['total'] += r['total']
    order = sorted(rows.items(), key=lambda kv: -kv[1]['total'])
    before = {}
    for r in previous or []:
        if 'error' not in r and not r.get('variant'): before[r['def']] = before.get(r['def'], 0) + r['total']
    print(f"\n{'SynthDef':28}{'inst':>5}{'% core each':>13}{'total %':>10}{'UGens':>8}" + (f"{'before':>10}" if previous else ''))
    for name, row in order:
        line = f"{name:28}{row['count']:>5}{row['total'] / row['count']:>13.3f}{row['total']:>10.2f}{row['ugens']:>8}"
        if previous: line += f"{before[name]:>10.2f}" if name in before else f"{'-':>10}"
        print(line)
    print(f"{'sum':28}{sum(r['count'] for r in rows.values()):>5}{'':>13}{sum(r['total'] for r in rows.values()):>10.2f}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0], epilog='See the top of this file.')
    ap.add_argument('--plan', type=pathlib.Path, default=HERE / 'melodic_mutations_79.json')
    ap.add_argument('--data', type=pathlib.Path, default=DATA, help="the app's bin/data")
    ap.add_argument('--only', nargs='+', help='entries of the plan with these SynthDef names')
    ap.add_argument('--defs', nargs='+', help='no plan: these SynthDefs, default controls')
    ap.add_argument('--defs-dir', type=pathlib.Path, action='append', default=[], help='look here for <name>.scsyndef before the installed ones')
    ap.add_argument('--seconds', type=float, default=60)
    ap.add_argument('--reps', type=int, default=3)
    ap.add_argument('--max-copies', type=int, default=64)
    ap.add_argument('--together', action='store_true', help="one render with every synth of the plan at once (each 'count' times)")
    ap.add_argument('--all-plugins', action='store_true', help='load every Extensions folder, as the app does (3 s more per render)')
    ap.add_argument('--work', type=pathlib.Path, default=pathlib.Path(tempfile.gettempdir()) / 'synthdef_cpu_work')
    ap.add_argument('--json', type=pathlib.Path, help='results file (default: <work>/results.json), rewritten after every entry')
    ap.add_argument('--compare', type=pathlib.Path, help='an earlier results file: adds a "before" column')
    o = ap.parse_args()
    o.data = o.data.resolve(); o.work = o.work.resolve(); o.work.mkdir(parents=True, exist_ok=True)
    sc = o.data / 'Supercollider'
    scsynth = sc / 'Scsynth/bin/scsynth'
    folders = [p.resolve() for p in o.defs_dir] + [sc / 'Synthdefs']
    helpers = helper_defs(o.work / 'helpers')
    if o.defs:
        plan = {}; entries = [{'def': n} for n in o.defs]
    else:
        plan = json.loads(o.plan.read_text())
        entries = [e for e in plan['synths'] if not o.only or e['def'] in o.only]
        missing = set(o.only or []) - {e['def'] for e in entries}
        if missing: sys.exit(f"not in {o.plan.name}: {', '.join(sorted(missing))} (use --defs for SynthDefs outside the plan)")
    out = o.json or o.work / 'results.json'
    if o.together:
        r = together(entries, plan, o, helpers, folders, scsynth, sc, o.work)
        print(f"all {r['synths']} synths in one server: {r['percent']:.2f} % of one core"
              f"  (cpu with {min(r['cpu_test']):.2f} s, without {min(r['cpu_base']):.2f} s, exit codes {sorted(set(r['exit_codes']))}, "
              f"{r['bad_samples']} NaN/inf samples, file {'whole' if r['whole'] else 'NOT whole'})")
        if o.compare:
            parts = sum(x['total'] for x in json.loads(o.compare.read_text())['results'] if 'error' not in x and not x.get('variant'))
            print(f"sum of the parts in {o.compare.name}: {parts:.2f} %")
        out.with_name(out.stem + '_together.json').write_text(json.dumps(r, indent=1))
        return
    results = []
    for i, entry in enumerate(entries):
        try: r = measure(entry, plan, o, helpers, folders, scsynth, sc, o.work)
        except (ValueError, KeyError, FileNotFoundError) as e:   # a wrong entry: say so, go on with the rest
            r = {'def': entry['def'], 'label': entry['def'], 'error': f'{type(e).__name__}: {e}'}
        r['variant'] = bool(entry.get('variant'))
        results.append(r)
        out.write_text(json.dumps(dict(seconds=o.seconds, reps=o.reps, results=results), indent=1))
        if 'error' in r: print(f"[{i + 1}/{len(entries)}] {r['label']}: {r['error']}", flush=True); continue
        flags = []
        if not r['whole']: flags.append(f"file not whole ({r['frames']} frames)")
        if r['bad_samples']: flags.append(f"{r['bad_samples']} NaN/inf samples")
        if any(c != 0 for c in r['exit_codes']): flags.append(f"exit codes {sorted(set(r['exit_codes']))}")
        if r['audio_rms'] < 1e-6 and r['kr_rms'] < 1e-6: flags.append('SILENT')
        if r['problems']: flags.append('log: ' + ' | '.join(r['problems'][:2]))
        print(f"[{i + 1}/{len(entries)}] {r['label']:44} {r['percent']:8.3f} % x{r['count']}  (K={r['copies']}, +{r['median_minus_min']:.3f} median, "
              f"audio rms {r['audio_rms']:.4f}, kr {r['kr_rms']:.4f}) {'; '.join(flags)}", flush=True)
    table(results, json.loads(o.compare.read_text())['results'] if o.compare else None)
    print(f"\nresults: {out}")


if __name__ == '__main__': main()
