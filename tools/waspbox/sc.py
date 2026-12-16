#!/usr/bin/env python3
"""WaspBox test helpers: compile waspBox.scd (current or an old text) with the
bundled sclang, NRT render with scsynth.

  compile(work, n, channels, text=None)   -> path of WaspBox<n>_<channels>.scsyndef
  message / bundle / render               a small NRT score
"""
import pathlib, struct, subprocess
import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[2]
SCLANG = ROOT / 'sclang/osx/sclang'
SCSYNTH = '/Applications/SuperCollider.app/Contents/Resources/scsynth'
UGENS = [ROOT / 'ugens/OceanodeWasp']
PLUGINS = '/Applications/SuperCollider.app/Contents/Resources/plugins:' + ':'.join(str(u) for u in UGENS)
SR = 48000
SOURCE = ROOT / 'synthdefs/boxSynths/waspBox.scd'


def _run(work, body, timeout=1800):
    work.mkdir(parents=True, exist_ok=True)
    (work / 'run.scd').write_text(body + '\n"COMPILED_OK".postln;\n0.exit;\n')
    (work / 'config.yaml').write_text(
        'includePaths:\n' + ''.join(f'    - {p}\n' for p in [ROOT / 'sclang/SCClassLibrary', ROOT / 'synthdefs/Oceanode'] + UGENS)
        + 'excludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')
    home = work / 'home'; home.mkdir(exist_ok=True)
    r = subprocess.run([str(SCLANG), '-l', str(work / 'config.yaml'), str(work / 'run.scd')], capture_output=True, text=True,
                       timeout=timeout, stdin=subprocess.DEVNULL, env={'HOME': str(home), 'PATH': '/usr/bin:/bin'})
    errors = [l for l in r.stdout.splitlines() if l.startswith('ERROR') and 'Class extension for nonexistent' not in l]
    if 'COMPILED_OK' not in r.stdout or errors:
        raise RuntimeError(r.stdout[-4000:])
    return r.stdout


def compile(work, n, channels, text=None):
    src = SOURCE
    if text is not None:
        work.mkdir(parents=True, exist_ok=True)
        src = work / 'waspBox.scd'; src.write_text(text)
    out = work / 'defs'
    _run(work, f'"{ROOT}/synthdefs/Oceanode/mainDefinitions.scd".load;\nd = "{out}";\nFile.mkdir(d);\n'
               f'~useExactSynthCreator.({n}, [{channels}]);\n"{src}".load;')
    return next(out.rglob(f'WaspBox{n}_{channels}.scsyndef'))


def message(address, *args):
    def pad(b): return b + b'\0' * (4 - len(b) % 4)
    tags, data = ',', b''
    for a in args:
        if isinstance(a, bool): a = float(a)
        if isinstance(a, int): tags += 'i'; data += struct.pack('>i', a)
        elif isinstance(a, float): tags += 'f'; data += struct.pack('>f', a)
        elif isinstance(a, bytes): tags += 'b'; data += struct.pack('>i', len(a)) + pad(a)
        else: tags += 's'; data += pad(str(a).encode())
    return pad(address.encode()) + pad(tags.encode()) + data


def bundle(t, *msgs):
    body = b''.join(struct.pack('>i', len(m)) + m for m in msgs)
    return b'#bundle\0' + struct.pack('>Q', int(t * (1 << 32))) + body


def render(score, wav, channels, dur):
    score = list(score) + [bundle(dur, message('/c_set', 0, 0.0))]
    osc = pathlib.Path(str(wav) + '.osc')
    osc.write_bytes(b''.join(struct.pack('>i', len(b)) + b for b in score))
    subprocess.run([SCSYNTH, '-N', str(osc), '_', str(wav), str(SR), 'WAV', 'float', '-o', str(channels),
                    '-U', PLUGINS], capture_output=True, timeout=600)
    return read_wav(wav, channels)


def read_wav(path, channels):
    """A float32 WAV as (frames, channels)."""
    b = pathlib.Path(path).read_bytes()
    i = 12
    while i < len(b):
        cid, size = b[i:i + 4], struct.unpack('<I', b[i + 4:i + 8])[0]
        if cid == b'data':
            return np.frombuffer(b[i + 8:i + 8 + size], dtype='<f4').reshape(-1, channels)
        i += 8 + size + (size & 1)
    raise RuntimeError('no data chunk in %s' % path)
