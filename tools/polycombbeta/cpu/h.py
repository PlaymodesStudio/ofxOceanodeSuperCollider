#!/usr/bin/env python3
"""Shared helpers for the polycombBetaBox CPU evaluation: build .scd variants with the bundled sclang, read UGen
counts from .scsyndef files, run scsynth NRT scores and measure the CPU the scsynth process used (rusage, user+sys)."""
import os, sys, time, struct, pathlib, subprocess, collections, re, json
import numpy as np

R = pathlib.Path('/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider')
SC = pathlib.Path(os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider'))
SCLANG = str(SC / 'Sclang/osx/sclang')
# builds, renders and the scratch plugin live here (not in the repo): CPUEVAL_DIR, default the evaluation's scratch folder
HERE = pathlib.Path(os.environ.get('CPUEVAL_DIR', '/private/tmp/claude-501/s/082639364471/scratchpad/cpueval'))
HERE.mkdir(parents=True, exist_ok=True)
WORK = HERE / 'work'; WORK.mkdir(exist_ok=True)
HOME = HERE / 'home'; HOME.mkdir(exist_ok=True)
CONF = HERE / 'conf.yaml'
SRC = R / 'synthdefs/Source/Special/polycombbetabox.scd'
INSTALLED_BETA = SC / 'Synthdefs/Source/Special/PolycombBetaBox'
EXT = SC / 'Extensions'
sys.path.insert(0, str(R / 'tools/polycombbeta/pitchdesign')); sys.path.insert(0, str(R / 'tools/polycombbeta'))
sys.path.insert(0, str(R / 'tools/polycomb')); sys.path.insert(0, str(R / 'tools/polycombbeta/santi1'))
os.environ.setdefault('PITCH_NATIVE_DIR', '/private/tmp/claude-501/s/082639364471/scratchpad/santi1impl/native')
SR = 44100

if not CONF.exists():
    CONF.write_text('includePaths:\n' + ''.join('  - %s\n' % (R / p) for p in (
        'sclang/SCClassLibrary', 'synthdefs/Oceanode', 'ugens/OceanodeAnalog', 'ugens/OceanodePrimitives'))
        + 'excludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')


# ── building ─────────────────────────────────────────────────────────────────────────────────────────────────────
def build(src_text, out, chans=(2,), pre=''):
    """compile src_text (a ~synthCreator .scd) for the channel counts; returns (seconds, folder of the defs)"""
    out = pathlib.Path(out); out.mkdir(parents=True, exist_ok=True)
    src = out / 'src.scd'; src.write_text(src_text)
    run = out / 'run.scd'
    run.write_text('''(
try {
"%s/synthdefs/Oceanode/mainDefinitions.scd".load;
~numChans = [%s];
%s
d = "%s";
"%s".load;
"BUILD DONE".postln;
} { |e| e.reportError; "BUILD FAILED".postln; };
0.exit;
)
''' % (R, ','.join(str(c) for c in chans), pre, out, src))
    t = time.time()
    r = subprocess.run([SCLANG, '-l', str(CONF), str(run)], stdin=subprocess.DEVNULL, capture_output=True, text=True,
                       env=dict(os.environ, HOME=str(HOME)), timeout=3600)
    log = r.stdout + r.stderr
    (out / 'build.log').write_text(log)
    if 'BUILD DONE' not in log:
        raise RuntimeError('build failed %s\n%s' % (out, log[-3000:]))
    sub = [p for p in out.iterdir() if p.is_dir()]
    if not sub or not any(sub[0].glob('*.scsyndef')): raise RuntimeError('no defs written %s\n%s' % (out, log[-3000:]))
    return time.time() - t, (sub[0] if sub else out)


def variant(subs, base=None):
    """the source with (old, new) replacements; every old must occur"""
    s = base if base is not None else SRC.read_text()
    for old, new in subs:
        n = s.count(old)
        if n == 0: raise ValueError('not found: ' + old[:80])
        s = s.replace(old, new)
    return s


# ── reading SynthDefs ────────────────────────────────────────────────────────────────────────────────────────────
def parse_def(path):
    """UGens of the first SynthDef in a .scsyndef (version 2): Counter of 'Class.rate', and total count / bytes"""
    b = pathlib.Path(path).read_bytes()
    p = 0
    def i32():
        nonlocal p; v = struct.unpack('>i', b[p:p + 4])[0]; p += 4; return v
    def i16():
        nonlocal p; v = struct.unpack('>h', b[p:p + 2])[0]; p += 2; return v
    def i8():
        nonlocal p; v = b[p]; p += 1; return v
    def pstr():
        nonlocal p; n = b[p]; s = b[p + 1:p + 1 + n].decode(); p += 1 + n; return s
    assert b[:4] == b'SCgf'; p = 4; ver = i32(); ndefs = i16()
    name = pstr()
    nk = i32(); p += 4 * nk
    npar = i32(); p += 4 * npar
    nn = i32()
    for _ in range(nn): pstr(); i32()
    nu = i32()
    cnt = collections.Counter()
    for _ in range(nu):
        cls = pstr(); rate = i8(); ni = i32(); no = i32(); sp = i16()
        p += 8 * ni + no
        if cls in ('BinaryOpUGen', 'UnaryOpUGen'): cls += '%d' % sp
        cnt['%s.%s' % (cls, 'ir kr ar dr'.split()[rate])] += 1
    return dict(name=name, ugens=nu, consts=nk, params=npar, bytes=len(b), count=cnt)


# ── OSC / NRT ────────────────────────────────────────────────────────────────────────────────────────────────────
def pad(x): return x + b'\0' * ((4 - len(x) % 4) % 4)
def ostr(x): return pad(x.encode() + b'\0')
def msg(addr, *args):
    tags, data = ',', b''
    def one(a):
        nonlocal tags, data
        if isinstance(a, (list, tuple, np.ndarray)):
            tags += '['
            for x in a: one(x)
            tags += ']'
        elif isinstance(a, bool) or isinstance(a, (int, np.integer)): tags += 'i'; data += struct.pack('>i', int(a))
        elif isinstance(a, (float, np.floating)): tags += 'f'; data += struct.pack('>f', float(a))
        elif isinstance(a, bytes): tags += 'b'; data += struct.pack('>i', len(a)) + pad(a)
        else: tags += 's'; data += ostr(str(a))
    for a in args: one(a)
    return ostr(addr) + ostr(tags) + data
def bundle(t, msgs):
    b = b'#bundle\0' + struct.pack('>Q', int(round(t * 2 ** 32)))
    for m in msgs: b += struct.pack('>i', len(m)) + m
    return b


def plugin_path(analog=None):
    names = ['OceanodePrimitives', 'Oceanode', 'SC3plugins']
    return ':'.join([str(SC / 'Scsynth/bin/plugins'), str(analog or EXT / 'OceanodeAnalog')] + [str(EXT / n) for n in names if (EXT / n).exists()])


SEED = None
def seed_bytes():
    global SEED
    if SEED is None:
        import preset_null_test as P
        SEED = P.seed_def(WORK)
    return SEED


def nrt(events, defs, nch=2, analog=None, tag='r', keep=True, seed=None):
    """events: [(t, [msg bytes])]; defs: paths of .scsyndef loaded first. Returns (audio (frames, nch) or None,
    cpu seconds of scsynth (user + sys), problems)"""
    load = [msg('/d_recv', pathlib.Path(d).read_bytes()) for d in defs]
    if seed is not None:
        load = [msg('/d_recv', seed_bytes())] + load
        events = [(0.0, [msg('/s_new', 'pcboxSeed', 999, 0, 0, 'seed', float(seed))])] + list(events)
    osc = WORK / (tag + '.osc'); wav = WORK / (tag + '.wav')
    events = sorted(events, key=lambda e: e[0])
    with open(osc, 'wb') as f:
        for m in load:
            b = bundle(0.0, [m]); f.write(struct.pack('>i', len(b)) + b)
        for t, ms in events:
            b = bundle(t, ms); f.write(struct.pack('>i', len(b)) + b)
    empty = WORK / 'nodefs'; empty.mkdir(exist_ok=True)
    cmd = [str(SC / 'Scsynth/bin/scsynth'), '-N', str(osc), '_', str(wav) if keep else '/dev/null', str(SR), 'WAV', 'float',
           '-o', str(nch), '-i', '0', '-U', plugin_path(analog), '-m', '262144', '-a', '2048', '-c', '16384', '-n', '8192', '-w', '4096']
    pr = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=dict(os.environ, SC_SYNTHDEF_PATH=str(empty)))
    out = pr.stdout.read().decode(errors='replace')
    _, status, ru = os.wait4(pr.pid, 0)
    pr.returncode = status
    cpu = ru.ru_utime + ru.ru_stime
    problems = sorted({l.strip() for l in out.split('\n') if any(w in l for w in ('FAILURE', 'not found', 'rror', 'exceeded', 'too many'))})
    a = None
    if keep:
        try:
            bb = wav.read_bytes(); i = bb.index(b'data')
            a = np.frombuffer(bb[i + 8:], '<f4'); a = a[:len(a) // nch * nch].reshape(-1, nch).copy()
        except Exception as e:
            problems.append('no audio %s' % e)
        try: os.remove(wav)
        except OSError: pass
    os.remove(osc)
    return a, cpu, problems


def args_of(controls, skip=()):
    out = []
    for k, v in controls.items():
        if k in skip: continue
        out += [k, [float(x) for x in v] if isinstance(v, (list, tuple, np.ndarray)) else float(v)]
    return out


_presets = None
def presets(banks=('Selected', 'Classic', '2018', 'Santi', 'Factory')):
    global _presets
    if _presets is None:
        import mapbanks
        _presets = mapbanks.presets(str(SC.parent / 'nodeSnapshots/PolycombBetaBox/banks'), banks=banks)
    return _presets
