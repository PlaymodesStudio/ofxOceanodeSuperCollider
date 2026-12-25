# Shared helpers for the extras tests: scsynth NRT renders with a chosen SynthDef folder and plugin folders.
import os, sys, struct, subprocess, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from nrtlib import msg, bundle          # OSC encoding (tools/sandglassdust/nrtlib.py)
SC = os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider')
SCRATCH = os.environ.get('EXTRAS_SCRATCH', '/private/tmp/claude-501/s/082639364471/scratchpad/extras')
SR = 44100
E = SC + '/Extensions/'
PLUGINS = [SC + '/Scsynth/bin/plugins', E + 'OceanodeAnalog', E + 'OceanodePrimitives', E + 'Oceanode']


def wav_write(path, x, sr=SR):
    x = np.asarray(x, np.float32)
    if x.ndim == 1: x = x[:, None]
    n, ch = x.shape
    data = x.astype('<f4').tobytes()
    hdr = b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVE' + b'fmt ' + struct.pack('<IHHIIHH', 16, 3, ch, sr, sr * ch * 4, ch * 4, 32)
    open(path, 'wb').write(hdr + b'data' + struct.pack('<I', len(data)) + data)


def wav_read(path):
    b = open(path, 'rb').read(); o = 12; ch = 1
    while o < len(b) - 8:
        cid = b[o:o + 4]; sz = struct.unpack_from('<I', b, o + 4)[0]
        if cid == b'fmt ': ch = struct.unpack_from('<HH', b, o + 8)[1]
        if cid == b'data':
            if sz == 0xffffffff or o + 8 + sz > len(b): sz = len(b) - o - 8
            return np.frombuffer(b[o + 8:o + 8 + sz // 4 * 4], '<f4').reshape(-1, ch)
        o += 8 + sz + (sz & 1)


def render(events, out, dur, defdir, nch=2, plugins=None, block=64, sr=SR):
    """events: list of (time_s, osc message). Returns the rendered float32 array (frames x nch)."""
    ev = sorted(events, key=lambda e: e[0]) + [(dur, msg('/g_freeAll', 0)), (dur + 0.01, msg('/c_set', 0, 0))]
    with open(out + '.osc', 'wb') as f:
        for t, m in ev:
            b = bundle(t, [m]); f.write(struct.pack('>i', len(b)) + b)
    cmd = [SC + '/Scsynth/bin/scsynth', '-N', out + '.osc', '_', out, str(sr), 'WAV', 'float', '-o', str(nch),
           '-U', ':'.join(plugins or PLUGINS), '-m', '262144', '-z', str(block)]
    env = dict(os.environ); env['SC_SYNTHDEF_PATH'] = defdir
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=1200, env=env)
    bad = [l for l in (r.stdout + r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'not found' in l]
    if bad: print('scsynth:', bad[:4])
    os.remove(out + '.osc')
    return wav_read(out)


def db(x, ref):
    return 10 * np.log10((np.mean(np.square(x)) + 1e-300) / (np.mean(np.square(ref)) + 1e-300))
