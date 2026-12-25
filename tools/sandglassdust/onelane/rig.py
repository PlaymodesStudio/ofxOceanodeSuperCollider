# Offline rig: today's lane drive and the one-lane drive of NOISE / sinus A / sinus B through scsynth -N,
# with the SynthDef builds installed in OceanAudio, sent the way the app sends them:
#   values as /n_setn at their instant (scsynth applies them at the start of that 64-sample block),
#   cables as <param>_sel 1 + /n_mapan <param>_ar, In.ar inputs as a bus number, unconnected inputs on a silent bus.
import os, sys, struct, subprocess, json
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
# renders, buffers and the SynthDef copies live in a work folder outside the repo (prepare.py fills it)
WORK = os.environ.get('ONELANE_WORK', '/private/tmp/claude-501/s/082639364471/scratchpad/onelane/work')
SC = os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider')
SR = 44100; BLK = 64
T0, T1, BPM = 60.0, 216.0, 80.0; SPB = 60.0 / BPM
LEAD = 0.5                     # render time 0 = song time T0 - LEAD
TAIL = 6.0
SILENT = 3000                  # an audio bus nothing writes
GTR = 0                        # first of the 31 Global Pitch control buses (neutral values) when gtrbus is used

def pad(b): return b + b'\0' * ((4 - len(b) % 4) % 4)
def ostr(x): return pad(x.encode() + b'\0')
def msg(addr, *args):
    tags = ','; data = b''
    for a in args:
        if isinstance(a, (bool, np.bool_)): a = int(a)
        if isinstance(a, (int, np.integer)): tags += 'i'; data += struct.pack('>i', int(a))
        elif isinstance(a, (float, np.floating)): tags += 'f'; data += struct.pack('>f', float(a))
        elif isinstance(a, str): tags += 's'; data += ostr(a)
        elif isinstance(a, (bytes, bytearray)): tags += 'b'; data += struct.pack('>i', len(a)) + pad(bytes(a))
    return ostr(addr) + ostr(tags) + data
def bundle(t, msgs):
    b = b'#bundle\0' + struct.pack('>Q', int(round(t * 2 ** 32)))
    for m in msgs: b += struct.pack('>i', len(m)) + m
    return b

def wavwrite(path, x):
    x = np.asarray(x, np.float32)
    if x.ndim == 1: x = x[:, None]
    n, ch = x.shape
    open(path, 'wb').write(b'RIFF' + struct.pack('<I', 36 + x.nbytes) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 3, ch, SR, SR * ch * 4, ch * 4, 32)
                           + b'data' + struct.pack('<I', x.nbytes) + x.tobytes())
def wavread(path):
    b = open(path, 'rb').read(); i = 12; ch = 1
    while i < len(b):
        cid = b[i:i + 4]; sz = struct.unpack('<I', b[i + 4:i + 8])[0]
        if cid == b'fmt ': ch = struct.unpack('<H', b[i + 10:i + 12])[0]
        if cid == b'data': return np.frombuffer(b[i + 8:i + 8 + sz], '<f4').reshape(-1, ch)
        i += 8 + sz + (sz & 1)

class Rig:
    """One render: nodes in execution order, cables, timed values."""
    def __init__(s, nout=2):
        s.ev = []; s.nodes = {}; s.order = []; s.nextbus = 16; s.nextid = 1000; s.nout = nout; s.bufs = []
    def at(s, t, *m): s.ev.append((float(t), len(s.ev), msg(*m)))
    def bus(s, n):
        b = s.nextbus; s.nextbus += n; return b
    def node(s, key, defname, nch, ctl, outs=('out',), init=None):
        nid = s.nextid; s.nextid += 1
        obus = {o: s.bus(nch) for o in outs}
        s.nodes[key] = dict(id=nid, def_=defname, nch=nch, out=obus)
        args = [defname, nid, 1, 1]
        for o, b in obus.items(): args += [o, b]
        for k, v in (init or {}).items(): args += [k, float(v)]     # values the synth must have when it is made
        s.at(0.0, '/s_new', *args)
        for k, v in ctl.items(): s.set(0.0, key, k, v)
        return key
    def set(s, t, key, param, v):
        n = s.nodes[key]
        if isinstance(v, (list, tuple, np.ndarray)):
            s.at(t, '/n_setn', n['id'], param, len(v), *[float(x) for x in v])
        else:
            s.at(t, '/n_set', n['id'], param, float(v))
    def cable(s, src, dst, param, port='out'):
        """audio cable into an OceanodeParameter.ar control (<param>_sel / <param>_ar)"""
        b = s.nodes[src]['out'][port]; d = s.nodes[dst]
        s.at(0.0, '/n_set', d['id'], param + '_sel', 1.0)
        s.at(0.0, '/n_mapan', d['id'], param + '_ar', b, d['nch'])
    def inp(s, src, dst, param='in', port='out'):
        """cable into an In.ar input"""
        s.at(0.0, '/n_set', s.nodes[dst]['id'], param, float(s.nodes[src]['out'][port]))
    def silent(s, dst, param):
        s.at(0.0, '/n_set', s.nodes[dst]['id'], param, float(SILENT))
    def to_hw(s, key, ch=0, port='out'):
        s.at(0.0, '/n_set', s.nodes[key]['id'], port, float(ch))
    def tap(s, key, ch, n=1, port='out'):
        """copy a node's output bus to hardware channel ch (taps run at the tail)"""
        s.taps = getattr(s, 'taps', []) + [(s.nodes[key]['out'][port], ch, n)]
    def buffer(s, data):
        """a buffer holding data (one channel), loaded before time 0"""
        bn = len(s.bufs); path = os.path.join(s.dir, 'buf%d_%d.wav' % (os.getpid(), bn)); wavwrite(path, data)
        s.bufs.append(path); s.at(0.0, '/b_allocRead', bn, path); return bn
    def render(s, out, dur, seed=None, gtr=False):
        head = []
        head.append(msg('/g_new', 1, 0, 0))
        if seed is not None: head.append(msg('/s_new', 'oneSeed', 999, 0, 0, 'seed', int(seed)))
        if gtr: head.append(msg('/c_setn', GTR, 31, *([0.0] * 17 + [-1000.0] + [0.0] * 13)))
        for b, ch, n in getattr(s, 'taps', []):
            s.at(0.0, '/s_new', 'oneTap%d' % n, s.nextid, 1, 1, 'in', b, 'out', ch); s.nextid += 1
        s.at(dur, '/c_set', 0, 0)
        ev = sorted(s.ev, key=lambda e: (e[0], e[1]))
        osc = out + '.osc'
        with open(osc, 'wb') as f:
            b = bundle(0.0, head); f.write(struct.pack('>i', len(b)) + b)
            for t, _, m in ev:
                b = bundle(t, [m]); f.write(struct.pack('>i', len(b)) + b)
        E = SC + '/Extensions/'
        cmd = [SC + '/Scsynth/bin/scsynth', '-N', osc, '_', out, str(SR), 'WAV', 'float', '-o', str(s.nout), '-a', '4096', '-c', '4096',
               '-U', SC + '/Scsynth/bin/plugins:' + E + 'OceanodePrimitives:' + E + 'OceanodeAnalog:' + E + 'Oceanode', '-m', '262144']
        env = dict(os.environ); env['SC_SYNTHDEF_PATH'] = WORK + '/defs'
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=1800, env=env)
        bad = [l for l in (r.stdout + r.stderr).split('\n') if ('FAIL' in l or 'rror' in l or 'not found' in l)]
        if bad: print('scsynth:', bad[:5])
        x = wavread(out)
        for p in [osc] + s.bufs:
            try: os.remove(p)
            except OSError: pass
        return x

def st(t): return t - (T0 - LEAD)          # song seconds -> render seconds

def tmp(name):
    d = os.path.join(WORK, 'tmp'); os.makedirs(d, exist_ok=True); return os.path.join(d, '%s_%d.wav' % (name, os.getpid()))

# ------------------------------------------------------------------ notes (REAPER model)
def notes_of(idx):
    import model
    cache = os.path.join(WORK, 'notes.json')
    if os.path.exists(cache): return [tuple(n) for n in json.load(open(cache))[str(idx)]]
    sys.path.insert(0, R_SGD)
    M, TS = model.build(os.path.join(WORK, 'mpresets'))
    d = {str(i): [list(n) for n in TS[i - 1]['notes']] for i in (3, 4, 5)}
    json.dump(d, open(cache, 'w')); return [tuple(n) for n in d[str(idx)]]
R_SGD = '/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust'
sys.path.insert(0, R_SGD)

def voicing(notes, voices):
    """computePianoVoicing (ofxOceanodeTimelineEvaluation.cpp) for non-overlapping or overlapping notes: the free slot free the
    longest, else steal the oldest. Returns slot per note and the (possibly shortened) ends."""
    order = sorted(range(len(notes)), key=lambda i: (notes[i][0], notes[i][2]))
    cur = [-1] * voices; since = [-np.inf] * voices; slot = [-1] * len(notes); end = [n[1] for n in notes]; regap = [0] * len(notes)
    for n in order:
        a = notes[n][0]; ch = -1
        for sl in range(voices):
            free = cur[sl] < 0 or end[cur[sl]] <= a + 1e-9
            if not free: continue
            sn = since[sl] if cur[sl] < 0 else end[cur[sl]]
            best = 0 if ch < 0 else (since[ch] if cur[ch] < 0 else end[cur[ch]])
            if ch < 0 or sn < best - 1e-9: ch = sl
        if ch < 0: ch = min(range(voices), key=lambda sl: notes[cur[sl]][0])
        p = cur[ch]
        if p >= 0:
            if end[p] > a: end[p] = max(notes[p][0], a)
            if end[p] >= a - 1e-9: regap[n] = 1
            since[ch] = end[p]
        cur[ch] = n; slot[n] = ch
    return slot, end, regap

def lane_events(notes, voices, lead_pitch=0.0, lead_vel=0.0):
    """What a Piano Roll lane writes to its Pitch / Velocity / Gate bindings (vector, one value per voice):
    list of (time, role, vector). Pitch and velocity hold the slot's last opened note; the gate is 1 while it sounds.
    lead_*: the live scheduler's preparation (pitch 2 ms, velocity 1 ms before the gate); 0 = Render Audio (all on one instant)."""
    slot, end, regap = voicing(notes, voices)
    first = {}
    for i in sorted(range(len(notes)), key=lambda i: notes[i][0]):
        first.setdefault(slot[i], i)
    pitch = [float(notes[first.get(s, 0)][2]) for s in range(voices)]
    vel = [float(notes[first.get(s, 0)][3]) for s in range(voices)]
    gate = [0.0] * voices
    ev = [(-1.0, 'pitch', list(pitch)), (-1.0, 'vel', list(vel)), (-1.0, 'gate', list(gate))]
    changes = []
    for i, (a, b, p, v) in enumerate(notes):
        changes.append((a, 1, i)); changes.append((end[i], 0, i))
    changes.sort(key=lambda c: (c[0], c[1]))
    for t, on, i in changes:
        s = slot[i]
        if on:
            pitch[s] = float(notes[i][2]); vel[s] = float(notes[i][3]); gate[s] = 1.0
            ev.append((t - lead_pitch, 'pitch', list(pitch))); ev.append((t - lead_vel, 'vel', list(vel))); ev.append((t, 'gate', list(gate)))
        else:
            gate[s] = 0.0; ev.append((t, 'gate', list(gate)))
    return ev, slot
