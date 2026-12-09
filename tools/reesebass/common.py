#!/usr/bin/env python3
"""Shared helpers for the reese-bass tool tests (SuperSaw, OTT, MultiNotch, MultibandDrive, ReeseBass).

Everything runs offline: the bundled sclang compiles, scsynth -N renders (48 kHz, float WAV).
  build(work, source, n, text=None, name=None)   compile a ~synthCreator source for n channels; text
                                                 overrides the file's contents (for an old or patched copy)
  helpers(work)                                  the test signal defs of test_defs.scd
  Score                                          a small NRT score builder
"""
import sys, pathlib, time
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / 'flutepro'))
import sc
ROOT = sc.ROOT
SR = sc.SR
# our own UGens these defs use (ZdfSVF): class and plugin paths
UGENS = [ROOT / 'ugens/OceanodePrimitives']
sc.PLUGINS += ''.join(':' + str(u) for u in UGENS)
_sc_run = sc._run
def _run(work, body, timeout=1800):
    import subprocess
    work.mkdir(parents=True, exist_ok=True)
    (work / 'run.scd').write_text(body + '\n"COMPILED_OK".postln;\n0.exit;\n')
    (work / 'config.yaml').write_text('includePaths:\n' + ''.join(f'    - {p}\n' for p in [ROOT / 'sclang/SCClassLibrary', ROOT / 'synthdefs/Oceanode'] + UGENS)
                                      + 'excludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')
    home = work / 'home'; home.mkdir(exist_ok=True)
    r = subprocess.run([str(sc.SCLANG), '-l', str(work / 'config.yaml'), str(work / 'run.scd')], capture_output=True, text=True,
                       timeout=timeout, stdin=subprocess.DEVNULL, env={'HOME': str(home), 'PATH': '/usr/bin:/bin'})
    errors = [l for l in r.stdout.splitlines() if l.startswith('ERROR') and 'Class extension for nonexistent' not in l]
    if 'COMPILED_OK' not in r.stdout or errors: raise RuntimeError(r.stdout[-4000:])
    return r.stdout
sc._run = _run


def build(work, source, n, text=None, name=None):
    """Returns (path of the .scsyndef, seconds sclang took)."""
    src = ROOT / 'synthdefs' / source
    orig = src.read_text().split('~synthCreator.value("')[1].split('"')[0]
    if text is not None or name is not None:
        text = src.read_text() if text is None else text
        if name: text = text.replace('~synthCreator.value("%s"' % orig, '~synthCreator.value("%s"' % name)
        src = work / ('%s_src.scd' % (name or orig)); work.mkdir(parents=True, exist_ok=True); src.write_text(text)
    sub = work / ('c_%s_%d' % (name or orig, n))
    t = time.time(); out = sc.compile_exact(sub, str(src), n)
    return next(out.rglob('%s%d.scsyndef' % (name or orig, n))), time.time() - t


def helpers(work):
    defs = work / 'helpers'; defs.mkdir(parents=True, exist_ok=True)
    sc._run(work / 'helpers_run', f'd = "{defs}";\n"{pathlib.Path(__file__).resolve().parent / "test_defs.scd"}".load;')
    return defs


class Score:
    def __init__(self): self.b = []
    def at(self, t, *msg): self.b.append((t, sc.message(*msg))); return self
    def load(self, *paths):
        for p in paths:
            p = pathlib.Path(p)
            self.at(0, '/d_loadDir' if p.is_dir() else '/d_load', str(p))
        return self
    def new(self, t, name, node, action=1, **kw):   # action 1 = tail: create in signal order
        self.at(t, '/s_new', name, node, action, 0, *[x for k, v in kw.items() if not isinstance(v, (list, tuple)) for x in (k, float(v))])
        return self.set(t, node, **{k: v for k, v in kw.items() if isinstance(v, (list, tuple))})
    def set(self, t, node, **kw):   # a list sets every channel of a control (a single value only the first)
        for k, v in kw.items():
            if isinstance(v, (list, tuple)): self.at(t, '/n_setn', node, k, len(v), *[float(e) for e in v])
            else: self.at(t, '/n_set', node, k, float(v))
        return self
    def cable(self, t, node, name, bus):   # an audio cable into an Oceanode parameter
        return self.at(t, '/n_mapa', node, name + '_ar', int(bus)).at(t, '/n_set', node, name + '_sel', 1.0)
    def render(self, wav, dur, channels=1):
        body = b''.join(sc.bundle(t, [m]) for t, m in sorted(self.b, key=lambda e: e[0]))
        x, ch, sr = sc.render(body + sc.bundle(dur, [sc.message('/c_set', 0, 0.0)]), wav, channels)
        return np.array(x, dtype=np.float64).reshape(-1, ch).T


def db(v): return 20 * np.log10(np.maximum(np.abs(v), 1e-12))
def rms(x): return float(np.sqrt(np.mean(np.square(x)))) if len(x) else 0.0
def git_old(path):
    import subprocess
    return subprocess.run(['git', '-C', str(ROOT), 'show', 'HEAD:' + path], capture_output=True, text=True, check=True).stdout
