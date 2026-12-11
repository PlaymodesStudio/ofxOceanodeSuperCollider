#!/usr/bin/env python3
"""Voice Mode of a SynthDef with no gate (OceanodeVoice.mark(envelope: true)).

  python3 tools/synthdef_voices_test/envelope_voice_test.py [work folder] [--installed]

Such a SynthDef is a continuous sound (Analog). In Voice Mode the node
(scSynthdefVoices) gives it a Gate and an envelope, and sends for each note ONE
bundle:

    /c_set  <gate bus> 0
    /g_new  <note group> 1 <node group>
    /s_new  <Name>1 <id> 0 <note group>  ...values...  <inputs> <silent bus>  out <private audio bus>
    /s_new  OceanodeVoiceEnv <id> 3 <instrument>  bus <private audio bus> gate 0 attack decay sustain release
    /n_map  <envelope id> gate <gate bus>
    /s_new  OceanodeVoiceOut...  (as for any voice; velocity 1)

This test builds those messages, renders them with the app's own scsynth and
checks, for every SynthDef marked that way:

  - nothing sounds before the gate, the note rises over Attack, holds at
    Sustain, and is silent Release after the gate falls,
  - the note's group frees itself after the release, and within 100 ms when
    the voice is stolen,
  - half the gate is half the level,
  - the note comes out of the speaker asked for and of no other,
  - an envelope value sent while the note sounds is taken (a longer release).

Only the first four fail a SynthDef. The envelope's shape is printed as a
note where it cannot be read from the sound (a SynthDef that clicks, drifts
or is noise).

With --installed it also compares each 1-channel build (the one Voice Mode
plays, and the only one that has to be installed again) with the one
installed in OceanAudio: the mark must add controls and nothing else. The
UGens that are not controls must be the same, one by one, and where the
SynthDef renders the same twice, the same messages must render the same
samples. --all-counts does it for every installed channel count.

Nothing installed is touched.
"""
import sys, pathlib, re, subprocess
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/flutepro'))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import sc
APP = ROOT.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider'
sc.SCSYNTH = str(APP / 'Scsynth/bin/scsynth')
sc.PLUGINS = str(APP / 'Scsynth/bin/plugins') + ':' + str(APP / 'Extensions')
sc.SR = 44100
SR = sc.SR
args = [a for a in sys.argv[1:] if not a.startswith('--')]
installed = '--installed' in sys.argv or '--all-counts' in sys.argv
all_counts = '--all-counts' in sys.argv
only = set(args[1:])
work = pathlib.Path(args[0] if args else '/tmp/envelope-voice-test').resolve()
B = lambda t, *m: sc.bundle(t, list(m))
M = sc.message
rms = lambda x: float(np.sqrt(np.mean(np.square(x)))) if len(x) else 0.0


def parse(path):
    """A compiled SynthDef (file format 2): its control names, constants, and UGens that are not controls"""
    import struct
    b = path.read_bytes(); p = 10
    p += 1 + b[p]
    nc = struct.unpack_from('>i', b, p)[0]; constants = struct.unpack_from('>%df' % nc, b, p + 4); p += 4 + 4 * nc
    p += 4 + 4 * struct.unpack_from('>i', b, p)[0]
    names = []
    count = struct.unpack_from('>i', b, p)[0]; p += 4
    for _ in range(count):
        n = b[p]; names.append(b[p + 1:p + 1 + n].decode('latin1')); p += 1 + n + 4
    ugens = []
    count = struct.unpack_from('>i', b, p)[0]; p += 4
    for _ in range(count):
        n = b[p]; cls = b[p + 1:p + 1 + n].decode('latin1'); p += 1 + n
        rate, nin, nout, special = struct.unpack_from('>biih', b, p); p += 11 + 8 * nin + nout
        if cls not in ('Control', 'AudioControl', 'LagControl', 'TrigControl'): ugens.append((cls, rate, nin, nout, special))
    return names, sorted(constants), ugens


def controls(path): return parse(path)[0]


def compile_all(jobs):
    """jobs: (source, channels). The builds go to work/exact/<Name>/, VoiceOut to work/CompiledSynthdefs/VoiceOut"""
    (work / 'home').mkdir(parents=True, exist_ok=True)
    out = work / 'exact'
    lines = [f'"{ROOT}/synthdefs/Oceanode/mainDefinitions.scd".load;', f'd = "{out}";', 'File.mkdir(d);']
    for src, n in jobs: lines += [f'~useExactSynthCreator.({n});', f'"{src}".load;']
    vo = work / 'voiceOut.scd'; vo.write_text((ROOT / 'synthdefs/Defaults/VoiceOut/voiceOut.scd').read_text().replace('(1..128)', '[1, 4]'))
    lines += [f'"{vo}".load;', '"COMPILED_OK".postln;', '0.exit;']
    (work / 'run.scd').write_text('\n'.join(lines) + '\n')
    own = [f.parent for f in sorted((ROOT / 'ugens').rglob('*.sc')) if not list((ROOT / 'sclang/Extensions/user').rglob(f.name))]
    paths = [ROOT / 'sclang/SCClassLibrary', ROOT / 'synthdefs/Oceanode', ROOT / 'sclang/Extensions/user'] + own
    (work / 'config.yaml').write_text('\n'.join(['includePaths:'] + [f'    - {p}' for p in paths] + ['excludePaths: []', 'postInlineWarnings: false', 'excludeDefaultPaths: true']) + '\n')
    r = subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(work / 'config.yaml'), str(work / 'run.scd')], capture_output=True, text=True,
                       timeout=1800, stdin=subprocess.DEVNULL, env={'HOME': str(work / 'home'), 'PATH': '/usr/bin:/bin'})
    if 'COMPILED_OK' not in r.stdout: raise RuntimeError(r.stdout[-3000:])
    return out, work / 'CompiledSynthdefs/VoiceOut'


def render(score, end, channels=4, name='t'):
    x, _, _ = sc.render(score + B(end, M('/c_set', 0, 0.0)), work / (name + '.wav'), channels)
    return np.array(x).reshape(-1, channels), sc.LAST


def gone(log, node): return f'Node {node} not found' in log


SILENT = 60   # an audio bus nothing writes to, as serverManager's


# Settings a SynthDef needs to sound at all
SETTINGS = {}
BUFFERS = {}   # SynthDef -> its buffer controls (each gets the test's sample)


def start(defname, ctl, t, base, slot, level=1.0, pan=0.25, values=None, env=(0.1, 0.1, 0.5, 0.3), out='OceanodeVoiceOutAz4'):
    values = dict(values or {})
    for k, v in SETTINGS.get(defname, {}).items(): values.setdefault(k, v)
    for k in BUFFERS.get(defname, []): values.setdefault(k, 10.0)
    for k in ('levels', 'amp', 'level'):
        if k in ctl: values.setdefault(k, 1.0)
    audio, gatebus, group, inst, envelope, vout = 64 + slot, 100 + slot, base, base + 1, base + 2, base + 3
    inst_args = [x for k, v in values.items() for x in (k, float(v))]
    if 'in' in ctl: inst_args += ['in', SILENT]
    inst_args += ['out', audio]
    a, d, s, r = env
    return B(t, M('/c_set', gatebus, 0.0), M('/g_new', group, 1, 0), M('/s_new', defname, inst, 0, group, *inst_args),
             M('/s_new', 'OceanodeVoiceEnv', envelope, 3, inst, 'bus', audio, 'gate', 0.0, 'attack', float(a), 'decay', float(d), 'sustain', float(s), 'release', float(r)),
             M('/n_map', envelope, 'gate', gatebus),
             M('/s_new', out, vout, 1, group, 'in', audio, 'voiceout', 0, 'gatebus', gatebus, 'gate', float(level), 'velocity', 1.0,
               'floor', 0.001, 'rest', 0.0, 'pan', float(pan), 'width', 2.0, 'chan', 0.0))


def let_go(t, base): return B(t, M('/n_set', base + 3, 'gate', 0.0))
def steal(t, base): return B(t, M('/n_set', base + 3, 'gate', -1.0))


sources = sorted(p for p in (ROOT / 'synthdefs/Source').rglob('*.scd') if re.search(r'OceanodeVoice\.mark\([^)]*envelope:\s*true', p.read_text()))
names = {}
for p in sources:
    for name in re.findall(r'~synthCreator\.value\("([^"]+)"', p.read_text()):
        if not only or name in only: names[name] = p
used = sorted(set(names.values()))
jobs = [(src, 1) for src in used]


def installed_folder(name, src):
    # (by its category, which is not always the source's folder)
    found = [f.parent for f in (APP / 'Synthdefs').rglob(f'{name}/{name}.txarcmeta')]
    return found[0] if len(found) == 1 else APP / 'Synthdefs' / src.parent.relative_to(ROOT / 'synthdefs') / name


counts = {}
if all_counts:
    for name, src in names.items():
        counts[name] = sorted(int(m.group(1)) for f in installed_folder(name, src).glob(name + '*.scsyndef') if (m := re.fullmatch(re.escape(name) + r'(\d+)', f.stem)))
    for src in used:
        jobs += [(src, n) for n in sorted({n for name, s in names.items() if s == src for n in counts[name]} - {1})]
elif installed:
    counts = {name: [1] for name in names}
exact, vodir = compile_all(jobs)
LOADVO = [M('/d_load', str(p)) for p in sorted(vodir.glob('*.scsyndef'))]
# a sample for the SynthDefs that play one
import struct
t = np.arange(int(2.0 * SR)) / SR; d = (np.sin(2 * np.pi * 220 * t) * 0.5 * 32767).astype('<i2').tobytes()
(work / 'a.wav').write_bytes(b'RIFF' + struct.pack('<I', 36 + len(d)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, SR, SR * 2, 2, 16) + b'data' + struct.pack('<I', len(d)) + d)
SAMPLE = M('/b_allocRead', 10, str(work / 'a.wav'))
failed = []
print(f'{len(names)} envelope voice SynthDefs, scsynth 3.13 at {SR} Hz')
for name, src in sorted(names.items()):
    path = exact / name / (name + '1.scsyndef')
    if not path.exists():
        failed.append(name); print(f'{name:16s} NOT COMPILED', flush=True); continue
    ctl = controls(path)
    BUFFERS[path.stem] = [c for c in re.findall(r'OceanodeBuffer\.kr\(\\(\w+)', src.read_text()) if c in ctl]
    if 'bufnum' in ctl and 'bufnum' not in BUFFERS[path.stem]: BUFFERS[path.stem].append('bufnum')
    load = B(0, M('/d_load', str(path)), *LOADVO, SAMPLE)
    hard, notes = [], []
    # attack 0.1, decay 0.1, sustain 0.5, release 0.3; gate 0.3 .. 1.0
    y, log = render(load + start(path.stem, ctl, 0.3, 2000, 0) + let_go(1.0, 2000) + B(4.0, M('/n_free', 2000)), 4.3)
    seg = lambda a, b, ch=1: y[int(a * SR):int(b * SR), ch]
    before, early, top, held, tail, after = np.max(np.abs(seg(0, 0.3))), rms(seg(0.3, 0.32)), rms(seg(0.39, 0.41)), rms(seg(0.7, 0.9)), rms(seg(1.05, 1.15)), np.max(np.abs(seg(1.35, 4.0)))
    leak = float(np.max(np.abs(y[:, [0, 2, 3]])))
    if not np.all(np.isfinite(y)): hard.append('NOT A NUMBER')
    if before > 0: hard.append(f'sounds before its gate ({before:.1e})')
    if rms(seg(0.3, 1.3)) == 0: hard.append('SILENT')
    elif top > 0:
        if not early < 0.35 * top: notes.append(f'first 20 ms x{early / top:.2f} of the top')
        if not 0.4 < held / top < 0.7: notes.append(f'sustain 0.5 reads x{held / top:.2f}')
        if not 0 < tail < held: notes.append('release not read')
    if after > 0: hard.append(f'sounds after its release ({after:.1e})')
    if leak > 0: hard.append(f'other speakers {leak:.1e}')
    if not gone(log, 2000): hard.append('NOT FREED')
    h, _ = render(load + start(path.stem, ctl, 0.3, 2000, 0, level=0.5) + let_go(1.0, 2000), 2.5)
    half = rms(h[int(0.7 * SR):int(0.9 * SR), 1])
    if held and not abs(half / held - 0.5) < 0.01: notes.append(f'half gate reads x{half / held:.2f}')
    _, log = render(load + start(path.stem, ctl, 0.3, 2000, 0) + steal(0.6, 2000) + B(0.7, M('/n_free', 2000)), 1.0)
    if not gone(log, 2000): hard.append('STEAL FAILED')
    # a release set while the note is held is the one it lets go with
    z, log = render(load + start(path.stem, ctl, 0.3, 2000, 0) + B(0.6, M('/n_set', 2002, 'release', 2.0)) + let_go(1.0, 2000) + B(6.0, M('/n_free', 2000)), 6.3)
    late = rms(z[int(1.5 * SR):int(2.0 * SR), 1])
    if not late > 0 and 'SILENT' not in hard: notes.append('longer release not read')
    if not gone(log, 2000): hard.append('NOT FREED (long release)')
    # two notes one after the other: the first rings on under the second, and both end
    w, log = render(load + start(path.stem, ctl, 0.3, 2000, 0, pan=0.0, env=(0.01, 0.1, 1, 1.0)) + let_go(0.5, 2000)
                    + start(path.stem, ctl, 0.6, 2010, 1, pan=0.5, env=(0.01, 0.1, 1, 1.0)) + let_go(0.8, 2010) + B(5, M('/n_free', 2000)) + B(5.1, M('/n_free', 2010)), 5.4)
    if not (gone(log, 2000) and gone(log, 2010)): hard.append('overlapping notes not freed')
    if hard: failed.append(name)
    print(f'{name:18s} top {top:.3f}' + (' | ' + ', '.join(hard) if hard else ' | ok') + (' (' + ', '.join(notes) + ')' if notes else ''), flush=True)

    for n in counts.get(name, []):
        old, new = installed_folder(name, src) / f'{name}{n}.scsyndef', exact / name / f'{name}{n}.scsyndef'
        if not old.exists():
            print(f'  {name}{n}: not installed', flush=True); continue
        (oc, ok_, ou), (nc, nk, nu) = parse(old), parse(new)
        added = [c for c in nc if c not in oc]; lost = [c for c in oc if c not in nc]
        same_graph = ou == nu and ok_ == nk

        def play(f, tag):
            vals = [x for k in ('levels', 'amp', 'level') if k in oc for x in (k, 1.0)]
            for k, v in SETTINGS.get(f.stem, {}).items(): vals += [k, float(v)]
            for k in BUFFERS.get(name + '1', []): vals += [k, 10.0]
            sets = [M('/n_setn', 900, 'pitch', n, *[float(36 + (5 * i) % 60) for i in range(n)])] if 'pitch' in oc and n > 1 else []
            x, _ = render(B(0, M('/d_load', str(f)), SAMPLE) + B(0.05, M('/s_new', f.stem, 900, 0, 0, *vals), *sets), 0.6, n, tag)
            return x
        a, a2, b = play(old, 'old'), play(old, 'old2'), play(new, 'new')
        repeatable = np.array_equal(a, a2, equal_nan=True)
        diff = float(np.max(np.abs(a - b))) if np.all(np.isfinite(a)) and np.all(np.isfinite(b)) else float('nan')
        peak = float(np.max(np.abs(a)))
        good = not lost and all(c.startswith('voice') or c == 'gtrbus' for c in added) and (same_graph or (repeatable and diff == 0 and peak > 0)) and (not repeatable or diff == 0)
        if not good: failed.append(f'{name}{n}')
        print(f'  {name}{n} against the installed build: ' + ('same UGens' if same_graph else f'UGENS DIFFER ({len(ou)} / {len(nu)})')
              + (f', difference {diff:.1e} of peak {peak:.2f}' if repeatable else ', not repeatable (not compared by sound)')
              + (f', LOST {lost}' if lost else '') + ('' if all(c.startswith('voice') for c in added) else f', added {[c for c in added if not c.startswith("voice")]}') + ('' if good else '  FAILED'), flush=True)

print('--')
print('all passed' if not failed else 'FAILED: ' + ', '.join(failed))
sys.exit(1 if failed else 0)
