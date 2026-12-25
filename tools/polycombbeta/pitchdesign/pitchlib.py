#!/usr/bin/env python3
"""The node's pitch model (scPolycombBetaPitch.h) from Python: builds pitch_native with the app's clang and flags and
runs it. Used by notes_test.py, probe.py, ../nulltest.py and ../pvmod_test.py.

    build()                          compile pitch_native (cached by the sources' modification times)
    arrays(presets)                  [{sc: value}] -> [{'pgeo': [...], 'poff', 'pset', 'pseq', 'ptab', 'played', 'oscdet', 'combdet'}]
    notes(jobs)                      [(controls, kind, payload)] -> [{'osc': [...], 'comb': [...]}]
    new_controls(old, ...)           the controls of an OLD-build sound (sc names) for the NEW build: the controls it
                                     still has, the arrays (Detune Wide in \\pset), \\ext
"""
import os, pathlib, subprocess

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
NODE = ROOT / 'src/nodes/boxSynths/polycombBetaBox'
OUT = pathlib.Path(os.environ.get('PITCH_NATIVE_DIR', '/private/tmp/claude-501/s/082639364471/scratchpad/pitchimpl/native'))
CLANG = '/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang'
# the app's flags for this file's code (Xcode build log: arm64, -O3, C++23, libc++; no fast-math)
FLAGS = ['-isysroot', '/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX15.2.sdk', '-x', 'c++', '-target', 'arm64-apple-macos10.15', '-std=c++23', '-stdlib=libc++', '-O3']
NV = 24


def build():
    OUT.mkdir(parents=True, exist_ok=True)
    exe = OUT / 'pitch_native'
    srcs = [HERE / 'pitch_native.cpp', NODE / 'scPolycombBetaPitch.h', NODE / 'scPolycombBetaPitchV1.h', NODE / 'scPolycombBetaBoxData.h']
    if exe.exists() and exe.stat().st_mtime > max(s.stat().st_mtime for s in srcs):
        return exe
    cmd = [CLANG] + FLAGS + ['-I', str(NODE), str(HERE / 'pitch_native.cpp'), '-x', 'none', '-lc++', '-o', str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit('pitch_native: build failed\n' + r.stderr[-4000:])
    return exe


def _record(i, controls, box=None, played=None, incoming=None, mapping=None):
    lines = ['begin %d' % i]
    for k, v in (mapping or {}).items(): lines.append('m %s %.9g' % (k, float(v)))
    for k, v in controls.items():
        if isinstance(v, (int, float)):
            lines.append('c %s %.9g' % (k, float(v)))
    if box: lines.append('box %d %d %d' % tuple(box))
    if played is not None: lines.append('played %.9g' % played)
    if incoming is not None: lines.append('inc ' + ' '.join('%.9g' % x for x in incoming))
    return lines


def run(text):
    r = subprocess.run([str(build())], input=text, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit('pitch_native failed: ' + r.stderr[-2000:])
    return r.stdout


def arrays(presets, box=None):
    lines = []
    for i, c in enumerate(presets):
        lines += _record(i, c, box) + ['arrays', 'end']
    out, cur = [], None
    for line in run('\n'.join(lines) + '\n').split('\n'):
        w = line.split()
        if not w: continue
        if w[0] == 'arrays': cur = {}; out.append(cur)
        elif w[0] in ('pgeo', 'poff', 'pset', 'pseq', 'ptab'): cur[w[0]] = [float(x) for x in w[1:]]
        elif w[0] == 'played': cur['played'] = int(w[1])
        elif w[0] in ('oscdet', 'combdet'): cur[w[0]] = float(w[1])
    return out


def notes(jobs):
    """jobs: (controls, kind, payload, extras) with kind 'static' (u) / 'ulist' ([48]) / 'draws' (list of numbers);
    extras: dict(box=, played=, incoming=)"""
    lines = []
    for i, job in enumerate(jobs):
        c, kind, payload = job[:3]
        ex = job[3] if len(job) > 3 else {}
        lines += _record(i, c, ex.get('box'), ex.get('played'), ex.get('incoming'), ex.get('map'))
        if kind == 'static': lines.append('static %.9g' % payload)
        else: lines.append(kind + ' ' + ' '.join('%.9g' % x for x in payload))
        lines.append('end')
    out = []
    for line in run('\n'.join(lines) + '\n').split('\n'):
        w = line.split()
        if not w or w[0] != 'notes': continue
        k = w.index('comb')
        out.append({'osc': [float(x) for x in w[3:k]], 'comb': [float(x) for x in w[k + 1:]]})
    return out


# the controls the new build no longer has (the node sends them inside the arrays)
MOVED = None


def moved_controls():
    global MOVED
    if MOVED is None:
        import json
        MOVED = set(json.loads((HERE / 'moved_controls.json').read_text()))
    return MOVED


def new_controls(old, box=None, cached=None):
    """an old-build sound (sc names -> values) as the new build's controls"""
    a = cached or arrays([old], box)[0]
    out = {k: v for k, v in old.items() if k not in moved_controls()}
    out['oscdet'] = a['oscdet']; out['combdet'] = a['combdet']
    out['pgeo'] = a['pgeo']; out['poff'] = a['poff']; out['pset'] = a['pset']; out['pseq'] = a['pseq']; out['ptab'] = a['ptab']
    ext = [0.0] * 42
    ext[0] = float(a['played'])
    for v in range(NV): ext[16 + v] = 60.0
    out['ext'] = ext
    return out
