#!/usr/bin/env python3
"""PolyCombBox and PolycombBetaBox offline, for comparing an imported preset with the ensemble.

    render_box(slots, work, ...)     bank slots of PolyCombBox played by the node's own SynthDefs (the installed
                                     builds), wired as scPolyComb.cpp wires them, one after another in one score
    render_beta(presets, work, ...)  PolycombBetaBox (the exact port of the ensemble: it stands in for Reaktor, which
                                     it matched within about 0.5 dB on the presets measured) with a preset's
                                     controls, followed by the Box effect stages when the preset has them
    measure(x, sr)                   level, octave bands, strongest pitches of a stretch of audio

The PolyCombBox side is an EMULATION of the node (its C++ sends are re-done here): what the node computes itself is
taken from its Python twins (the pitch maps: pitchmap.py) or re-done simply (LFO phase offsets: a plain ramp
across the voices; "Modulate" routes of the node's own controls are not played). It needs the app's installed
SynthDefs, scsynth and UGens (read only), numpy, and sclang for a three-line helper SynthDef (the random seed).
Everything is written under `work` (a scratch folder).
"""
import json
import math
import os
import pathlib
import shutil
import struct
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[1]
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import pitchmap          # noqa: E402

APP = pathlib.Path(os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data'))
SC = APP / 'Supercollider'
SR = 44100
W = 32                      # lanes per bus block here
TARGETS = 14
SPAN = [48, 1, 31.9375, 135, 1, 48, 2.2, 1, 1, 135, 30, 0.98, 1, 1]
SRC_VEL, SRC_RND, SRC_VOICE, SRC_DELTA, SRC_ENV = 12, 13, 22, 23, 8
EDGES = [20, 40, 80, 160, 320, 640, 1280, 2560, 5120, 10240, 20000]
# controls that are one value per voice in each SynthDef family (NamedControl arrays)
PER_VOICE = {
    'ModGate': ('gate', 'velocity'),
    'ModEnv': ('atk', 'dec', 'sus', 'rel', 'cA', 'cD', 'cR', 'delay', 'hold'),
    'ModLfoX': ('freq', 'sh', 'freqdetune', 'round', 'skew', 'pw', 'gain', 'pow', 'bipow', 'phoff', 'vgain', 'cpb', 'shcpb'),
    'PCPitch': ('pitch', 'transpose', 'detune', 'glide', 'vibrate', 'vibrand', 'vibamt'),
    'PCFm': ('fmamt', 'fmratio', 'fmfb'),
    'PCOsc': ('level', 'oscamp', 'pw', 'ssdetune', 'dustoct'),
    'PCFilter': ('cutoff', 'res', 'keytrack'),
    'PCComb': ('satlevel', 'combpitch', 'combtranspose', 'combdetune', 'combglide', 'combvibrate', 'combvibrand', 'combvibamt', 'combfeed',
               'combdamp', 'combmix', 'combcolor', 'combshelf'),
    'PCRingR': ('ringpitch', 'ringtranspose', 'ringdetune', 'ringmix', 'ringratio', 'ringwidth'),
    'PCAmp': ('velsens', 'tremrate', 'tremrand', 'tremdepth', 'tremround'),
    'PCSub': ('pitch', 'atk', 'dec', 'sus', 'rel', 'cA', 'cD', 'cR', 'velsens'),
}


# ── OSC score ──
def _pad(b):
    return b + b'\0' * ((4 - len(b) % 4) % 4)


def msg(addr, *args):
    tags, data = ',', b''
    for a in args:
        if isinstance(a, bool):
            a = int(a)
        if isinstance(a, int):
            tags += 'i'; data += struct.pack('>i', a)
        elif isinstance(a, float):
            tags += 'f'; data += struct.pack('>f', a)
        elif isinstance(a, str):
            tags += 's'; data += _pad(a.encode() + b'\0')
        else:
            tags += 'b'; data += struct.pack('>i', len(a)) + _pad(bytes(a))
    return _pad(addr.encode() + b'\0') + _pad(tags.encode() + b'\0') + data


def bundle(t, msgs):
    b = b'#bundle\0' + struct.pack('>Q', int(round(t * 2 ** 32)))
    for m in msgs:
        b += struct.pack('>i', len(m)) + m
    return b


class Score:
    def __init__(self):
        self.events = []

    def add(self, t, *m):
        self.events.append((t, len(self.events), msg(*m)))

    def synth(self, t, name, node, controls):
        flat = []
        for k, v in controls.items():
            if not isinstance(v, (list, tuple)):
                flat += [k, float(v)]
        self.add(t, '/s_new', name, node, 1, 1, *flat)
        for k, v in controls.items():
            if isinstance(v, (list, tuple)):
                self.add(t, '/n_setn', node, k, len(v), *[float(x) for x in v])

    def run(self, out, channels, dur, defs, work):
        self.add(dur, '/g_freeAll', 0)
        self.add(dur + 0.05, '/c_set', 0, 0)
        osc = str(out) + '.osc'
        with open(osc, 'wb') as f:
            for t, _, m in sorted(self.events, key=lambda e: (e[0], e[1])):
                b = bundle(t, [m])
                f.write(struct.pack('>i', len(b)) + b)
        ext = SC / 'Extensions'
        cmd = [str(SC / 'Scsynth/bin/scsynth'), '-N', osc, '_', str(out), str(SR), 'WAV', 'float', '-o', str(channels), '-i', '0',
               '-U', ':'.join(str(p) for p in (SC / 'Scsynth/bin/plugins', ext / 'OceanodeAnalog', ext / 'OceanodePrimitives', ext / 'Oceanode')),
               '-a', '2048', '-c', '16384', '-m', '524288', '-w', '4096', '-z', '64']
        env = dict(os.environ)
        env['SC_SYNTHDEF_PATH'] = str(defs)
        for attempt in range(3):       # (a server killed from outside, e.g. by another session's clean-up: again)
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=3600, env=env)
            if r.returncode >= 0:
                break
        (pathlib.Path(work) / 'server.log').write_text(r.stdout + r.stderr)
        bad = [line for line in (r.stdout + r.stderr).split('\n') if 'FAILURE' in line or 'rror' in line]
        if r.returncode != 0 or bad:
            raise RuntimeError('scsynth: %s' % (bad[:4] or r.returncode))
        return read_wav(out)


def read_wav(path):
    import numpy as np
    b = pathlib.Path(path).read_bytes()
    i = 12
    ch = 2
    while i < len(b):
        tag, size = b[i:i + 4], struct.unpack_from('<I', b, i + 4)[0]
        if tag == b'fmt ':
            ch = struct.unpack_from('<H', b, i + 10)[0]
        if tag == b'data':
            return np.frombuffer(b[i + 8:i + 8 + (size if size < len(b) else len(b) - i - 8)], '<f4').reshape(-1, ch)
        i += 8 + size + (size % 2)
    raise ValueError('no data chunk in %s' % path)


# ── the SynthDefs: a private copy of the installed builds, plus the seed helper ──
def defs_folder(work, channels, voices):
    """work/defs: the builds this render needs, copied from the application's data (never written there)."""
    d = pathlib.Path(work) / 'defs'
    d.mkdir(parents=True, exist_ok=True)
    wanted = []
    pc, mod, mix = SC / 'Synthdefs/Defaults/polyComb', SC / 'Synthdefs/Defaults/Modulation', SC / 'Synthdefs/Defaults/MixerPro'
    for n in sorted(set(voices)):
        wanted += [pc / ('%s%d.scsyndef' % (s, n)) for s in ('PCPitch', 'PCFm', 'PCOscSaw', 'PCOscTri', 'PCOscPulse', 'PCOscSine', 'PCOscSSaw',
                                                             'PCOscWhite', 'PCOscPink', 'PCOscDust', 'PCOscImp', 'PCFilterR', 'PCFilter',
                                                             'PCFilterSlopes', 'PCCombR', 'PCCombTwo', 'PCCombColor', 'PCRingR', 'PCAmp', 'PCSub', 'PCDelta')]
        wanted += [mod / ('%s%d.scsyndef' % (s, n)) for s in ('ModGate', 'ModEnv', 'ModEnvAr', 'ModLfoX', 'ModRoute')]
    c = channels
    wanted += [pc / ('PolyCombSpread%d.scsyndef' % c), pc / ('PCSpreadWide%d.scsyndef' % c), pc / ('PCEchoR%d.scsyndef' % c)]
    wanted += [mix / ('mixerPro%s%d.scsyndef' % (s, c)) for s in ('Comp', 'EQ', 'Echo', 'Rvb')]
    wanted += [SC / 'Synthdefs/Source/Special/PolycombBetaBox' / ('PolycombBetaBox%d.scsyndef' % c)]
    for src in wanted:
        if not src.exists():
            raise FileNotFoundError(src)
        dst = d / src.name
        if not dst.exists():
            shutil.copy2(src, dst)
    seed = d / 'pcSeed.scsyndef'
    if not seed.exists():
        scd = pathlib.Path(work) / 'seed.scd'
        scd.write_text('Archive.archiveDir="%s";\nSynthDef(\\pcSeed, { |seed = 1234| RandSeed.kr(Impulse.kr(0), seed); FreeSelf.kr(Impulse.kr(0)) }).writeDefFile("%s");\n0.exit;\n' % (work, d))
        cfg = pathlib.Path(work) / 'sclang.yaml'
        cfg.write_text('includePaths:\n    - %s/sclang/SCClassLibrary\nexcludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n' % ROOT)
        subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(cfg), str(scd)], capture_output=True, text=True, timeout=120)
        if not seed.exists():
            raise RuntimeError('sclang did not write the seed SynthDef')
    return d


# ── the effect stages (PolyCombBox's and polycombBetaBox's are the same SynthDefs and keys) ──
def stages(score, t, node, c, controls, source, channels, bpm):
    """Compressor -> EQ -> Echo -> Reverb as the nodes run them; returns (next node id, the bus the chain ends on)."""
    g = lambda k, d: controls.get(k, d)
    chain = []
    if g('Comp_On', False):
        chain.append(('mixerProComp%d' % channels, dict(threshold=g('Comp_Threshold', -18.0), ratio=g('Comp_Ratio', 3.0), knee=g('Comp_Knee', 6.0),
                                                        attack=g('Comp_Attack', 10.0), release=g('Comp_Release', 150.0), makeup=g('Comp_Makeup', 0.0),
                                                        automakeup=1.0 if g('Comp_Auto_Makeup', False) else 0.0, rms=g('Comp_RMS', 0.0),
                                                        schpf=g('Comp_SC_HPF', 20.0), mix=g('Comp_Mix', 1.0), on=1.0, grBus=15000.0)))
    if g('EQ_On', False):
        eq = {}
        for b, (name, d, shape) in enumerate((('Low', 80.0, 'Slope'), ('Lo_Mid', 250.0, 'Q'), ('Mid', 1000.0, 'Q'), ('Hi_Mid', 4000.0, 'Q'), ('High', 12000.0, 'Slope')), 1):
            gain = g('EQ_' + name, 0.0)
            eq['b%dgain' % b] = gain
            eq['b%dfreq' % b] = g('EQ_%s_Freq' % name, d)
            x = max(0.01, g('EQ_%s_%s' % (name, shape), 1.0))
            if shape == 'Slope':
                a = 10.0 ** (gain / 40.0)
                k = 1.0 - 1.9 / (a + 1.0 / a)
                if k > 0:
                    x = min(x, 1.0 / k)
                eq['b%dslope' % b] = 1.0 / x
            else:
                eq['b%drq' % b] = 1.0 / x
        chain.append(('mixerProEQ%d' % channels, eq))
    if g('Echo_On', False):
        delay = g('Echo_Beats', 0.75) * 60.0 / bpm if g('Echo_Sync', True) else g('Echo_Delay', 0.375)
        delay = max(0.005, min(4.0, delay))
        if int(g('Echo_Model', 0)) == 1:
            chain.append(('PCEchoR%d' % channels, dict(delay=delay, spread=g('Echo_Spread', 0.0), feed=min(0.98, g('Echo_Feed', 0.45)), hi=g('Echo_Hi', 6000.0),
                                                       lo=g('Echo_Lo', 40.0), res=g('Echo_Res', 0.0), mix=g('Echo_Mix', 0.3), on=1.0)))
        else:
            chain.append(('mixerProEcho%d' % channels, dict(delay=delay, feed=min(0.98, g('Echo_Feed', 0.45)), cutoff=g('Echo_Cutoff', 84.0),
                                                            resonance=g('Echo_Resonance', 0.2), filtertype=float(g('Echo_Filter', 0)),
                                                            pingpong=g('Echo_Ping-pong', 0.5), mix=g('Echo_Mix', 0.3), on=1.0)))
    if g('Reverb_On', False):
        chain.append(('mixerProRvb%d' % channels, dict(mix=g('Reverb_Mix', 0.3), decay=max(0.05, g('Reverb_Decay', 3.0)), size=g('Reverb_Size', 30.0),
                                                       predelay=g('Reverb_Predelay', 20.0), position=g('Reverb_Late', 0.8), spread=g('Reverb_Spread', 0.15),
                                                       lowpass=g('Reverb_Lowpass', 10000.0), highdamp=g('Reverb_Hi_Damp', 6.0), lowdamp=g('Reverb_Lo_Damp', 0.0),
                                                       modfreq=g('Reverb_Mod_Rate', 0.2), spin=g('Reverb_Spin', 1.0), wander=g('Reverb_Wander', 0.25), on=1.0)))
    bus = source
    for i, (name, args) in enumerate(chain):
        nxt = 0 if i == len(chain) - 1 else source + 64 * (i + 1)
        score.synth(t, name, node, dict(args, **{'in': bus, 'out': nxt}))
        node += 1
        bus = nxt
    return node, (0 if chain else source)


# ── PolyCombBox ──
def box_pitches(c, n, note):
    """(what PCPitch gets as \\pitch, the resonators' \\combmode and \\combpitch), as scPolyComb.cpp computes them."""
    def of(pre):
        m = dict(morph_geometry=True, first=c[pre + 'First'], interval=c[pre + 'Interval'], transpose=c[pre + 'Transpose'], bend=1.0, shape=0,
                 offset=c.get(pre + 'Fine_Tune', 0.0), mode=c[pre + 'Mode'], quantize=c[pre + 'Quantize'], root=c[pre + 'Root'],
                 tones=c[pre + 'Tones'], table=c[pre + 'Table'], harmonic_base=c[pre + 'Harmonic_Base'], span=c.get(pre + 'Span', 0.0),
                 degree_offset=c.get(pre + 'Degree_Offset', 0.0), skew=c.get(pre + 'Skew', -1.0), roundness=c.get(pre + 'Roundness', 0.0),
                 pulse_width=c.get(pre + 'PW', 0.5), pow=c.get(pre + 'Pow', 0.0), waves=c.get(pre + 'Num_Waves', 1.0),
                 octave_jump=c.get(pre + 'Octave_Jump', 1.0), invert=c.get(pre + 'Invert', False), symmetry=c.get(pre + 'Symmetry', 0),
                 comb=c.get(pre + 'Comb', 0.0), index_quantize=c.get(pre + 'Index_Quantize', 0.0), index_random=c.get(pre + 'Index_Random', 0.0),
                 seed=c.get(pre + 'Seed', 0), cycle_shift=c.get(pre + 'Cycle_Shift', 0))
        shift = [note - 60.0] * n
        in_scale = c.get('Pitch_Shift', 0) == 1
        notes = pitchmap.generate(m, n, shift if in_scale else None)
        return [max(0.0, min(135.0, p + (0.0 if in_scale else note - 60.0))) for p in notes]
    expand = lambda v: (list(v) * n)[:n] if len(v) < n else list(v[:n])
    if c.get('Pitch_External', True):
        osc = [float(note)] * n
        interval = [x + c['Comb_Map_Transpose'] + c.get('Comb_Map_Fine_Tune', 0.0) for x in expand(c['Comb_Pitch'])]
        return osc, float(c.get('Comb_Mode', 0)), interval
    osc = of('Osc_Map_')
    if c.get('Comb_Map_On', False):
        return osc, 1.0, of('Comb_Map_')
    return osc, 0.0, [c['Comb_Map_Transpose'] + c.get('Comb_Map_Fine_Tune', 0.0)] * n


def filter_choice(t):
    return (t, 0) if t < 4 else [(0, 1), (0, 2), (1, 1), (1, 2), (2, 1), (2, 2), (2, 3), (3, 2)][t - 4]


def box_synths(score, t, slot, note, velocity, channels, master, bpm, seed):
    """One slot's synths at time t, on group 1, in the node's order. Returns the gate synth's id."""
    c, n = slot['controls'], int(slot.get('voices', 16))
    v = lambda key, d=0.0: c.get(key, d)
    vec = lambda key, d=0.0: [float(x) for x in ((list(c.get(key, [d])) * n)[:n] if isinstance(c.get(key, [d]), list) else [c.get(key, d)] * n)]
    node = [1000]

    def synth(name, **args):
        # the per-voice controls of each SynthDef are arrays of n values: a single number is every voice's (the node
        # sends them so; a lone value in /s_new would set the first voice only)
        family = next(k for k in sorted(PER_VOICE, key=len, reverse=True) if name.startswith(k)) if any(name.startswith(k) for k in PER_VOICE) else None
        for key in (PER_VOICE.get(family) or ()):
            if key in args:
                x = args[key]
                args[key] = [float(y) for y in (list(x) * n)[:n]] if isinstance(x, (list, tuple)) else [float(x)] * n
        score.synth(t, name, node[0], args)
        node[0] += 1
        return node[0] - 1
    src = lambda s: 4000 + s * W            # control: the sources
    mod = lambda k: 6000 + k * W            # control: the targets' modulation
    A = dict(gate=200, env=240, fm=280, osc=320, flt=360, comb=400, ring=440, post=480, voice=520, fx=600)
    NOTE = 3000
    bps = bpm / 60.0
    score.add(t, '/c_fill', 3000, 13000, 0.0)
    score.add(t, '/s_new', 'pcSeed', 999, 1, 1, 'seed', float(seed))
    gate = synth('ModGate%d' % n, out=A['gate'], gate=[0.0] * n, velocity=[velocity] * n, vel=src(SRC_VEL), rnd=src(SRC_RND), drone=1.0 if v('Drone', False) else 0.0)
    synth('ModEnvAr%d' % n, gate=A['gate'], out=9000, aout=A['env'], atk=v('Amp_Attack', 0.01), dec=v('Amp_Decay', 0.3), sus=v('Amp_Sustain', 0.8),
          rel=v('Amp_Release', 1.0), cA=v('Amp_Attack_Curve', -4.0), cD=v('Amp_Decay_Curve', -4.0), cR=v('Amp_Release_Curve', -4.0))
    for li in range(int(slot.get('lfos', 4))):
        L = 'LFO%d_' % (li + 1)
        model = int(v(L + 'Model', 1))
        if model == 0:
            score.add(t, '/c_setn', src(li), n, *([float(v(L + 'Value', 0.0))] * n))
            continue
        spread = v(L + 'Spread', 1.0)
        order = list(range(n))
        if v(L + 'Invert', 0.0) > 0.5:
            order.reverse()
        modulo = int(v(L + 'Modulo', n))
        phoff = [((k % modulo if modulo < n else k) / n * spread) % 1.0 for k in order]
        rnd = v(L + 'Random', 0.0)
        if rnd > 0:
            import random
            r = random.Random(1000 + li)
            phoff = [(p + rnd * r.random()) % 1.0 for p in phoff]
        hz = [bps / max(0.01, b) for b in vec(L + 'Beats', 1.0)] if v(L + 'Sync', True) else vec(L + 'Hz', 1.0)
        weights = [0.0] * 6
        weights[2 if model == 3 else 1 if model == 2 else 0] = 1.0
        synth('ModLfoX%d' % n, out=src(li), voffset=0.0, freq=hz, sh=[0.0] * n, freqdetune=vec(L + 'Detune', 0.0), initphase=v(L + 'Phase', 0.0),
              round=vec(L + 'Round', 0.5), skew=vec(L + 'Skew', 0.0), pw=vec(L + 'Width', 0.5), centered=1.0 if v(L + 'Centered', True) else 0.0,
              gain=vec(L + 'Gain', 1.0), pow=vec(L + 'Pow', 0.0), bipow=vec(L + 'BiPow', 0.0), noise=1.0 if model == 2 else 0.0,
              shglide=v(L + 'S&H_Glide', 0.0), nscale=v(L + 'Noise_Scale', 1.0), seed=float(17 + li), phoff=phoff, gate=A['gate'], trigmode=0.0,
              rtype=1.0 if model == 3 else 0.0, steps=float(v(L + 'Steps', 0)), rsmooth=v(L + 'Random_Smooth', 0.0), rshare=0.0, hold=0.0,
              modeweights=weights, manualvalue=0.0, smooth=v(L + 'Smooth', 0.0), wander=0.0, vgain=[1.0] * n, transport=0.0)
    synth('ModEnv%d' % n, gate=A['gate'], out=src(SRC_ENV), atk=v('Env1_Attack', 0.01), dec=v('Env1_Decay', 0.5), sus=v('Env1_Sustain', 0.0),
          rel=v('Env1_Release', 0.5), cA=v('Env1_Attack_Curve', -4.0), cD=v('Env1_Decay_Curve', -4.0), cR=v('Env1_Release_Curve', -4.0),
          veltrack=v('Env1_Vel', 0.0), velbus=src(SRC_VEL))
    score.add(t, '/c_setn', src(SRC_VOICE), n, *[(i / (n - 1) * 2.0 - 1.0) if n > 1 else 0.0 for i in range(n)])
    matrix = list(slot.get('matrix', [])) + [0.0] * (24 * TARGETS)
    params = slot.get('params', [])
    full = any(isinstance(e, dict) and e.get('key') == '@span' for e in params)
    legacy = [24, 1, 4, 48, 1, 24, 1, 1, 1, 48, 10, 0.5, 1, 1]
    routes = next((e for e in params if isinstance(e, dict) and e.get('key') == '@routes'), None)
    bipolar = set(routes['bipolar']) if routes else {i for i in range(8 * TARGETS) if abs(matrix[i]) > 1e-4}
    if any(abs(matrix[SRC_DELTA * TARGETS + k]) > 1e-6 for k in range(TARGETS)):
        synth('PCDelta%d' % n, a=src(int(v('Delta_LFO_A', 0))), b=src(int(v('Delta_LFO_B', 1))), mixa=v('Delta_Mix_A', 0.0), mixb=v('Delta_Mix_B', 1.0),
              window=v('Delta_Window', 1000.0), gain=v('Delta_Gain', 3.0), out=src(SRC_DELTA))
    for s in range(24):
        for k in range(TARGETS):
            amount = matrix[s * TARGETS + k]
            if abs(amount) > 1e-6:
                amount = amount if full else max(-1.0, min(1.0, amount * legacy[k] / SPAN[k]))
                synth('ModRoute%d' % n, src=src(s), out=mod(k), amount=amount, scale=SPAN[k], bipolar=1.0 if (s * TARGETS + k) in bipolar else 0.0,
                      decor=1.0 if s == SRC_RND else 0.0, salt=k * 7.31 + 1.0)
    osc, combmode, combpitch = box_pitches(c, n, note)
    synth('PCPitch%d' % n, out=NOTE, mpitch=mod(0), pitch=osc, pitch_sel=0.0, gtrbus=-1.0, transpose=vec('Transpose'), detune=vec('Detune'),
          glide=v('Glide', 0.0), vibrate=v('Vib_Rate', 5.0), vibrand=v('Vib_Rate_Random', 0.0), vibamt=v('Vib_Amount', 0.0))
    if v('FM_On', False):
        synth('PCFm%d' % n, note=NOTE, out=A['fm'], mamt=mod(1), mratio=mod(2), fmamt=vec('FM_Amount', 0.2), fmratio=vec('FM_Ratio', 1.0), fmfb=v('FM_Feedback', 0.0))
    for name, key in (('Saw', 'Saw'), ('Tri', 'Tri'), ('Pulse', 'Pulse'), ('Sine', 'Sine'), ('SSaw', 'SuperSaw'), ('White', 'White'), ('Pink', 'Pink'), ('Dust', 'Dust'), ('Imp', 'Impulse')):
        if max(vec(key)) > 0:
            synth('PCOsc%s%d' % (name, n), note=NOTE, out=A['osc'], fm=A['fm'], fmon=1.0 if v('FM_On', False) else 0.0, level=vec(key), oscamp=vec('Osc_Amp', 0.5),
                  pw=vec('Pulse_Width', 0.5), mpw=mod(11), ssdetune=vec('SS_Detune', 0.5), dustoct=v('Dust_Density', 0.0))
    last = A['osc']

    def filt(prefix, on_key, type_key, model_key, cut_key, res_key, track_key, mcut, mres, out):
        nonlocal last
        if not v(on_key, False):
            return
        ftype, reaktor = int(v(type_key, 0)), int(v(model_key, 0)) == 1
        name = 'PCFilterR' if reaktor else 'PCFilterSlopes' if ftype >= 4 else 'PCFilter'
        synth('%s%d' % (name, n), note=NOTE, **{'in': last}, out=out, on=1.0, type=float(ftype if reaktor else filter_choice(ftype)[0]),
              slope=float(filter_choice(ftype)[1]), cutoff=vec(cut_key, 100.0), res=vec(res_key, 0.0), keytrack=v(track_key, 0.0), mcut=mcut, mres=mres)
        last = out
    filt('pre', 'Filter_On', 'Filter_Type', 'Filter_Model', 'Cutoff', 'Resonance', 'Key_Track', mod(3), mod(4), A['flt'])
    if v('Comb_On', False):
        model = int(v('Resonator_Model', 0))          # 0 Classic, 1 Comb2, 2 Color
        extra = dict(combcolor=v('Comb_Color', 8.0), combshelf=v('Comb_Shelf', -0.5)) if model else {}
        synth('%s%d' % (('PCCombR', 'PCCombTwo', 'PCCombColor')[model], n), **extra, satlevel=v('Comb_Sat_Level', 12.0), note=NOTE, **{'in': last}, out=A['comb'], on=1.0, combmode=combmode, combpitch=combpitch,
              combtranspose=vec('Comb_Transpose'), combdetune=vec('Comb_Detune'), combglide=v('Comb_Glide', 0.0), combvibrate=v('Comb_Vib_Rate', 5.0),
              combvibrand=v('Comb_Vib_Rate_Random', 0.0), combvibamt=v('Comb_Vib_Amount', 0.0), combfeed=vec('Comb_Feedback', 0.7),
              combdamp=v('Comb_Damp', 0.0), combmix=vec('Comb_Mix', 1.0), mcpitch=mod(5), mcfb=mod(6), mcmix=mod(7))
        last = A['comb']
    if v('Ring_On', False):
        fixed = 0.0 if int(v('Ring_Pitch_Source', 1)) == 1 else 1.0
        synth('PCRingR%d' % n, note=NOTE, **{'in': last}, out=A['ring'], on=1.0, ringmode=fixed, ringpitch=vec('Ring_Pitch', 72.0),
              ringtranspose=vec('Ring_Transpose'), ringdetune=vec('Ring_Detune'), ringmix=vec('Ring_Mix', 1.0), ringratio=v('Ring_Ratio', 1.0),
              ringwidth=v('Ring_Width', 0.0), mrmix=mod(8))
        last = A['ring']
    filt('post', 'Post_Filter_On', 'Post_Type', 'Post_Filter_Model', 'Post_Cutoff', 'Post_Resonance', 'Post_Key_Track', mod(9), mod(14), A['post'])
    synth('PCAmp%d' % n, **{'in': last}, out=A['voice'], env=A['env'], gate=A['gate'], vel=src(SRC_VEL), velsens=v('Vel_Sens', 0.5), level=master, mamp=mod(12),
          tremrate=v('Trem_Rate', 5.0), tremrand=v('Trem_Rate_Random', 0.0), tremdepth=v('Trem_Depth', 0.0), tremround=v('Trem_Roundness', 1.0))
    if v('Sub_On', False):
        synth('PCSub%d' % n, out=A['voice'], gate=A['gate'], vel=src(SRC_VEL), vis=9100, pitch=[float(note)] * n, pitch_sel=0.0, gtrbus=-1.0,
              transpose=v('Sub_Transpose', -12.0) + v('Sub_Fine_Tune', 0.0), level=v('Sub_Level', 0.25), master=master, velsens=v('Vel_Sens', 0.5), on=1.0,
              atk=v('Sub_Attack', 0.01), dec=v('Sub_Decay', 0.5), sus=v('Sub_Sustain', 1.0), rel=v('Sub_Release', 0.5),
              cA=v('Sub_Attack_Curve', -4.0), cD=v('Sub_Decay_Curve', -4.0), cR=v('Sub_Release_Curve', -4.0),
              vibrate=v('Sub_Vib_Rate', 5.0), vibamt=v('Sub_Vib_Amount', 0.0), vibrand=v('Sub_Vib_Rate_Random', 0.0))
    # the spreader: the node's pan list (Placement 2: the Pan vector; 0: evenly; 1: one voice per channel)
    place, layout, c2 = int(v('Placement', 0)), int(v('Speaker_Layout', 0)), channels
    ring = c2 > 2 and layout == 0
    if place == 2:
        pan = vec('Pan', 0.5)
    elif place == 1:
        pan = [0.5 if c2 <= 1 else ((i % c2) / c2 if ring else (i % c2) / (c2 - 1)) for i in range(n)]
    elif ring:
        pan = [i / n * v('Spread', 1.0) + v('Spread_Center', 0.0) * 0.5 for i in range(n)]
    else:
        pan = [0.5 + ((i / (n - 1) if n > 1 else 0.5) - 0.5) * v('Spread', 1.0) + v('Spread_Center', 0.0) * 0.5 for i in range(n)]
    wide = n > 16
    lanes = 32 if wide else 16
    fx_on = any(v(k, False) for k in ('Comp_On', 'EQ_On', 'Echo_On', 'Reverb_On'))
    synth(('PCSpreadWide%d' if wide else 'PolyCombSpread%d') % c2, **{'in': A['voice']}, out=A['fx'] if fx_on else 0, voices=float(n), mpan=mod(13), vis=9200,
          pan=(pan + [0.5] * lanes)[:lanes], line=float(layout))
    stages(score, t, node[0], c, c, A['fx'], channels, bpm)
    return gate


def render_box(slots, work, note=60, velocity=96 / 127.0, dur=12.0, hold=9.0, channels=2, master=0.8, bpm=80.0, seed=1234, name='box'):
    """-> [array (frames, channels) per slot]: each slot's note from its own time 0 (0.2 s of lead-in cut)."""
    work = pathlib.Path(work)
    work.mkdir(parents=True, exist_ok=True)
    defs = defs_folder(work, channels, [int(s.get('voices', 16)) for s in slots])
    score = Score()
    score.add(0.0, '/g_new', 1, 0, 0)
    for i, slot in enumerate(slots):
        t = i * dur + 0.05
        n = int(slot.get('voices', 16))
        gate = box_synths(score, t, slot, note, velocity, channels, master, bpm, seed)
        score.add(t + 0.15, '/n_setn', gate, 'gate', n, *([1.0] * n))
        score.add(t + 0.15 + hold, '/n_setn', gate, 'gate', n, *([0.0] * n))
        score.add(t + dur - 0.1, '/g_freeAll', 1)
    x = score.run(work / (name + '.wav'), channels, len(slots) * dur + 0.2, defs, work)
    return [x[int((i * dur + 0.2) * SR):int(((i + 1) * dur - 0.1) * SR)] for i in range(len(slots))]


# ── PolycombBetaBox ──
def render_beta(presets, work, note=60, velocity=96, dur=12.0, hold=9.0, channels=2, bpm=80.0, seed=1234, name='beta'):
    """presets: [dict(params {SynthDef control: value}, fx {Box effect key: value})] -> [array per preset].
    The SynthDef, then the Box's effect stages with the preset's keys (as the polycombBetaBox node runs them)."""
    work = pathlib.Path(work)
    work.mkdir(parents=True, exist_ok=True)
    defs = defs_folder(work, channels, [1])
    score = Score()
    score.add(0.0, '/g_new', 1, 0, 0)
    for i, p in enumerate(presets):
        t = i * dur + 0.05
        fx = p.get('fx') or {}
        fx_on = any(fx.get(k) for k in ('Comp_On', 'EQ_On', 'Echo_On', 'Reverb_On'))
        score.add(t, '/s_new', 'pcSeed', 999, 1, 1, 'seed', float(seed))
        args = ['out', 600 if fx_on else 0, 'gate', 0.0, 'pitch', float(note), 'bpm', float(bpm)]
        for k, x in p['params'].items():
            if k not in ('bpm', 'pitch', 'gate', 'out', 'velocity'):
                args += [k, float(x)]
        args += ['velocity', float(velocity)]
        score.add(t, '/s_new', 'PolycombBetaBox%d' % channels, 1000, 1, 1, *args)
        stages(score, t, 1001, fx, fx, 600, channels, bpm)
        score.add(t + 0.15, '/n_set', 1000, 'gate', 1.0)
        score.add(t + 0.15 + hold, '/n_set', 1000, 'gate', 0.0)
        score.add(t + dur - 0.1, '/g_freeAll', 1)
    x = score.run(work / (name + '.wav'), channels, len(presets) * dur + 0.2, defs, work)
    return [x[int((i * dur + 0.2) * SR):int(((i + 1) * dur - 0.1) * SR)] for i in range(len(presets))]


# ── measures ──
def level_db(x):
    import numpy as np
    return float(10 * np.log10((x.astype('float64') ** 2).mean() * x.shape[1] + 1e-30))


def bands_db(x, sr=SR):
    import numpy as np
    n = 1 << 14
    spec = np.zeros(n // 2 + 1)
    for ch in range(x.shape[1]):
        for i in range(0, len(x) - n, n // 2):
            spec += np.abs(np.fft.rfft(x[i:i + n, ch] * np.hanning(n))) ** 2
    f = np.fft.rfftfreq(n, 1 / sr)
    frames = max(1, (len(x) - n) // (n // 2)) * (n * 0.375) * n / 2      # per-frame window power: bands sum to the level
    return [float(10 * np.log10(spec[(f >= a) & (f < b)].sum() / frames + 1e-30)) for a, b in zip(EDGES[:-1], EDGES[1:])]


def peaks(x, sr=SR, count=8):
    """The strongest pitches: (MIDI pitch, dB) of the largest spectral peaks of the mono sum, 0.25 st apart at least."""
    import numpy as np
    m = x.sum(1).astype('float64')
    n = 1 << 16
    if len(m) < n:
        m = np.pad(m, (0, n - len(m)))
    spec = np.zeros(n // 2 + 1)
    for i in range(0, len(m) - n + 1, n // 2):
        spec += np.abs(np.fft.rfft(m[i:i + n] * np.hanning(n))) ** 2
    f = np.fft.rfftfreq(n, 1 / sr)
    lo = int(20 * n / sr)
    out = []
    idx = np.argsort(spec[lo:])[::-1] + lo
    for k in idx[:4000]:
        if 0 < k < len(spec) - 1 and spec[k] >= spec[k - 1] and spec[k] >= spec[k + 1]:
            p = 69 + 12 * math.log2(f[k] / 440.0)
            if all(abs(p - q) > 0.4 for q, _ in out):
                out.append((round(p, 2), round(10 * math.log10(spec[k] + 1e-30), 1)))
                if len(out) >= count:
                    break
    return out


def measure(x, sr=SR, start=1.5, end=8.5):
    s = x[int(start * sr):int(end * sr)]
    return dict(level=round(level_db(s), 2), bands=[round(b, 1) for b in bands_db(s, sr)], peaks=peaks(s, sr))
