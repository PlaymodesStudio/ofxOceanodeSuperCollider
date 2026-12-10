#!/usr/bin/env python3
"""A synth made in used memory must not take scsynth down.

  python3 tools/synthdef_voices_test/fresh_synth_test.py [work folder] [source.scd ...]

scsynth hands a new synth memory that freed synths have written to, and a
UGen that does not set up all of its state when it is made reads what they
left. MdaPiano did (2026-12-10): made with its gate at 0 it read the piano
samples from a leftover position, and OceanAudio lost its server.

For each source (default: the two pianos) this compiles builds 1, 2 and 3
with the bundled sclang, then renders a score with the installed scsynth that
60 times fills the memory with sounding notes, frees them, and makes one synth
of every build with no arguments (gate 0) and one with a note. It passes when
scsynth reaches the end of the score every time.
"""
import sys, pathlib, subprocess
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/flutepro'))
import sc
APP = ROOT.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider'
PLUGINS = ':'.join(['/Applications/SuperCollider.app/Contents/Resources/plugins'] +
                   [str(APP / 'Extensions/SC3plugins' / u) for u in ('OteyPianoUGens', 'MdaUGens', 'JoshUGens')])
args = sys.argv[1:]
work = pathlib.Path(args.pop(0) if args and not args[0].endswith('.scd') else '/tmp/synthdef-fresh-test').resolve()
sources = [pathlib.Path(a).resolve() for a in args] or [ROOT / 'synthdefs/Source/PhysicalModelling' / f for f in ('oteypiano.scd', 'mdapiano.scd')]
RUNS, ROUNDS, CHANNELS = 5, 60, (1, 8)

def compile_builds(source):
    w = work / 'compile' / source.stem; (w / 'home').mkdir(parents=True, exist_ok=True)
    lines = [f'"{ROOT}/synthdefs/Oceanode/mainDefinitions.scd".load;', f'd = "{w / "exact"}";', 'File.mkdir(d);']
    for n in CHANNELS:
        for voice in (1, 2, 3): lines += [f'~useExactSynthCreator.({n}, [{voice}]);', f'"{source}".load;']
    (w / 'run.scd').write_text(chr(10).join(lines + ['"COMPILED_OK".postln;', '0.exit;']) + chr(10))
    paths = [ROOT / 'sclang/SCClassLibrary', ROOT / 'synthdefs/Oceanode', ROOT / 'sclang/Extensions/user']
    config = ['includePaths:'] + [f'    - {p}' for p in paths] + ['excludePaths: []', 'postInlineWarnings: false', 'excludeDefaultPaths: true']
    (w / 'config.yaml').write_text(chr(10).join(config) + chr(10))
    r = subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(w / 'config.yaml'), str(w / 'run.scd')], capture_output=True, text=True,
                       timeout=400, stdin=subprocess.DEVNULL, env={'HOME': str(w / 'home'), 'PATH': '/usr/bin:/bin'})
    if 'COMPILED_OK' not in r.stdout: raise RuntimeError(r.stdout[-3000:])
    return sorted(p for p in (w / 'exact').rglob('*.scsyndef') if p.stem[-1].isdigit() and '_' in p.stem)

failed = False
for source in sources:
    defs = compile_builds(source)
    filler = next(p for p in defs if p.stem.endswith('1_1')).stem      # one fixed slot: a sounding note that writes memory
    events = [(0.0, [sc.message('/d_load', str(p)) for p in defs])]
    t, node = 0.05, 1000
    for _ in range(ROUNDS):
        ids = []
        for k in range(6):
            events.append((t, [sc.message('/s_new', filler, node, 1, 0, 'gate', 1.0, 'pitch', float(40 + k * 7))])); ids.append(node); node += 1
        t += 0.05
        events.append((t, [sc.message('/n_free', i) for i in ids])); t += 0.01
        made = []
        for p in defs:
            events.append((t, [sc.message('/s_new', p.stem, node, 1, 0), sc.message('/s_new', p.stem, node + 1, 1, 0, 'gate', 0.8, 'pitch', 64.0)]))
            made += [node, node + 1]; node += 2
        t += 0.03
        events.append((t, [sc.message('/g_freeAll', 0)])); t += 0.02
    end = t + 0.1
    events.append((end, [sc.message('/c_set', 0, 0.0)]))
    out = work / 'renders'; out.mkdir(parents=True, exist_ok=True)
    osc = out / (source.stem + '.osc'); osc.write_bytes(b''.join(sc.bundle(a, b) for a, b in events))
    reached = 0
    for _ in range(RUNS):
        r = subprocess.run([sc.SCSYNTH, '-N', str(osc), '_', str(out / (source.stem + '.wav')), '48000', 'WAV', 'float', '-o', '8', '-m', '65536', '-U', PLUGINS],
                           capture_output=True, text=True)
        last = [l for l in r.stdout.splitlines() if l.startswith('nextOSCPacket')]
        reached += bool(last) and abs(float(last[-1].split()[1]) - end) < 0.01
    ok = reached == RUNS; failed |= not ok
    print('%-14s %d builds, scsynth reached the end of the score in %d of %d runs: %s' % (source.stem, len(defs), reached, RUNS, 'ok' if ok else 'FAILED'))
sys.exit(1 if failed else 0)
