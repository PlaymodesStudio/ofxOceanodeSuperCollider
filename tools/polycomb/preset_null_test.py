#!/usr/bin/env python3
"""PolycombBox preset null test: do existing presets sound the same with a new build of the SynthDefs?

    python3 tools/polycomb/preset_null_test.py --candidate DIR            # installed builds against DIR
    python3 tools/polycomb/preset_null_test.py --self-test                # prove the harness itself
    python3 tools/polycomb/preset_null_test.py --candidate DIR --every 5 --name MOVING --dur 8

Each preset (every filled slot of the app's nodeSnapshots/PolyComb/banks/*.json, every Presets/*.json) is rendered
offline (scsynth -N) twice: with the SynthDefs the app has installed, and with the same SynthDefs except those that
DIR holds a build of (any *.scsyndef in DIR replaces the installed one of that name). The score is the same for
both, so every difference in the audio comes from the builds. Reported per preset: the peak of the render and the
largest sample difference; 0 means sample-identical.

The score drives the synths as the node does (scPolyComb.cpp, scModulation.cpp), read README.md "Preset null
test" for what is and is not covered. In short: the whole voice (gate, amp envelope, pitch maps, FM, oscillators,
filters, resonator, ring modulator, shaper, sub, tremolo), the spreader, the LFOs / envelopes / routing matrix /
Delta, and the effect stages, built in the node's groups and order with its bus layout and creation arguments.

Repeatable renders: scsynth seeds its random generator from the clock on each run. A one-block synth seeds it at
time 0 (RandSeed) and the instrument is created a few blocks later, so two runs draw the same numbers
(--no-seed shows what happens without it).
"""
import argparse, array, hashlib, json, math, os, pathlib, random, struct, subprocess, sys, tempfile, time
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parents[2]
DATA = pathlib.Path(os.environ.get('OCEANAUDIO_DATA', os.path.expanduser(
    '~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')))
SC = DATA / 'Supercollider'
INSTALLED = [SC / 'Synthdefs/Defaults/PolyComb', SC / 'Synthdefs/Defaults/Modulation', SC / 'Synthdefs/Defaults/MixerPro']
SNAPSHOTS = DATA / 'nodeSnapshots/PolyComb'
SR = 44100
W = 32                                    # scPolyComb::W: every voice bus is this wide
NUM_TARGETS = 14
MAX_LFOS, MAX_ENVS, MAX_EXT = 8, 4, 8
SRC_ENV, SRC_VEL, SRC_RND, SRC_EXT, SRC_VOICE, SRC_DELTA = 8, 12, 13, 14, 22, 23
ALL_SOURCES = 24
TARGET_RANGE = [48, 1, 31.9375, 135, 1, 48, 2.2, 1, 1, 135, 30, 0.98, 1, 1]      # kTargetRange
TARGET_LEGACY = [24, 1, 4, 48, 1, 24, 1, 1, 1, 48, 10, 0.5, 1, 1]                # kTargetLegacy
OSCS = [('PCOscSaw', 'Saw'), ('PCOscTri', 'Tri'), ('PCOscPulse', 'Pulse'), ('PCOscSine', 'Sine'), ('PCOscSSaw', 'SuperSaw'),
        ('PCOscWhite', 'White'), ('PCOscPink', 'Pink'), ('PCOscDust', 'Dust'), ('PCOscImp', 'Impulse')]
# Resonator Model -> the comb's SynthDef (scPolyComb::updateParts)
COMB_DEFS = ['PCCombR', 'PCCombTwo', 'PCCombColor']
# bus layout of the render (the node allocates them; any free buses do)
A_GATE, A_ENV, A_FM, A_OSC, A_VOICE, A_INS, A_FX = 64, 96, 128, 160, 192, 224, 448     # audio (A_INS: 5 x W, A_FX: 5 x 16)
K_NOTE, K_VIS, K_SRC, K_MOD = 100, 300, 1000, 2000                                     # control
G_ROOT = 100
SLOTS = ['Gate', 'Src', 'Route', 'Pitch', 'Fm', 'Osc', 'Filter', 'Comb', 'Ring', 'Post', 'Shaper', 'Amp', 'Sub', 'Spread',
         'Comp', 'Eq', 'Blur', 'Echo', 'Rvb']
GROUP = {name: G_ROOT + 1 + i for i, name in enumerate(SLOTS)}


# ── OSC (scalars, strings, blobs and the '[' ']' arrays /s_new takes for array controls) ─────────────────────────
def _pad(b): return b + b'\0' * ((4 - len(b) % 4) % 4)
def _str(x): return _pad(x.encode() + b'\0')
def msg(addr, *args):
    tags, data = ',', b''
    def put(a):
        nonlocal tags, data
        if isinstance(a, bool): a = int(a)
        if isinstance(a, int): tags += 'i'; data += struct.pack('>i', a)
        elif isinstance(a, float): tags += 'f'; data += struct.pack('>f', a)
        elif isinstance(a, str): tags += 's'; data += _str(a)
        elif isinstance(a, (bytes, bytearray)): tags += 'b'; data += struct.pack('>i', len(a)) + _pad(bytes(a))
        elif isinstance(a, (list, tuple)):
            tags += '['
            for x in a: put(float(x))
            tags += ']'
        else: raise TypeError(a)
    for a in args: put(a)
    return _str(addr) + _str(tags) + data
def bundle(t, msgs):
    b = b'#bundle\0' + struct.pack('>Q', int(round(t * 2 ** 32)))
    for m in msgs: b += struct.pack('>i', len(m)) + m
    return b


# ── the presets ──────────────────────────────────────────────────────────────────────────────────────────────────
def presets():
    """(label, snapshot) of every filled bank slot and named preset, in a stable order."""
    out = []
    for f in sorted((SNAPSHOTS / 'banks').glob('*.json')):
        for i, s in enumerate(json.loads(f.read_text()).get('slots', [])):
            if isinstance(s, dict) and isinstance(s.get('controls'), dict):
                out.append(('%s #%d %s' % (f.stem, i + 1, s.get('name', '')), s))
    for f in sorted((SNAPSHOTS / 'Presets').glob('*.json')):
        s = json.loads(f.read_text())
        if isinstance(s, dict) and isinstance(s.get('controls'), dict): out.append(('Presets/' + f.stem, s))
    return out


def helper():
    """The native helper (the node's own migration and pitch-map headers), built on first use."""
    build = pathlib.Path(tempfile.gettempdir()) / 'polycomb-preset-null'
    build.mkdir(exist_ok=True)
    exe = build / 'helper'
    sources = [ROOT / 'tools/polycomb/preset_null_helper.cpp', ROOT / 'src/nodes/boxSynths/polyComb/scPolyCombMigration.h',
               ROOT / 'src/nodes/boxSynths/polyComb/scPolyCombPitchMap.h', ROOT / 'src/nodes/boxSynths/polyComb/scPolyCombControlSteps.h',
               ROOT / 'src/audio/scMorphWave.h']
    if not exe.exists() or any(p.stat().st_mtime > exe.stat().st_mtime for p in sources):
        subprocess.run(['c++', '-std=c++17', '-O2', '-I' + str(ROOT / 'src'), '-I' + str(ROOT.parent.parent / 'libs/json/include'),
                        str(sources[0]), '-o', str(exe)], check=True)
    return exe


def prepare(snaps, voices, note):
    """Each snapshot through the node's recall arithmetic: migrated controls, map pitches, scramble order."""
    jobs = []
    for _, s in snaps:
        c = dict(s['controls'])
        if 'Drone' not in c:                       # scDroneMode::migrated
            old = c.get('Gate_Mode', c.get('Env_Mode', 0))
            c['Drone'] = old == 2
        n = s.get('voices') if isinstance(s.get('voices'), int) else voices
        jobs.append({'controls': c, 'voices': max(1, min(32, n)), 'pitch': float(note)})
    out = json.loads(subprocess.check_output([str(helper())], input=json.dumps(jobs).encode()))
    for job, o in zip(jobs, out): o['voices'] = job['voices']
    return out


# ── scModulation's LFO phases: ofxOceanode's baseIndexer (recomputeIndexs) ───────────────────────────────────────
def indexer(n, waves, norm, invert, sym, offset, quant, comb, modulo, shuffle, rand, rng):
    if n == 1: return [0.0]
    order = list(range(n)); rng.shuffle(order)          # the node shuffles with a random device: any order
    rorder = list(range(n)); rng.shuffle(rorder)
    randomized = list(range(n))
    if shuffle > 0:
        pos = [order[i] * shuffle + i * (1 - shuffle) for i in range(n)]
        randomized.sort(key=lambda a: pos[a])
    temp = []
    q = max(1, min(n, quant))
    while sym > q - 1: sym -= 1
    for i in range(n):
        index = int(i / (n / q))
        odd = int(index / (q // (sym + 1))) % 2 == 1
        veus = q // (sym + 1)
        index = veus - abs(((int(index / veus) % 2) * veus) - (index % veus))
        if q % 2 == 0: index += 1 if odd else 0
        elif sym > 0:
            index += 0 if invert > 0.5 else 1
            index %= q
        index = int(abs(((index % 2) * n * comb) - index))
        if shuffle > 0: index = randomized[index - 1] + 1
        f = float(index)
        if rand > 0: f = index * (1 - rand) + (rorder[index - 1] + 1) * rand
        f = invert * ((q / (sym + 1)) - f) + (1 - invert) * (f - 1.0)
        if modulo != n: f = math.fmod(f, modulo)
        div = n - 1 if norm else n
        if not norm: f += 0.5
        v = (f / div) * (waves * (n / q)) * (sym + 1)
        if v > 1:
            t = math.trunc(v)
            v -= (t - 1) if t == v else t
        temp.append(v)
    out = []
    for i in range(n):
        x = i - offset
        lo = int(math.floor(x)) % n; hi = int(math.ceil(x)) % n
        out.append(temp[lo] + (temp[hi] - temp[lo]) * (x - math.floor(x)))
    return out


def lfo_seed(seed, li):
    if seed == 0: return 1.0 + 97.0 * (li + 1)           # the node draws a fresh one: any fixed value here
    x = seed & 0xffffffff
    x ^= x >> 16; x = (x * 0x7feb352d) & 0xffffffff; x ^= x >> 15; x = (x * 0x846ca68b) & 0xffffffff; x ^= x >> 16
    return 1.0 + float(x & 0x7fffff) * (8191.0 / 8388607.0)


# ── the score of one preset ──────────────────────────────────────────────────────────────────────────────────────
def expand(v, n, fallback=0.0):
    if not isinstance(v, list): v = [v]
    if not v: return [fallback] * n
    return [float(x) for x in (list(v) + [v[-1]] * n)[:n]]


def score(prep, snap, opt):
    """The OSC messages that build the preset as scPolyComb::createAll does. Returns (events, def names, notes)."""
    c = prep['controls']; n = prep['voices']; C = opt['channels']; bpm = float(opt['bpm'])
    notes = []
    g = lambda k, d: c.get(k, d)
    def num(k, d):
        v = c.get(k, d)
        if isinstance(v, list): v = v[0] if v else d
        return float(v) if isinstance(v, (int, float, bool)) else float(d)
    on = lambda k, d=False: bool(c.get(k, d))
    vec = lambda k, d: expand(c.get(k, [d]), n, d)            # setVec / perVoice: the last value repeats
    fill = lambda k, d: [num(k, d)] * n                        # modulation.voiceValues: one value on every voice
    src = lambda s: K_SRC + s * W
    mod = lambda t: K_MOD + t * W
    defs, create = [], []
    nid = [1000]
    def synth(name, group, args, action=1):
        nid[0] += 1
        if name not in defs: defs.append(name)
        flat = []
        for k, v in args.items():
            flat += [k, v if isinstance(v, (list, tuple)) else (float(v) if not isinstance(v, int) or isinstance(v, bool) else v)]
        create.append(msg('/s_new', name, nid[0], action, group, *flat))
        if isinstance(opt.get('ids'), dict): opt['ids'][name] = nid[0]      # (for tests that address a part later)
        return nid[0]
    if on('Extra_Voices'): notes.append('Extra Voices is on: rendered without the voice pool')
    if any(isinstance(p, dict) and str(p.get('key', ''))[:1] != '@' for p in snap.get('params', []) or []):
        notes.append('"Modulate with" controls stay at their saved base value (the node moves them from C++)')

    # ── the shared modulation (scModulation::create): sources, then routes ──
    lfos = max(1, min(MAX_LFOS, int(snap.get('lfos', 2)))); envs = max(0, min(MAX_ENVS, int(snap.get('envs', 1))))
    exts = max(0, min(MAX_EXT, int(snap.get('exts', 2))))
    bps = max(1.0, bpm) / 60.0
    rng = random.Random(opt['seed'])
    for li in range(lfos):
        L = 'LFO%d_' % (li + 1)
        model = int(num(L + 'Model', 1))
        if on(L + 'Ramp'): notes.append('LFO %d is a Ramp: rendered as an LFO' % (li + 1))
        if on(L + 'Transport'): notes.append('LFO %d follows the transport: rendered free-running' % (li + 1))
        sync = on(L + 'Sync', True)
        hz = expand(g(L + 'Beats', [float(1 << min(li, 4))]) if sync else g(L + 'Hz', [1.0]), n, 1.0)
        if sync: hz = [bps / max(v, 0.001) for v in hz]
        sh = expand(g(L + 'S&H', [0.0]), n, 0.0)
        if sync: sh = [v * bps for v in sh]
        held = model == 0
        qmax = 32
        quant = int(num(L + 'Quantize', qmax)); modulo = int(num(L + 'Modulo', qmax))
        phases = indexer(n, num(L + 'Spread', 1.0), on(L + 'Normalize'), num(L + 'Invert', 0.0),
                         min(int(num(L + 'Symmetry', 0)), n // 2), num(L + 'Offset', 0.0),
                         n if quant >= qmax else max(1, min(n, quant)), num(L + 'Combination', 0.0),
                         n if modulo >= qmax else max(1, min(n, modulo)), num(L + 'Shuffle', 0.0), num(L + 'Random', 0.0), rng)
        if on(L + 'Random_Same') and model == 3: notes.append('LFO %d Random Same: per-voice offsets not unwrapped' % (li + 1))
        weights = [0.0] * 6; weights[5 if held else 2 if model == 3 else 1 if model == 2 else 0] = 1.0
        damp = [1.0] * n
        if on(L + 'Damp'):
            k = 0.999 * max(-1.0, min(1.0, num(L + 'Damp_Curve', 0.0))); a = 2 * k / (1 - k)
            for v in range(n):
                d = 1.0 - v / n; dp = d * (1 + a) / max(1e-6, 1 + a * abs(d))
                damp[v] = 1.0 - dp if on(L + 'Damp_Invert') else dp
        hv = lambda key, d, heldValue: [heldValue] * n if held else vec(key, d)
        zero = [0.0] * n
        synth('ModLfoX%d' % n, GROUP['Src'], {
            'transport': 0.0, 'transportbus': 0.0, 'repeatloop': 1.0 if on(L + 'Random_Repeat_Loop') or int(num(L + 'Seed', 0)) > 0 else 0.0,
            'cpb': [x * 60.0 / max(1.0, bpm) for x in hz], 'shcpb': [x * 60.0 / max(1.0, bpm) for x in sh],
            'out': src(li), 'voffset': 0.0, 'freq': zero if held else hz, 'sh': zero if held else sh,
            'freqdetune': zero if held else vec(L + 'Detune', 0.0),
            'initphase': num(L + 'Value', 0.0) * 0.5 if held else num(L + 'Phase', 0.0),
            'round': hv(L + 'Round', 0.5, 0.0), 'skew': hv(L + 'Skew', 0.0, 0.0), 'pw': hv(L + 'Width', 0.5, 0.5),
            'centered': 1.0 if held or on(L + 'Centered', True) else 0.0,
            'gain': hv(L + 'Gain', 1.0, 1.0), 'pow': hv(L + 'Pow', 0.0, 0.0), 'bipow': hv(L + 'BiPow', 0.0, 0.0),
            'noise': 1.0 if (not held and model == 2) else 0.0, 'shglide': num(L + 'S&H_Glide', 0.0),
            'nscale': num(L + 'Noise_Scale', 1.0), 'seed': lfo_seed(int(num(L + 'Seed', 0)), li),
            'phoff': zero if held else phases, 'reset': 0.0, 'gate': float(A_GATE),
            'trigmode': float(int(num(L + 'Trigger_Mode', 0))), 'restartsec': num(L + 'Restart_Beats', 0.0) * 60.0 / max(1.0, bpm),
            'phasepower': num(L + 'Ramp_Power', 1.0), 'rtype': 0.0 if held else (1.0 if model == 3 else 0.0),
            'steps': 0.0 if held else float(int(num(L + 'Steps', 0))), 'rsmooth': num(L + 'Random_Smooth', 0.0),
            'rshare': 1.0 if on(L + 'Random_Same') else 0.0, 'hold': 1.0 if held else 0.0, 'modeweights': weights,
            'manualvalue': num(L + 'Value', 0.0), 'smooth': num(L + 'Smooth', 0.0),
            'wander': 0.0 if held else num(L + 'Wander', 0.0), 'wanderrate': num(L + 'Wander_Rate', 0.5), 'vgain': damp})
    for e in range(envs):
        E = 'Env%d_' % (e + 1)
        ts = 60.0 / max(1.0, bpm) if on(E + 'Beats') else 1.0
        f = lambda v: [float(v)] * n
        synth('ModEnv%d' % n, GROUP['Src'], {
            'gate': A_GATE, 'out': src(SRC_ENV + e), 'atk': f(num(E + 'Attack', 0.01) * ts), 'dec': f(num(E + 'Decay', 0.5) * ts),
            'sus': f(num(E + 'Sustain', 0.0)), 'rel': f(num(E + 'Release', 0.5) * ts),
            'delay': f(num(E + 'Delay', 0.0) * ts), 'hold': f(num(E + 'Hold', 0.0) * ts),
            'cA': f(num(E + 'Attack_Curve', -4.0)), 'cD': f(num(E + 'Decay_Curve', -4.0)), 'cR': f(num(E + 'Release_Curve', -4.0)),
            'velbus': src(SRC_VEL), 'veltrack': num(E + 'Vel', 0.0)})
    # the routing matrix (applyState: resized, older ranges rescaled; loadParamsJson: the cells' polarity)
    matrix = [float(x) for x in snap.get('matrix', [])]
    matrix = (matrix + [0.0] * (ALL_SOURCES * NUM_TARGETS))[:ALL_SOURCES * NUM_TARGETS]
    params = snap.get('params') if isinstance(snap.get('params'), list) else []
    if not any(isinstance(p, dict) and p.get('key') == '@span' for p in params):
        for t in range(NUM_TARGETS):
            if TARGET_LEGACY[t] != TARGET_RANGE[t]:
                k = TARGET_LEGACY[t] / TARGET_RANGE[t]
                for s in range(ALL_SOURCES): matrix[s * NUM_TARGETS + t] = max(-1.0, min(1.0, matrix[s * NUM_TARGETS + t] * k))
    bipolar = [0] * (ALL_SOURCES * NUM_TARGETS)
    for s in range(MAX_LFOS):
        for t in range(NUM_TARGETS):
            if abs(matrix[s * NUM_TARGETS + t]) > 1e-4: bipolar[s * NUM_TARGETS + t] = 1
    for p in params:
        if isinstance(p, dict) and p.get('key') == '@routes':
            bipolar = [0] * len(bipolar)
            for i in p.get('bipolar', []) or []:
                if isinstance(i, int) and 0 <= i < len(bipolar): bipolar[i] = 1
    used = lambda s: (s < lfos if s < MAX_LFOS else (s - SRC_ENV) < envs if s < SRC_VEL else True if s in (SRC_VEL, SRC_RND)
                      else (s - SRC_EXT) < exts if s < SRC_VOICE else n > 1 if s == SRC_VOICE else True)
    routes = []
    for s in range(ALL_SOURCES):
        for t in range(NUM_TARGETS):
            amount = matrix[s * NUM_TARGETS + t]
            if used(s) and abs(amount) > 1e-4:
                routes.append({'src': src(s), 'out': mod(t), 'bipolar': 1.0 if s < MAX_LFOS and bipolar[s * NUM_TARGETS + t] else 0.0,
                               'scale': float(TARGET_RANGE[t]), 'amount': amount, 'decor': 1.0 if s == SRC_RND else 0.0,
                               'salt': t * 7.31 + 1.0})
    for r in routes: synth('ModRoute%d' % n, GROUP['Route'], r)

    # ── the voice (scPolyComb::createAll, updateParts) ──
    drone = on('Drone')
    gate = synth('ModGate%d' % n, GROUP['Gate'], {'gate': [0.0] * n, 'drone': 1.0 if drone else 0.0, 'velocity': [1.0] * n,
                 'out': A_GATE, 'vel': src(SRC_VEL), 'rnd': src(SRC_RND), 'gate_sel': 0.0, 'vel_sel': 0.0})
    synth('ModEnvAr%d' % n, GROUP['Src'], {'gate': A_GATE, 'out': K_VIS, 'aout': A_ENV,
          'atk': fill('Amp_Attack', 0.01), 'dec': fill('Amp_Decay', 0.3), 'sus': fill('Amp_Sustain', 0.8), 'rel': fill('Amp_Release', 1.0),
          'cA': fill('Amp_Attack_Curve', -4.0), 'cD': fill('Amp_Decay_Curve', -4.0), 'cR': fill('Amp_Release_Curve', -4.0)})
    internal = not on('Pitch_External', True)
    synth('PCPitch%d' % n, GROUP['Pitch'], {'pitch': prep['osc'], 'out': K_NOTE, 'mpitch': mod(0), 'pitch_sel': 0.0, 'gtrbus': -1,
          'pitch_k': -1.0, 'pitch_expand': 1.0 if on('Expand_Pitches') else 0.0, 'transpose': vec('Transpose', 0.0),
          'detune': vec('Detune', 0.0), 'glide': fill('Glide', 0.0), 'vibrate': fill('Vib_Rate', 5.0),
          'vibrand': fill('Vib_Rate_Random', 0.0), 'vibamt': fill('Vib_Amount', 0.0)})
    insert = {}                              # the inserts in use: name -> (def, group, args)
    def filt(prefix_on, model, typ, cut, res, key, cutdef, resdef, mcut, mres):
        if not on(prefix_on[0], prefix_on[1]): return None
        t = int(num(typ, 0)); m = int(num(model, 0))
        choice = (t, 0) if t < 4 else [(0, 1), (0, 2), (1, 1), (1, 2), (2, 1), (2, 2), (2, 3), (3, 2)][min(t, 11) - 4]   # filterChoice
        name = 'PCFilterR' if m == 1 else 'PCFilterSlopes' if t >= 4 else 'PCFilter'
        a = {'on': 1.0, 'note': K_NOTE, 'type': float(t if m == 1 else choice[0])}
        if t >= 4 and m != 1: a['slope'] = float(choice[1])
        a.update({'cutoff': vec(cut, cutdef), 'res': vec(res, resdef), 'keytrack': fill(key, 0.0), 'mcut': mcut, 'mres': mres})
        return name, a
    insert['Filter'] = filt(('Filter_On', True), 'Filter_Model', 'Filter_Type', 'Cutoff', 'Resonance', 'Key_Track', 100.0, 0.3, mod(3), mod(4))
    if on('Comb_On'):
        mapped = internal and on('Comb_Map_On')
        a = {'on': 1.0, 'note': K_NOTE, 'satlevel': fill('Comb_Sat_Level', 12.0)}
        if mapped:
            a['combmode'] = 1.0; a['combpitch'] = expand(prep['res'], n)
        else:
            a['combmode'] = 0.0 if internal else float(int(num('Comb_Mode', 0)))
            shift = num('Comb_Map_Transpose', 0.0) + num('Comb_Map_Fine_Tune', 0.0)
            a['combpitch'] = [x + shift for x in (expand([0.0], n) if internal else vec('Comb_Pitch', 0.0))]
        a.update({'combtranspose': vec('Comb_Transpose', 0.0), 'combdetune': vec('Comb_Detune', 0.0), 'combglide': fill('Comb_Glide', 0.0),
                  'combvibrate': fill('Comb_Vib_Rate', 5.0), 'combvibrand': fill('Comb_Vib_Rate_Random', 0.0),
                  'combvibamt': fill('Comb_Vib_Amount', 0.0), 'combfeed': vec('Comb_Feedback', 0.7), 'combtone': fill('Comb_Tone', 1.0),
                  'combdamp': fill('Comb_Damp', 0.0), 'combmix': vec('Comb_Mix', 1.0),
                  'combcolor': fill('Comb_Color', 8.0), 'combshelf': fill('Comb_Shelf', -0.5),
                  'mcpitch': mod(5), 'mcfb': mod(6), 'mcmix': mod(7)})
        model = max(0, min(len(COMB_DEFS) - 1, int(num('Resonator_Model', 0))))
        if model == 0: a.pop('combcolor'); a.pop('combshelf')        # (the node sends them; PCCombR has no such controls)
        insert['Comb'] = (COMB_DEFS[model], a)
    if on('Ring_On'):
        source = int(num('Ring_Pitch_Source', 1))
        fixed = 0.0 if source == 1 else 1.0
        pitches = expand(prep['res'], n) if source == 2 else vec('Ring_Pitch', 72.0)
        insert['Ring'] = ('PCRingR', {'on': 1.0, 'note': K_NOTE, 'ringmode': fixed, 'ringpitch': pitches,
                          'ringtranspose': vec('Ring_Transpose', 0.0), 'ringdetune': vec('Ring_Detune', 0.0), 'ringmix': vec('Ring_Mix', 1.0),
                          'ringratio': fill('Ring_Ratio', 1.0), 'ringwidth': fill('Ring_Width', 0.0), 'mrmix': mod(8)})
    insert['Post'] = filt(('Post_Filter_On', False), 'Post_Filter_Model', 'Post_Type', 'Post_Cutoff', 'Post_Resonance', 'Post_Key_Track',
                          130.0, 0.0, mod(9), mod(NUM_TARGETS))
    if on('Shaper_On'):
        insert['Shaper'] = ('PCShaper', {'on': 1.0, 'note': K_NOTE, 'drive': vec('Drive', 1.0), 'shapermix': vec('Shaper_Mix', 1.0), 'mdrive': mod(10)})
    # routeVoice: oscillators -> the running inserts, in order -> amp
    chain = [k for k in ('Filter', 'Comb', 'Ring', 'Post', 'Shaper') if insert.get(k)]
    source = A_OSC
    route = {}
    for i, k in enumerate(('Filter', 'Comb', 'Ring', 'Post', 'Shaper')):
        if k in chain:
            route[k] = (source, A_INS + i * W); source = A_INS + i * W
    master = float(opt['master'])
    synth('PCAmp%d' % n, GROUP['Amp'], {'env': A_ENV, 'gate': A_GATE, 'vel': src(SRC_VEL), 'velsens': fill('Vel_Sens', 0.5), 'level': master,
          'mamp': mod(12), 'tremrate': fill('Trem_Rate', 5.0), 'tremrand': fill('Trem_Rate_Random', 0.0),
          'tremdepth': fill('Trem_Depth', 0.0), 'tremround': fill('Trem_Roundness', 1.0), 'in': source, 'out': A_VOICE})
    # the effect stages in use, and where the spreader goes (routeChain)
    echo_delay = (max(0.005, min(4.0, num('Echo_Beats', 0.75) * 60.0 / max(1.0, bpm))) if on('Echo_Sync', True)
                  else max(0.005, min(4.0, num('Echo_Delay', 0.375))))
    clampf = lambda k, d, lo, hi: max(lo, min(hi, num(k, d)))
    stages = []
    if on('Comp_On'):
        stages.append(('mixerProComp%d' % C, 'Comp', {'threshold': num('Comp_Threshold', -18.0), 'ratio': num('Comp_Ratio', 3.0),
            'knee': num('Comp_Knee', 6.0), 'attack': num('Comp_Attack', 10.0), 'release': num('Comp_Release', 150.0),
            'makeup': num('Comp_Makeup', 0.0), 'automakeup': 1.0 if on('Comp_Auto_Makeup') else 0.0, 'rms': num('Comp_RMS', 0.0),
            'schpf': num('Comp_SC_HPF', 20.0), 'mix': num('Comp_Mix', 1.0), 'on': 1.0, 'grBus': float(K_VIS + 2 * W)}))
    if on('EQ_On'):
        a = {}
        bands = [('Low', 80.0, True), ('Lo_Mid', 250.0, False), ('Mid', 1000.0, False), ('Hi_Mid', 4000.0, False), ('High', 12000.0, True)]
        for b, (name, freq, shelf) in enumerate(bands):
            k = 'b%d' % (b + 1); gain = num('EQ_' + name, 0.0)
            a[k + 'gain'] = gain; a[k + 'freq'] = num('EQ_%s_Freq' % name, freq)
            shape = num('EQ_%s_%s' % (name, 'Slope' if shelf else 'Q'), 1.0)
            if shelf:                               # scEQEditor::safeShelfSlope
                A = 10 ** (gain / 40.0); kk = 1.0 - 1.9 / (A + 1.0 / A); s = max(0.01, shape)
                if kk > 0: s = min(s, 1.0 / kk)
                a[k + 'slope'] = 1.0 / s
            else: a[k + 'rq'] = 1.0 / max(0.01, shape)
        stages.append(('mixerProEQ%d' % C, 'Eq', a))
    if on('Blur_On'):
        stages.append(('PCBlur%d' % C, 'Blur', {'time': num('Blur_Time', 8.0), 'blur': num('Blur_Amount', 0.75), 'density': num('Blur_Density', 0.55),
            'spread': num('Blur_Spread', 1.0), 'hipass': num('Blur_Low_Cut', 20.0), 'lowpass': num('Blur_High_Cut', 20000.0),
            'mix': num('Blur_Mix', 0.5), 'on': 1.0}))
    if on('Echo_On'):
        if int(num('Echo_Model', 0)) == 1:
            stages.append(('PCEchoR%d' % C, 'Echo', {'delay': echo_delay, 'spread': num('Echo_Spread', 0.0), 'feed': clampf('Echo_Feed', 0.45, 0.0, 0.98),
                'hi': num('Echo_Hi', 6000.0), 'lo': num('Echo_Lo', 40.0), 'res': num('Echo_Res', 0.0), 'mix': clampf('Echo_Mix', 0.3, 0.0, 1.0), 'on': 1.0}))
        else:
            stages.append(('mixerProEcho%d' % C, 'Echo', {'delay': echo_delay, 'feed': clampf('Echo_Feed', 0.45, 0.0, 0.98),
                'cutoff': clampf('Echo_Cutoff', 84.0, 12.0, 130.0), 'resonance': clampf('Echo_Resonance', 0.2, 0.0, 0.9),
                'filtertype': float(max(0, min(3, int(num('Echo_Filter', 0))))), 'pingpong': clampf('Echo_Ping-pong', 0.5, 0.0, 1.0),
                'mix': clampf('Echo_Mix', 0.3, 0.0, 1.0), 'on': 1.0}))
    if on('Reverb_On'):
        stages.append(('mixerProRvb%d' % C, 'Rvb', {'mix': clampf('Reverb_Mix', 0.3, 0.0, 1.0), 'decay': max(0.05, num('Reverb_Decay', 3.0)),
            'size': clampf('Reverb_Size', 30.0, 0.0, 60.0), 'predelay': clampf('Reverb_Predelay', 20.0, 0.0, 500.0),
            'position': clampf('Reverb_Late', 0.8, 0.0, 1.0), 'spread': clampf('Reverb_Spread', 0.15, -1.0, 1.0),
            'lowpass': clampf('Reverb_Lowpass', 10000.0, 20.0, 20000.0), 'highdamp': clampf('Reverb_Hi_Damp', 6.0, 0.0, 60.0),
            'lowdamp': clampf('Reverb_Lo_Damp', 0.0, 0.0, 60.0), 'modfreq': clampf('Reverb_Mod_Rate', 0.2, 0.001, 20.0),
            'spin': clampf('Reverb_Spin', 1.0, 0.0, 20.0), 'wander': clampf('Reverb_Wander', 0.25, 0.0, 20.0), 'on': 1.0}))
    if opt['no_fx']: stages = []
    fx_in = {slot: A_FX + 16 * i for i, (_, slot, _) in enumerate(stages)}
    # the spreader: panPositions() (Placement, Spread, Spread Center, Pan; Speaker Layout is not in a snapshot: Ring)
    placement = int(num('Placement', 0)); width = num('Spread', 1.0); center = num('Spread_Center', 0.0)
    ring = C > 2
    if placement == 2: pan = expand(c.get('Pan', [0.5]), n, 0.5)
    else:
        pan = []
        for i in range(n):
            if placement == 1:
                ch = i % max(1, C); pan.append(0.5 if C <= 1 else ch / C if ring else ch / (C - 1))
            elif ring: pan.append(i / n * width + center * 0.5)
            else:
                t = i / (n - 1) if n > 1 else 0.5; pan.append(0.5 + (t - 0.5) * width + center * 0.5)
    wide = n > 16
    lanes = W if wide else 16
    synth(('PCSpreadWide%d' if wide else 'PolyCombSpread%d') % C, GROUP['Spread'], {'in': A_VOICE, 'voices': float(n), 'line': 0.0,
          'pan': expand(pan, lanes, 0.5), 'mpan': mod(13), 'vis': K_VIS + W, 'out': fx_in[stages[0][1]] if stages else 0})
    # updateParts: sub, FM, oscillators, inserts
    if on('Sub_On'):
        synth('PCSub%d' % n, GROUP['Sub'], {'pitch': [float(opt['note'])] * n, 'out': A_VOICE, 'gate': A_GATE, 'pitch_sel': 0.0, 'gtrbus': -1,
              'vis': K_VIS + 2 * W + 1, 'transpose': num('Sub_Transpose', -12.0) + num('Sub_Fine_Tune', 0.0), 'vibrate': num('Sub_Vib_Rate', 5.0),
              'vibamt': num('Sub_Vib_Amount', 0.0), 'vibrand': num('Sub_Vib_Rate_Random', 0.0), 'level': num('Sub_Level', 0.25), 'master': master,
              'vel': src(SRC_VEL), 'velsens': fill('Vel_Sens', 0.5), 'on': 1.0, 'atk': fill('Sub_Attack', 0.01), 'dec': fill('Sub_Decay', 0.5),
              'sus': fill('Sub_Sustain', 1.0), 'rel': fill('Sub_Release', 0.5), 'cA': fill('Sub_Attack_Curve', -4.0),
              'cD': fill('Sub_Decay_Curve', -4.0), 'cR': fill('Sub_Release_Curve', -4.0)})
    fm = on('FM_On')
    if fm:
        synth('PCFm%d' % n, GROUP['Fm'], {'note': K_NOTE, 'out': A_FM, 'mamt': mod(1), 'mratio': mod(2), 'fmamt': vec('FM_Amount', 0.2),
              'fmratio': vec('FM_Ratio', 1.0), 'fmfb': fill('FM_Feedback', 0.0)})
    for name, key in OSCS:
        if not any(v > 0.0001 for v in expand(c.get(key, [1.0 if key == 'Saw' else 0.0]), n)): continue
        a = {'note': K_NOTE, 'fm': A_FM, 'fmon': 1.0 if fm else 0.0, 'out': A_OSC, 'level': vec(key, 0.0), 'oscamp': vec('Osc_Amp', 0.5)}
        if key == 'Pulse': a['pw'] = vec('Pulse_Width', 0.5); a['mpw'] = mod(11)
        if key == 'SuperSaw': a['ssdetune'] = vec('SS_Detune', 0.5)
        if key == 'Dust': a['dustoct'] = fill('Dust_Density', 0.0)
        synth(name + str(n), GROUP['Osc'], a)
    for k in ('Filter', 'Comb', 'Ring', 'Post', 'Shaper'):
        if k not in chain: continue
        name, a = insert[k]
        a = dict(a); a['in'], a['out'] = route[k]
        synth(name + str(n), GROUP[k], a)
    # updateStages / routeChain: each stage into the next, the last onto the outputs
    for i, (name, slot, a) in enumerate(stages):
        a = dict(a); a['in'] = fx_in[slot]; a['out'] = fx_in[stages[i + 1][1]] if i + 1 < len(stages) else 0
        synth(name, GROUP[slot], a)
    # updateDelta: at the head of the routes, only while a route takes it
    if any(abs(matrix[SRC_DELTA * NUM_TARGETS + t]) > 1e-4 for t in range(NUM_TARGETS)):
        synth('PCDelta%d' % n, GROUP['Route'], {'a': src(max(0, min(MAX_LFOS - 1, int(num('Delta_LFO_A', 0))))),
              'b': src(max(0, min(MAX_LFOS - 1, int(num('Delta_LFO_B', 1))))), 'mixa': num('Delta_Mix_A', 0.0), 'mixb': num('Delta_Mix_B', 1.0),
              'window': num('Delta_Window', 1000.0), 'gain': num('Delta_Gain', 3.0), 'out': src(SRC_DELTA)}, action=0)

    dur = float(opt['dur']); t0 = 0.05; ton = 0.2; toff = max(ton + 0.5, dur - float(opt['release']))
    ev = []
    setup = [msg('/g_new', G_ROOT, 0, 0)] + [msg('/g_new', GROUP[s], 1, G_ROOT) for s in SLOTS]
    if not opt['no_seed']: setup.append(msg('/s_new', 'pcboxSeed', 999, 0, 0, 'seed', float(opt['seed'])))
    ev.append((0.0, setup))
    # writeSources: the Voice source (Ext values are not part of a snapshot: 0)
    voice = [(i / (n - 1) * 2.0 - 1.0) if n > 1 else 0.0 for i in range(n)] + [0.0] * (W - n)
    ev.append((t0, [msg('/c_setn', src(SRC_VOICE), W, *voice)] + create))
    ev.append((ton, [msg('/n_setn', gate, 'gate', n, *([1.0] * n))]))
    ev.append((toff, [msg('/n_setn', gate, 'gate', n, *([0.0] * n))]))
    for t, m in opt.get('extra') or []: ev.append((t, [m(opt.get('ids') or {}) if callable(m) else m]))
    ev.sort(key=lambda e: e[0])
    ev.append((dur, [msg('/g_freeAll', 0)]))
    ev.append((dur + 0.01, [msg('/c_set', 0, 0.0)]))
    return ev, defs, notes


# ── rendering ────────────────────────────────────────────────────────────────────────────────────────────────────
SEED_DEF = None
def seed_def(work):
    """pcboxSeed: SynthDef(\\pcboxSeed, { |seed| RandSeed.kr(Impulse.kr(0), seed); FreeSelf.kr(Impulse.kr(0)) }), compiled once."""
    global SEED_DEF
    if SEED_DEF is None:
        cache = pathlib.Path(tempfile.gettempdir()) / 'polycomb-preset-null' / 'pcboxSeed.scsyndef'
        if not cache.exists():
            sys.path.insert(0, str(ROOT / 'tools/polycomb'))
            import compile_candidate
            cache.parent.mkdir(exist_ok=True)
            scd = cache.parent / 'seed.scd'
            scd.write_text('SynthDef(\\pcboxSeed, { |seed = 1234| RandSeed.kr(Impulse.kr(0), seed); FreeSelf.kr(Impulse.kr(0)) })'
                           '.writeDefFile("%s");\n"PCBOX COMPILE DONE".postln;\n' % cache.parent)
            compile_candidate.sclang(cache.parent, scd)
        SEED_DEF = cache.read_bytes()
    return SEED_DEF


def find_def(name, folders):
    for f in folders:
        p = pathlib.Path(f) / (name + '.scsyndef')
        if p.exists(): return p
    return None


def plugin_path():
    ext = SC / 'Extensions'
    names = ['OceanodeAnalog', 'OceanodePrimitives', 'Oceanode', 'SC3plugins']
    return ':'.join([str(SC / 'Scsynth/bin/plugins')] + [str(ext / n) for n in names if (ext / n).exists()])


def render(events, defs, folders, out, channels, work):
    """Write the score, run scsynth -N, return (float32 samples as bytes, problems)."""
    problems = []
    load = [msg('/d_recv', seed_def(work))]
    for d in defs:
        p = find_def(d, folders)
        if p is None: problems.append('SynthDef %s not found' % d)
        else: load.append(msg('/d_recv', p.read_bytes()))
    osc = str(out) + '.osc'
    with open(osc, 'wb') as f:
        first = True
        for t, msgs in events:
            if first:                                   # the definitions one per bundle, before everything else
                for m in load:
                    b = bundle(0.0, [m]); f.write(struct.pack('>i', len(b)) + b)
                first = False
            b = bundle(t, msgs); f.write(struct.pack('>i', len(b)) + b)
    empty = pathlib.Path(work) / 'nodefs'; empty.mkdir(exist_ok=True)
    cmd = [str(SC / 'Scsynth/bin/scsynth'), '-N', osc, '_', str(out), str(SR), 'WAV', 'float', '-o', str(channels), '-i', '0',
           '-U', plugin_path(), '-m', '262144', '-a', '1024', '-c', '16384', '-n', '4096', '-w', '4096']
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=1800, env=dict(os.environ, SC_SYNTHDEF_PATH=str(empty)))
    log = r.stdout + r.stderr
    for l in log.split('\n'):
        if any(w in l for w in ('FAILURE', 'not found', 'not installed', 'rror', 'exceeded', 'too many')) and l.strip() not in problems:
            problems.append(l.strip())
    if r.returncode != 0: problems.append('scsynth exit %d' % r.returncode)
    try:
        b = pathlib.Path(out).read_bytes(); i = b.index(b'data'); data = b[i + 8:]
    except Exception as e:
        problems.append('no audio: %s' % e); data = b''
    for p in (osc, str(out)):
        try: os.remove(p)
        except OSError: pass
    return data, problems


def compare(a, b):
    """(peak of a, largest |a - b|, both the same bytes)."""
    fa = array.array('f'); fa.frombytes(a[:len(a) // 4 * 4])
    peak = max((abs(x) for x in fa), default=0.0)
    if a == b: return peak, 0.0, True
    fb = array.array('f'); fb.frombytes(b[:len(b) // 4 * 4])
    m = min(len(fa), len(fb))
    worst = 0.0
    for x, y in zip(fa[:m], fb[:m]):
        d = abs(x - y)
        if d > worst or d != d: worst = d if d == d else float('inf')
    if len(fa) != len(fb): worst = float('inf')
    return peak, worst, False


def run(selection, prepared, base_folders, cand_folders, opt, label='candidate'):
    work = pathlib.Path(opt['work']); work.mkdir(parents=True, exist_ok=True)
    seed_def(work)
    def one(i):
        name, snap = selection[i]
        ev, defs, notes = score(prepared[i], snap, opt)
        a, pa = render(ev, defs, base_folders, work / ('a%d.wav' % i), opt['channels'], work)
        b, pb = render(ev, defs, cand_folders, work / ('b%d.wav' % i), opt['channels'], work)
        peak, worst, same = compare(a, b)
        replaced = sorted(d for d in defs if find_def(d, cand_folders) != find_def(d, base_folders))
        return name, peak, worst, same, pa, pb, notes, replaced, prepared[i]['voices']
    results = []
    with ThreadPoolExecutor(max_workers=opt['jobs']) as pool:
        for r in pool.map(one, range(len(selection))):
            name, peak, worst, same, pa, pb, notes, replaced, voices = r
            results.append(r)
            flag = '' if not (pa or pb) else '   PROBLEM: ' + '; '.join((pa + pb)[:2])
            if not opt['quiet'] or worst > 0 or pa or pb:
                print('%-58s %2dv peak %8.4f  max |%s - installed| %-12g %s%s' % (
                    name[:58], voices, peak, label, worst, ('uses ' + ','.join(replaced)) if replaced and opt['verbose'] else '', flag), flush=True)
    return results


def summary(results, label):
    n = len(results)
    differing = [r for r in results if r[2] > 0]
    silent = [r for r in results if r[1] < 1e-6]
    broken = [r for r in results if r[4] or r[5]]
    touched = [r for r in results if r[7]]
    worst = max((r[2] for r in results), default=0.0)
    print('%s: %d presets, %d sample-identical, %d differ (largest difference %g); %d rendered with a build from the candidate folder(s); '
          '%d silent in the window; %d with scsynth problems' % (label, n, n - len(differing), len(differing), worst, len(touched), len(silent), len(broken)))
    return differing, silent, broken


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--candidate', action='append', default=[], help='folder of *.scsyndef builds under test (repeatable)')
    ap.add_argument('--baseline', action='append', default=[], help='folder(s) searched before the installed builds for the reference side')
    ap.add_argument('--every', type=int, default=1, help='every Nth preset')
    ap.add_argument('--offset', type=int, default=0)
    ap.add_argument('--name', action='append', default=[], help='only presets whose label contains this (repeatable)')
    ap.add_argument('--list', action='store_true', help='list the presets and stop')
    ap.add_argument('--dur', type=float, default=6.0, help='seconds rendered per preset')
    ap.add_argument('--release', type=float, default=2.0, help='the gate closes this long before the end')
    ap.add_argument('--note', type=float, default=60.0, help='the played Pitch')
    ap.add_argument('--bpm', type=float, default=120.0)
    ap.add_argument('--voices', type=int, default=16, help='Voices for a preset that saves none')
    ap.add_argument('--channels', type=int, default=2)
    ap.add_argument('--master', type=float, default=0.8)
    ap.add_argument('--seed', type=int, default=1234)
    ap.add_argument('--no-seed', dest='no_seed', action='store_true', help='leave the random generator unseeded (to see why it is seeded)')
    ap.add_argument('--no-fx', dest='no_fx', action='store_true', help='leave the effect stages out')
    ap.add_argument('--set', action='append', default=[], metavar='KEY=JSON', help='override a control on every preset, e.g. Resonator_Model=1')
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 4) - 2))
    ap.add_argument('--work', default=str(pathlib.Path(tempfile.gettempdir()) / 'polycomb-preset-null' / 'render'))
    ap.add_argument('--quiet', action='store_true', help='print only presets that differ or fail')
    ap.add_argument('--verbose', action='store_true')
    ap.add_argument('--self-test', dest='self_test', action='store_true',
                    help='installed against installed must be 0 everywhere; a deliberately altered PCCombR build must be detected')
    a = ap.parse_args()
    opt = vars(a)
    allp = presets()
    sel = [p for p in allp if not a.name or any(s.lower() in p[0].lower() for s in a.name)][a.offset::max(1, a.every)]
    if a.list:
        for name, s in sel: print(name)
        print(len(sel), 'of', len(allp)); return 0
    for kv in a.set:
        k, v = kv.split('=', 1)
        sel = [(name, dict(s, controls=dict(s['controls'], **{k: json.loads(v)}))) for name, s in sel]
    print('%d of %d presets; installed builds: %s' % (len(sel), len(allp), INSTALLED[0]), flush=True)
    prepared = prepare(sel, a.voices, a.note)
    base = [pathlib.Path(p) for p in a.baseline] + INSTALLED
    t = time.time()
    failed = False
    if a.self_test:
        print('── 1. installed against installed (the same builds twice): every preset must give 0 ──')
        d, silent, broken = summary(run(sel, prepared, base, base, opt, 'installed'), 'installed vs installed')
        failed |= bool(d) or bool(broken)
        print('── 2. a build of PCCombR with its output x 0.999 (-0.009 dB): every audible preset with the comb on must differ ──')
        sys.path.insert(0, str(ROOT / 'tools/polycomb'))
        import compile_candidate
        alt = pathlib.Path(a.work) / 'altered'
        src = alt / 'source'; src.mkdir(parents=True, exist_ok=True)
        text = (ROOT / 'synthdefs/Defaults/PolyComb/polyCombExtras.scd').read_text()
        needle = 'var wet = Sanitize.ar(ReaktorComb.ar(sig, fc, fb, level, mix, 1, damp));'
        assert text.count(needle) == 1, 'PCCombR changed: update the self-test'
        (src / 'polyCombExtras.scd').write_text(text.replace(needle, needle[:-1] + ' * 0.999;'))
        built = compile_candidate.compile_scripts(alt, src, ['polyCombExtras.scd'])
        only = alt / 'only'; only.mkdir(exist_ok=True)
        for p in built.glob('PCCombR*.scsyndef'): (only / p.name).write_bytes(p.read_bytes())
        res = run(sel, prepared, base, [only] + base, opt, 'altered')
        d, silent, broken = summary(res, 'altered PCCombR vs installed')
        # (a preset whose oscillators are at Osc Amp 0 feeds the comb silence: only its Sub sounds, past the comb)
        fed = [any(v > 0 for v in expand(p['controls'].get('Osc_Amp', [0.5]), 1)) for p in prepared]
        unfed = [r for r, f in zip(res, fed) if not f and r[1] >= 1e-6]
        missed = [r for r, f in zip(res, fed) if f and r[2] == 0 and r[1] >= 1e-6 and any(x.startswith('PCCombR') for x in r[7])]
        print('audible presets with Osc Amp 0 (the comb gets no signal, a change in it cannot be heard): %d, of which unchanged: %d' % (
            len(unfed), len([r for r in unfed if r[2] == 0])))
        print('audible presets feeding PCCombR that the altered build did not change: %d' % len(missed))
        for r in missed: print('   not detected:', r[0])
        failed |= bool(missed) or not d
        print('SELF-TEST', 'FAILED' if failed else 'PASSED', '(%.0f s)' % (time.time() - t))
        return 1 if failed else 0
    if not a.candidate:
        print('no --candidate: rendering the installed builds against themselves')
    cand = [pathlib.Path(p) for p in a.candidate] + INSTALLED
    names = sorted({p.name for f in a.candidate for p in pathlib.Path(f).glob('*.scsyndef')})
    inst = {p.name: p for f in INSTALLED for p in f.glob('*.scsyndef')}
    changed = [x for x in names if x not in inst or inst[x].read_bytes() != find_def(x[:-9], cand).read_bytes()]
    print('candidate: %d builds, %d of them not byte-identical to an installed build (%d new names)' % (
        len(names), len(changed), len([x for x in names if x not in inst])), flush=True)
    res = run(sel, prepared, base, cand, opt)
    d, silent, broken = summary(res, 'candidate vs installed')
    if silent: print('silent in the window (prove nothing; try --dur / --release):', ', '.join(r[0] for r in silent[:8]), '...' if len(silent) > 8 else '')
    notes = {}
    for r in res:
        for note in r[6]: notes[note] = notes.get(note, 0) + 1
    for note, k in sorted(notes.items()): print('note (%d presets): %s' % (k, note))
    print('%.0f s' % (time.time() - t))
    return 1 if d or broken else 0


if __name__ == '__main__':
    sys.exit(main())
