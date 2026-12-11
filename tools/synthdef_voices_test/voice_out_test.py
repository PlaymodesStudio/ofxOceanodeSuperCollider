#!/usr/bin/env python3
"""Voice Mode on the server: every voice SynthDef played the way the node plays it.

  python3 tools/synthdef_voices_test/voice_out_test.py [work folder] [Name ...]

A voice SynthDef has one build per channel count and nothing of the voices in
it (OceanodeVoice.mark in its source). In Voice Mode the node (scSynthdefVoices)
sends, for each note, ONE bundle:

    /c_set  <gate bus> 0
    /g_new  <note group> 1 <node group>
    /s_new  <Name>1 <id> 0 <note group>  ...values...  <gate> 0  out <private audio bus>
    /n_map  <id> <gate> <gate bus>
    /s_new  OceanodeVoiceOut<Az|X><n> | OceanodeVoiceOutNone  <id> 1 <note group>
            in, voiceout, gatebus, gate <level>, velocity, floor, rest, pan, width, chan

and later /n_set <VoiceOut id> gate 0 (let go) or -1 (stolen). This test builds
those messages itself, renders them offline with the app's own scsynth (3.13,
44100 Hz: what the patches run on) and checks, for each SynthDef:

  - one voice sounds like one note of a fixed slot (exactly, where the
    SynthDef is repeatable; noise SynthDefs scatter as two of their own hits do),
  - half the gate is half the level where the gate's level is the velocity,
  - the note's group frees itself once the note is over, and within 100 ms
    when the voice is stolen,
  - the note comes out of the speaker asked for and of no other.

Then the cases one SynthDef each stands for: notes that overlap on different
buses and a bus used again, the no-panner output by lane, OneShotSampler and
GrainSampler with samples, Wavelet resting away from 0.

It compiles the sources and synthdefs/Defaults/VoiceOut with the bundled
sclang into the work folder (default /tmp/voice-out-test). Nothing installed
is touched.
"""
import sys, pathlib, re, struct, subprocess
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/flutepro'))
import sc
APP = ROOT.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider'
sc.SCSYNTH = str(APP / 'Scsynth/bin/scsynth')
sc.PLUGINS = str(APP / 'Scsynth/bin/plugins') + ':' + str(APP / 'Extensions')
sc.SR = 44100
SR = sc.SR
args = sys.argv[1:]
work = pathlib.Path(args.pop(0) if args and ('/' in args[0] or args[0].startswith('.')) else '/tmp/voice-out-test').resolve()
only = set(args)
B = lambda t, *m: sc.bundle(t, list(m))
M = sc.message
rms = lambda x: float(np.sqrt(np.mean(np.square(x)))) if len(x) else 0.0


def marks(text):
    """What the source tells the node: (gate level is the velocity, floor, rest control)"""
    m = re.search(r'OceanodeVoice\.mark(?:\(([^)]*)\))?;', text)
    a = m.group(1) or ''
    floor = re.search(r'floor:\s*([0-9.]+)', a); rest = re.search(r'rest:\s*\\(\w+)', a)
    return 'velocity: false' not in a, float(floor.group(1)) if floor else 0.001, rest.group(1) if rest else None


def compile_all(sources):
    (work / 'home').mkdir(parents=True, exist_ok=True)
    out = work / 'exact'
    lines = [f'"{ROOT}/synthdefs/Oceanode/mainDefinitions.scd".load;', f'd = "{out}";', 'File.mkdir(d);']
    for src in sources:
        variables = re.search(r'variables:\s*\[([^\]]*)\]', src.read_text())
        values = ', '.join('1' for v in variables.group(1).split(',')) if variables and variables.group(1).strip() else ''
        lines += [f'~useExactSynthCreator.(1, [{values}]);', f'"{src}".load;']
    vo = work / 'voiceOut.scd'; vo.write_text((ROOT / 'synthdefs/Defaults/VoiceOut/voiceOut.scd').read_text().replace('(1..128)', '[1, 4]'))
    lines += [f'"{vo}".load;', '"COMPILED_OK".postln;', '0.exit;']
    (work / 'run.scd').write_text('\n'.join(lines) + '\n')
    paths = [ROOT / 'sclang/SCClassLibrary', ROOT / 'synthdefs/Oceanode', ROOT / 'sclang/Extensions/user'] + OWN_UGENS
    (work / 'config.yaml').write_text('\n'.join(['includePaths:'] + [f'    - {p}' for p in paths] + ['excludePaths: []', 'postInlineWarnings: false', 'excludeDefaultPaths: true']) + '\n')
    try:
        r = subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(work / 'config.yaml'), str(work / 'run.scd')], capture_output=True, text=True,
                           timeout=900, stdin=subprocess.DEVNULL, env={'HOME': str(work / 'home'), 'PATH': '/usr/bin:/bin'})
    except subprocess.TimeoutExpired as e:
        raise RuntimeError('sclang did not finish (it idles after an error): ' + str(e.stdout)[-2000:])
    if 'COMPILED_OK' not in r.stdout: raise RuntimeError(r.stdout[-3000:])
    return out, work / 'CompiledSynthdefs/VoiceOut'


def controls(path):
    """The control names of a compiled SynthDef (file format 2)"""
    b = path.read_bytes(); p = 10                       # 'SCgf', version, number of defs
    p += 1 + b[p]                                       # its name
    p += 4 + 4 * struct.unpack_from('>i', b, p)[0]      # constants
    p += 4 + 4 * struct.unpack_from('>i', b, p)[0]      # control defaults
    names = []
    count = struct.unpack_from('>i', b, p)[0]; p += 4
    for _ in range(count):
        n = b[p]; names.append(b[p + 1:p + 1 + n].decode('latin1')); p += 1 + n + 4
    return names


# The addon's own UGen classes that the bundled class library does not have yet
OWN_UGENS = [f.parent for f in sorted((ROOT / 'ugens').rglob('*.sc')) if not list((ROOT / 'sclang/Extensions/user').rglob(f.name))]
# Settings a SynthDef needs to play a note that ends (its default is a continuous sound)
SETTINGS = {'Membrane': {'behavior': 1}}


class Voice:
    """The messages of one note, as scSynthdefVoices::startVoice sends them"""
    slots = 0

    def __init__(self, defname, ctl, velocity, floor, rest, out='OceanodeVoiceOutAz4', node_group=0):
        self.defname, self.ctl, self.velocity, self.floor, self.rest, self.outdef, self.node_group = defname, ctl, velocity, floor, rest, out, node_group
        self.gate = next(g for g in ('gate', 'trigger', 'trig', 'trigg') if g in ctl)

    def start(self, t, base, slot, level=1.0, pan=0.25, lane=0, values=None):
        values = dict(values or {})
        for k in ('levels', 'amp', 'level'):
            if k in self.ctl: values.setdefault(k, 1.0)
        audio, gatebus, group, inst, out = 64 + slot, 100 + slot, base, base + 1, base + 2
        inst_args = [x for k, v in values.items() for x in (k, float(v))] + [self.gate, 0.0, 'out', float(audio)]
        return B(t, M('/c_set', gatebus, 0.0), M('/g_new', group, 1, self.node_group), M('/s_new', self.defname, inst, 0, group, *inst_args), M('/n_map', inst, self.gate, gatebus),
                 M('/s_new', self.outdef, out, 1, group, 'in', float(audio), 'voiceout', 0.0, 'gatebus', float(gatebus), 'gate', float(level), 'velocity', 1.0 if self.velocity else 0.0,
                   'floor', self.floor, 'rest', float(values.get(self.rest, 0.0)) if self.rest else 0.0, 'pan', float(pan), 'width', 2.0, 'chan', float(lane % 4)))

    @staticmethod
    def let_go(t, base): return B(t, M('/n_set', base + 2, 'gate', 0.0))

    @staticmethod
    def steal(t, base): return B(t, M('/n_set', base + 2, 'gate', -1.0))


def render(score, end, channels=4, name='t'):
    x, _, _ = sc.render(score + B(end, M('/c_set', 0, 0.0)), work / (name + '.wav'), channels)
    return np.array(x).reshape(-1, channels), sc.LAST


def gone(log, node): return f'Node {node} not found' in log


# (a SynthDef with no gate, marked `envelope: true`, has its own test: envelope_voice_test.py)
sources = sorted(p for p in (ROOT / 'synthdefs/Source').rglob('*.scd') if 'OceanodeVoice.mark' in p.read_text() and 'envelope: true' not in p.read_text())
names = {re.search(r'~synthCreator\.value\("([^"]+)"', p.read_text()).group(1): p for p in sources}
if only: names = {k: v for k, v in names.items() if k in only or k in ('OneShotSampler', 'GrainSampler', 'Wavelet', 'Kickdrumb')}
exact, vodir = compile_all(list(names.values()))
LOADVO = [M('/d_load', str(p)) for p in sorted(vodir.glob('*.scsyndef'))]
failed = []
info = {}
for name, src in names.items():
    path = next((exact / name).glob(name + '1*.scsyndef'))
    velocity, floor, rest = marks(src.read_text())
    info[name] = (path, controls(path), velocity, floor, rest)

print(f'{len(names)} voice SynthDefs, scsynth 3.13 at {SR} Hz')
for name in sorted(names):
    if only and name not in only: continue
    path, ctl, velocity, floor, rest = info[name]
    v = Voice(path.stem, ctl, velocity, floor, rest)
    if name in ('OneShotSampler', 'GrainSampler'): continue   # need a sample: below
    load = B(0, M('/d_load', str(path)), *LOADVO)
    extra = [x for k in ('levels', 'amp', 'level') if k in ctl for x in (k, 1.0)]
    SET = SETTINGS.get(name, {})
    extra += [x for k, val in SET.items() for x in (k, float(val))]
    x, _ = render(load + B(0.05, M('/s_new', path.stem, 900, 0, 0, *extra)) + B(0.3, M('/n_set', 900, v.gate, 1.0)) + B(0.5, M('/n_set', 900, v.gate, 0.0))
                  + B(1.5, M('/n_set', 900, v.gate, 1.0)) + B(1.7, M('/n_set', 900, v.gate, 0.0)), 4.0, 1)
    f1, f2 = rms(x[int(.3 * SR):int(1.3 * SR), 0]), rms(x[int(1.5 * SR):int(2.5 * SR), 0])
    wait = 90.0 if name == 'PrayerBell' else 30.0
    y, log = render(load + v.start(0.3, 2000, 0, values=SET) + Voice.let_go(0.5, 2000) + B(wait, M('/n_free', 2000)), wait + 0.3)
    one = rms(y[int(.3 * SR):int(1.3 * SR), 1]); freed = gone(log, 2000); leak = float(np.max(np.abs(y[:, [0, 2, 3]])))
    h, _ = render(load + v.start(0.3, 2000, 0, level=0.5, values=SET) + Voice.let_go(0.5, 2000), 3.0)
    half = rms(h[int(.3 * SR):int(1.3 * SR), 1])
    _, log = render(load + v.start(0.3, 2000, 0, values=SET) + Voice.steal(0.4, 2000) + B(0.5, M('/n_free', 2000)), 0.8)
    stolen = gone(log, 2000)
    notes = []
    if not freed: notes.append('NOT FREED')
    if not stolen: notes.append('STEAL FAILED')
    if leak > 0: notes.append(f'other speakers {leak:.1e}')
    if one == 0 and f1 > 0: notes.append('VOICE SILENT')
    if notes: failed.append(name)
    r1 = one / f1 if f1 else float('nan'); r2 = one / f2 if f2 else float('nan')
    print(f'{name:16s} voice x{r1:5.2f} of a fixed slot\'s first hit, x{r2:5.2f} of its second | half gate x{half / one if one else float("nan"):.2f}'
          + (' (velocity outside)' if velocity else '') + (' | ' + ', '.join(notes) if notes else ''), flush=True)

# ── the cases one SynthDef each stands for ──────────────────────────────────
print('--')
path, ctl, velocity, floor, rest = info['Kickdrumb']
v = Voice(path.stem, ctl, velocity, floor, rest); load = B(0, M('/d_load', str(path)), *LOADVO)
# two notes at once on two buses, places apart; then a third on the first one's buses, once that is over
y, log = render(load + v.start(0.3, 2000, 0, pan=0.0, values={'pitch': 36}) + v.start(0.4, 2010, 1, pan=0.5, values={'pitch': 48}) + Voice.let_go(0.6, 2000) + Voice.let_go(0.7, 2010)
                + v.start(7.0, 2020, 0, pan=0.75, level=0.5, values={'pitch': 40}) + Voice.let_go(7.2, 2020) + B(14, M('/n_free', 2000)) + B(14.1, M('/n_free', 2010)) + B(14.2, M('/n_free', 2020)), 14.5)
ok = gone(log, 2000) and gone(log, 2010) and gone(log, 2020) and rms(y[int(.3 * SR):int(1.3 * SR), 0]) > 0.1 and rms(y[int(.4 * SR):int(1.4 * SR), 2]) > 0.1 \
     and rms(y[int(7 * SR):int(8 * SR), 3]) > 0.05 and float(np.max(np.abs(y[:, 1]))) == 0 and float(np.max(np.abs(y[int(7 * SR) - 64:int(7 * SR) + 64, 3]))) == 0
print('overlapping notes on two buses, and a bus used again:', 'ok' if ok else 'FAILED'); failed += [] if ok else ['overlap']
# no panner: the note on its lane's channel
vn = Voice(path.stem, ctl, velocity, floor, rest, out='OceanodeVoiceOutNone')
y, log = render(load + vn.start(0.3, 2000, 0, lane=2) + vn.start(0.35, 2010, 1, lane=5) + Voice.let_go(0.6, 2000) + Voice.let_go(0.6, 2010) + B(8, M('/n_free', 2000)) + B(8.1, M('/n_free', 2010)), 8.5)
ok = gone(log, 2000) and gone(log, 2010) and rms(y[int(.3 * SR):int(1.3 * SR), 2]) > 0.1 and rms(y[int(.35 * SR):int(1.3 * SR), 1]) > 0.1 and float(np.max(np.abs(y[:, [0, 3]]))) == 0
print('no panner, lanes 2 and 5 of 4 outputs on channels 3 and 2:', 'ok' if ok else 'FAILED'); failed += [] if ok else ['none']

if 'OneShotSampler' in info:
    def wav(p, f, dur):
        t = np.arange(int(dur * SR)) / SR; d = (np.sin(2 * np.pi * f * t) * np.exp(-3 * t / dur) * 0.5 * 32767).astype('<i2').tobytes()
        p.write_bytes(b'RIFF' + struct.pack('<I', 36 + len(d)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, SR, SR * 2, 2, 16) + b'data' + struct.pack('<I', len(d)) + d)
    wav(work / 'a.wav', 220, 1.5); wav(work / 'b.wav', 880, 0.4)
    path, ctl, velocity, floor, rest = info['OneShotSampler']
    v = Voice(path.stem, ctl, velocity, floor, rest)
    load = B(0, M('/d_load', str(path)), *LOADVO, M('/b_allocRead', 10, str(work / 'a.wav')), M('/b_allocRead', 11, str(work / 'b.wav')))
    y, log = render(load + v.start(0.3, 2000, 0, pan=0.0, values={'bufnum': 10}) + v.start(0.5, 2010, 1, pan=0.5, values={'bufnum': 11}) + Voice.let_go(0.7, 2010) + Voice.let_go(1.3, 2000)
                    + B(9, M('/n_free', 2000)) + B(9.1, M('/n_free', 2010)), 9.5)
    peak = lambda seg: np.argmax(np.abs(np.fft.rfft(seg * np.hanning(len(seg))))) * SR / len(seg)
    fa, fb = peak(y[int(.36 * SR):int(.36 * SR) + 16384, 0]), peak(y[int(.52 * SR):int(.52 * SR) + 8192, 2])
    ok = gone(log, 2000) and gone(log, 2010) and abs(fa - 220) < 5 and abs(fb - 880) < 10
    print(f'OneShotSampler, two voices each with its buffer ({fa:.0f} Hz, {fb:.0f} Hz):', 'ok' if ok else 'FAILED'); failed += [] if ok else ['OneShotSampler']

if 'GrainSampler' in info:
    path, ctl, velocity, floor, rest = info['GrainSampler']
    v = Voice(path.stem, ctl, velocity, floor, rest)
    load = B(0, M('/d_load', str(path)), *LOADVO, M('/b_allocRead', 10, str(work / 'a.wav')))
    y, log = render(load + v.start(0.3, 2000, 0, values={'bufnum': 10, 'grainsize': 0.2}) + Voice.let_go(0.35, 2000) + B(6, M('/n_free', 2000)), 6.3)
    ok = gone(log, 2000) and rms(y[int(.3 * SR):int(.6 * SR), 1]) > 0.01 and float(np.max(np.abs(y[int(1.5 * SR):, 1]))) == 0
    print('GrainSampler, one grain of a sample per voice:', 'ok' if ok else 'FAILED'); failed += [] if ok else ['GrainSampler']

if 'Wavelet' in info:
    path, ctl, velocity, floor, rest = info['Wavelet']
    v = Voice(path.stem, ctl, velocity, floor, rest); load = B(0, M('/d_load', str(path)), *LOADVO)
    y, log = render(load + v.start(0.3, 2000, 0, values={'min': 0.5, 'max': 1.0, 'duration': 200}) + Voice.let_go(0.5, 2000) + B(8, M('/n_free', 2000)), 8.3)
    # it comes in at its resting level (no wavelet of its own from before the trigger), and ends
    sounding = np.nonzero(y[:, 1])[0]
    ok = gone(log, 2000) and len(sounding) > 0 and abs(float(y[sounding[0], 1]) - 0.5) < 0.05 and float(np.max(y[:, 1])) > 0.9
    print('Wavelet resting at 0.5: nothing before its trigger, and it frees itself:', 'ok' if ok else 'FAILED'); failed += [] if ok else ['Wavelet']

print('--')
print('all passed' if not failed else 'FAILED: ' + ', '.join(failed))
sys.exit(1 if failed else 0)
