#!/usr/bin/env python3
"""A synth made in used memory must not take scsynth down.

  python3 tools/synthdef_voices_test/fresh_synth_test.py [work folder] [source.scd ...]

scsynth hands a new synth memory that freed synths have written to, and a
UGen that does not set up all of its state when it is made reads what they
left. MdaPiano did (2026-12-10): made with its gate at 0 it read the piano
samples from a leftover position, and OceanAudio lost its server.

For each source (default: the two pianos) this compiles its builds
with the bundled sclang, then renders a score that 60 times fills the memory
with sounding notes, frees them, and makes one synth of every build with no
arguments (gate 0) and one with a note. It passes when scsynth reaches the end
of the score every time.

It runs with both the installed SuperCollider's scsynth and the one OceanAudio
ships (bin/data/Supercollider/Scsynth), each with its own core UGens: they are
different versions, and a fix that held in 3.14 did not in the app's 3.13.
"""
import sys, pathlib, re, subprocess
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/flutepro'))
import sc
APP = ROOT.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider'
# every UGen folder of the app, as the app gives them to scsynth (a SynthDef whose UGens are missing is never made)
EXTRA = sorted({str(p.parent) for p in (APP / 'Extensions').rglob('*.scx')})
SERVERS = [('installed', sc.SCSYNTH, '/Applications/SuperCollider.app/Contents/Resources/plugins'),
           ('OceanAudio', str(APP / 'Scsynth/bin/scsynth'), str(APP / 'Scsynth/bin/plugins'))]
SERVERS = [s for s in SERVERS if pathlib.Path(s[1]).exists()]
args = sys.argv[1:]
work = pathlib.Path(args.pop(0) if args and not args[0].endswith('.scd') else '/tmp/synthdef-fresh-test').resolve()
sources = [pathlib.Path(a).resolve() for a in args] or [ROOT / 'synthdefs/Source/PhysicalModelling' / f for f in ('oteypiano.scd', 'mdapiano.scd')]
RUNS, ROUNDS, CHANNELS = 8, 60, (1, 2, 8, 13)
# a shorter pass over many sources: FRESH_RUNS=2 FRESH_CHANNELS=1,8
import os
RUNS = int(os.environ.get('FRESH_RUNS', RUNS))
CHANNELS = tuple(int(c) for c in os.environ['FRESH_CHANNELS'].split(',')) if 'FRESH_CHANNELS' in os.environ else CHANNELS

def compile_builds(source):
    # one build per channel count (a SynthDef's own variables at 1)
    declared = re.search(r'variables:\s*\[([^\]]*)\]', source.read_text())
    values = ', '.join('1' for v in declared.group(1).split(',')) if declared and declared.group(1).strip() else ''
    w = work / 'compile' / source.stem; (w / 'home').mkdir(parents=True, exist_ok=True)
    lines = [f'"{ROOT}/synthdefs/Oceanode/mainDefinitions.scd".load;', f'd = "{w / "exact"}";', 'File.mkdir(d);']
    for n in CHANNELS:
        lines += [f'~useExactSynthCreator.({n}, [{values}]);', f'"{source}".load;']
    (w / 'run.scd').write_text(chr(10).join(lines + ['"COMPILED_OK".postln;', '0.exit;']) + chr(10))
    paths = [ROOT / 'sclang/SCClassLibrary', ROOT / 'synthdefs/Oceanode', ROOT / 'sclang/Extensions/user']
    # the addon's own UGen classes that the bundled class library does not have yet
    paths += [f.parent for f in sorted((ROOT / 'ugens').rglob('*.sc')) if not list((ROOT / 'sclang/Extensions/user').rglob(f.name))]
    config = ['includePaths:'] + [f'    - {p}' for p in paths] + ['excludePaths: []', 'postInlineWarnings: false', 'excludeDefaultPaths: true']
    (w / 'config.yaml').write_text(chr(10).join(config) + chr(10))
    r = subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(w / 'config.yaml'), str(w / 'run.scd')], capture_output=True, text=True,
                       timeout=400, stdin=subprocess.DEVNULL, env={'HOME': str(w / 'home'), 'PATH': '/usr/bin:/bin'})
    if 'COMPILED_OK' not in r.stdout: raise RuntimeError(r.stdout[-3000:])
    return sorted(p for p in (w / 'exact').rglob('*.scsyndef') if p.stem[-1].isdigit())

failed = False
for source in sources:
    try: defs = compile_builds(source)
    except Exception as e:
        print('%-12s not compiled (a SynthDef with other variables than Voice?): skipped' % source.stem); continue
    if not defs: print('%-12s no builds: skipped' % source.stem); continue
    filler = min(defs, key=lambda p: p.stat().st_size).stem   # the 1-channel build: a sounding note that writes memory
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
    for label, exe, core in SERVERS:
        version = subprocess.run([exe, '-v'], capture_output=True, text=True).stdout.split()[1:2]
        reached = 0
        for _ in range(RUNS):
            r = subprocess.run([exe, '-N', str(osc), '_', str(out / (source.stem + '.wav')), '44100', 'WAV', 'float', '-o', '8', '-m', '65536',
                                '-U', ':'.join([core] + EXTRA)], capture_output=True, text=True)
            last = [l for l in r.stdout.splitlines() if l.startswith('nextOSCPacket')]
            reached += bool(last) and abs(float(last[-1].split()[1]) - end) < 0.01
        ok = reached == RUNS; failed |= not ok
        print('%-12s %d builds, %s scsynth %s reached the end of the score in %d of %d runs: %s'
              % (source.stem, len(defs), label, ' '.join(version), reached, RUNS, 'ok' if ok else 'FAILED'))
sys.exit(1 if failed else 0)
