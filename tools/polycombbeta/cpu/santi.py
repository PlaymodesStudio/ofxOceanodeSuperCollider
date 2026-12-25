#!/usr/bin/env python3
"""The six SANTI_1 sounds in beta_render.py's scenario (45 s, 2 ch, dry, the shared LFO synths, \\modon 3, Pitch 60 ->
55 at 25 s), on any build: the current single synth, a variant folder (same def name), a scratch OceanodeAnalog, or
Option A (N PCBVoice2 + PCBOut2). CPU = scsynth's rusage (user + sys) minus an empty render, % of one core.

    santi.py cpu  [--name MASS] [--variants base,nv4,...] [--reps 2]
    santi.py stats --cand optA|<variant> [--seeds 3]     (statistics against the current build, compare.diff)
"""
import argparse, json, os, pathlib, sys, time, subprocess
import numpy as np
import h
import preset_null_test as P
import beta_render as B
import compare as C

APPBANKS = h.SC.parent / 'nodeSnapshots/PolycombBetaBox/banks'
CPU = []
_RUN = subprocess.run


def run_timed(cmd, *a, **k):
    if isinstance(cmd, list) and 'scsynth' in str(cmd[0]):
        k.pop('timeout', None); env = k.pop('env', None); k.pop('capture_output', None); text = k.pop('text', None)
        pr = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env)
        out = pr.stdout.read().decode(errors='replace')
        _, st, ru = os.wait4(pr.pid, 0)
        CPU.append(ru.ru_utime + ru.ru_stime)
        return subprocess.CompletedProcess(cmd, os.waitstatus_to_exitcode(st), out, '')
    return _RUN(cmd, *a, **k)


P.subprocess.run = run_timed
WORK = h.WORK / 'santi'; WORK.mkdir(exist_ok=True)
_init = False


def init():
    global _init
    if _init: return
    P.seed_def(WORK)
    import pitchlib; pitchlib.build(); B.mapbanks.fields()
    _init = True


def set_build(defdir=None, analog=None):
    B.BETA_DEFS = pathlib.Path(defdir) if defdir else P.SC / 'Synthdefs/Source/Special/PolycombBetaBox'
    ext = P.SC / 'Extensions'
    P.plugin_path = lambda: ':'.join([str(P.SC / 'Scsynth/bin/plugins'), str(analog or ext / 'OceanodeAnalog')] +
                                     [str(ext / n) for n in ['OceanodePrimitives', 'Oceanode', 'SC3plugins'] if (ext / n).exists()])


VOICES = None   # (voice def folder, out def folder) for Option A
n_voices = [24]


def patched_render(orig):
    """P.render with the PolycombBetaBox2 /s_new replaced by N PCBVoice2 + PCBOut2 (Option A)"""
    def render(events, defs, folders, out, channels, work):
        if VOICES is None: return orig(events, defs, folders, out, channels, work)
        vdir, odir = VOICES
        ev2 = []
        n_voices[0] = 24
        for t, msgs in events:
            ms = []
            for m in msgs:
                if m.startswith(b'/s_new') and B.def_name(m) == 'PolycombBetaBox2':
                    vm = voice_msgs(m); n_voices[0] = len(vm) - 1; ms += vm; continue
                if m.startswith(b'/n_set'):
                    i = (m.index(b'\0') + 4) & ~3; j = (m.index(b'\0', i) + 4) & ~3     # the node id: the first argument
                    if struct.unpack('>i', m[j:j + 4])[0] == 6900:
                        ms += [m[:j] + struct.pack('>i', 6910 + v) + m[j + 4:] for v in range(1, n_voices[0] + 1)]; continue
                ms.append(m)
            ev2.append((t, ms))
        defs = [d for d in defs if d != 'PolycombBetaBox2'] + ['PCBVoice2', 'PCBOut2']
        return orig(ev2, defs, [vdir, odir] + list(folders), out, channels, work)
    return render


import struct
def voice_msgs(m):
    """the /s_new of PolycombBetaBox2 (id 6900) -> one per voice + the output"""
    args = decode(m)
    name, nid, act, tgt = args[:4]
    rest = args[4:]
    kv = dict(zip(rest[0::2], rest[1::2]))
    n = int(round(kv.get('voices', 24)))
    out = []
    for v in range(1, n + 1):
        a = ['PCBVoice2', 6910 + v, 1, tgt, 'vi', float(v), 'vbus', 900.0, 'cseed', 3.0] + [x for k, val in kv.items() if k != 'out' for x in (k, val)]
        out.append(P.msg('/s_new', *a))
    out.append(P.msg('/s_new', 'PCBOut2', 6999, 1, tgt, 'vbus', 900.0, 'out', 0.0, 'panlaw', float(kv.get('panlaw', 0))))
    return out


def decode(m):
    """OSC message -> [args] (arrays as lists)"""
    i = m.index(b'\0'); i = (i + 4) & ~3
    j = m.index(b'\0', i); tags = m[i + 1:j].decode(); p = (j + 4) & ~3
    out, stack = [], []
    cur = out
    for t in tags:
        if t == '[': stack.append(cur); nl = []; cur.append(nl); cur = nl
        elif t == ']': cur = stack.pop()
        elif t == 'i': cur.append(struct.unpack('>i', m[p:p + 4])[0]); p += 4
        elif t == 'f': cur.append(struct.unpack('>f', m[p:p + 4])[0]); p += 4
        elif t == 's': e = m.index(b'\0', p); cur.append(m[p:e].decode()); p = (e + 4) & ~3
    return out


P.render = patched_render(P.render)
B.P.render = P.render


def snaps():
    return [(s['name'], s) for s in json.load(open(P.SNAPSHOTS / 'banks/SANTI_1.json'))['slots'] if isinstance(s, dict)]


def cpu_one(name, snap, reps=2, empty_cache={}):
    init()
    key = 'e'
    if key not in empty_cache:
        best = 1e9
        for _ in range(reps):
            CPU.clear(); P.render([(B.DUR, [P.msg('/c_set', 0, 0)])], [], P.INSTALLED, WORK / 'empty.wav', 2, WORK); best = min(best, sum(CPU))
        empty_cache[key] = best
    best = 1e9
    for _ in range(reps):
        CPU.clear(); B.beta_job(name, snap, 1234, APPBANKS, str(WORK)); best = min(best, sum(CPU))
    return 100 * (best - empty_cache[key]) / B.DUR


def cpu_pb(name, snap, reps=2):
    init(); set_build(None, None)
    global VOICES
    VOICES = None
    cpu_one(name, snap, 1)    # (fills the empty render)
    best = 1e9
    for _ in range(reps):
        CPU.clear(); B.pb_job(name, snap, 1234, str(WORK)); best = min(best, sum(CPU))
    return 100 * (best - cpu_one.__defaults__[1]['e']) / B.DUR


LADDER = (4, 8, 12, 16, 24)
def resolve(label, n):
    """'B' / 'B+C': the voice-count variant of the ladder that holds n voices"""
    if label.startswith('X'):
        if n >= 24: return 'current' if label == 'X' else 'C'
        k = 'nv%d' % n + label[1:]
        if k not in BUILDS:
            BUILDS[k] = (prof.get('nv%d' % n + ('+color+comb2in' if label.endswith('+C') else '')).parent, h.HERE / 'plugC/hoist' if label.endswith('+C') else None, None)
        return k
    if label.startswith('B'):
        nv = min(x for x in LADDER if x >= n)
        return label.replace('B', 'nv%d' % nv, 1) if nv < 24 else label.replace('B', 'current' if label == 'B' else '', 1).lstrip('+') or 'current'
    return label


def audio(name, snap, seed):
    init()
    x, pr = B.beta_job(name, snap, seed, APPBANKS, str(WORK))
    return x, pr


BUILDS = {}   # label -> (defdir, analog, voices)


def configure(label):
    d, a, v = BUILDS[label]
    global VOICES
    set_build(d, a); VOICES = v


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('what', choices=['cpu', 'stats'])
    ap.add_argument('--name', action='append', default=[])
    ap.add_argument('--builds', default='current')
    ap.add_argument('--reps', type=int, default=2)
    ap.add_argument('--seeds', type=int, default=3)
    ap.add_argument('--cand', default='optA')
    a = ap.parse_args()
    sel = [s for s in snaps() if not a.name or s[0] in a.name]
    if a.what == 'cpu':
        labels = a.builds.split(',')
        print('%-14s %3s ' % ('sound', 'v') + ' '.join('%10s' % l for l in labels))
        for name, snap in sel:
            n = P.prepare([(name, snap)], 16, 60.0)[0]['voices']
            r = []
            for l in labels:
                if l == 'PB':
                    r.append(cpu_pb(name, snap, a.reps)); continue
                configure(resolve(l, n)); r.append(cpu_one(name, snap, a.reps))
            print('%-14s %3d ' % (name, n) + ' '.join('%10.2f' % x for x in r), flush=True)
    else:
        seeds = [1234, 5678, 9012, 3456, 7890][:a.seeds]
        for name, snap in sel:
            configure('current'); A = [C.analyse(audio(name, snap, s)[0]) for s in seeds]
            configure(a.cand); Bs = [C.analyse(audio(name, snap, s)[0]) for s in seeds]
            d = C.diff(A, Bs); ceil = C.diff(A[:1], A[1:2])
            print('== %s  %s vs current: %s' % (name, a.cand, json.dumps(d)))
            print('   (current seed 1 vs seed 2: %s)' % json.dumps(ceil))
            print('   verdict: %s' % (C.verdict(d) or 'all within tolerance'), flush=True)


C.SEGS = ((3.0, 24.0), (31.0, 45.0))
BUILDS['current'] = (None, None, None)
V = h.HERE / 'v'
for nv in (4, 6, 8, 12, 14, 16):
    BUILDS['nv%d' % nv] = (V / ('nv%d' % nv) / 'PolycombBetaBox', None, None)
BUILDS['hoist'] = (None, h.HERE / 'plugC/hoist', None)
BUILDS['optA'] = (None, None, (V / 'optA/PCBVoice', V / 'optA/PCBOut'))
BUILDS['optA+hoist'] = (None, h.HERE / 'plugC/hoist', (V / 'optA/PCBVoice', V / 'optA/PCBOut'))

import prof, opta
for nv in (4, 8, 12, 16):
    BUILDS['nv%d+C' % nv] = (prof.get('nv%d+color+comb2in' % nv).parent, h.HERE / 'plugC/hoist', None)
BUILDS['C'] = (prof.get('color+comb2in').parent, h.HERE / 'plugC/hoist', None)
_v, _o = opta.build('optA_C', prof.STUB['color'] + prof.STUB['comb2in'])
BUILDS['optA+C'] = (None, h.HERE / 'plugC/hoist', (_v.parent, _o.parent))

if __name__ == '__main__':
    main()
