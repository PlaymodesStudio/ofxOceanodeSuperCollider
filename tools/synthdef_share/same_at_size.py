#!/usr/bin/env python3
"""Prove that a synth whose size became a variable is still the old synth at the old size.

    same_at_size.py <old source> <old name> <new source> <new name> <size>[,<size>...] [--channels 1,2,3]

Sources are paths under synthdefs/. The old one is built from git HEAD, the new one from the working
tree, both with the app's sclang through Oceanode/syncCompile.scd (what the Sync runs). For every
channel count the two .scsyndef files must be equal byte for byte after their name: same controls,
same UGens in the same order, same constants.

It also checks what a converted source must do besides:
  - a build that names no variable value comes out at the variable's default (<new name><n>_<default>);
  - the variable at 1 and at 2 builds (a control of one value is not an array);
  - the installed build of the old synth in the app's data, when there is one, is compared too:
    "installed differs" means the app's build is older than the prelude or the source at HEAD, so a
    preset will change with any recompile, converted or not.

--seed N seeds sclang before every build, for a source that draws random numbers while it builds
(its installed build can then never match).

Several variables: sizes are given in declaration order and the old name is built without any.
The app's data folder is OceanAudio's unless OCEANODE_APP_DATA names another .../bin/data/Supercollider.
"""
import argparse, pathlib, shutil, struct, sys
import equivalence as eq


SEED = None


def body(path):
    """The SynthDef file without its name."""
    b = pathlib.Path(path).read_bytes()
    assert b[:4] == b'SCgf', path
    n = b[10]
    return b[:10] + b[11 + n:]


def build(tree, rel, builds, tag):
    out = eq.S / 'same_at_size' / tag
    shutil.rmtree(out, ignore_errors=True); out.mkdir(parents=True)
    source = eq.TREES[tree] / rel
    if SEED is not None:
        # a source that draws random numbers while it builds (0.2.rand) gives another
        # graph every time: both builds start from the same seed
        seeded = source.with_name(source.stem + '.same_at_size_seeded.scd')
        seeded.write_text('thisThread.randSeed = %d;\n' % SEED + source.read_text())
        source = seeded
    entry = str(source) + ('::' + ','.join(builds) if builds else '')
    log = eq.sclang([str(eq.TREES[tree] / 'Oceanode/syncCompile.scd'), 'stereo', str(out), entry], tree)
    ok = ('OCEANODE_SYNC_OK ' + str(source)) in log
    if SEED is not None: source.unlink()
    return out / '0', ok, log


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('old_source'); ap.add_argument('old_name'); ap.add_argument('new_source'); ap.add_argument('new_name')
    ap.add_argument('sizes'); ap.add_argument('--channels', default='1,2,3')
    ap.add_argument('--seed', type=int, default=None, help='seed sclang before each build (sources that use .rand)')
    ap.add_argument('--no-prepare', action='store_true', help='reuse the copy of git HEAD from the last run')
    o = ap.parse_args()
    global SEED
    SEED = o.seed
    channels = [int(x) for x in o.channels.split(',')]
    sizes = o.sizes.split(',')
    suffix = '_' + '_'.join(sizes)
    if not o.no_prepare: eq.prepare()
    failed = []

    old, ok, log = build('base', o.old_source, [str(n) for n in channels], 'old')
    if not ok: sys.exit('the old source did not build:\n' + log[-1500:])
    new, ok, log = build('new', o.new_source, [f'{n}{suffix}' for n in channels], 'new')
    if not ok: sys.exit('the new source did not build at %s:\n%s' % (o.sizes, log[-1500:]))
    for n in channels:
        a = old / o.old_name / f'{o.old_name}{n}.scsyndef'
        b = new / o.new_name / f'{o.new_name}{n}{suffix}.scsyndef'
        same = a.exists() and b.exists() and body(a) == body(b)
        print(f'  {n} ch: {"same graph" if same else "DIFFERENT"}  ({a.stat().st_size if a.exists() else "missing"} / {b.stat().st_size if b.exists() else "missing"} bytes)')
        if not same: failed.append(f'{n} ch')

    default, ok, log = build('new', o.new_source, [], 'default')
    names = sorted(p.name for p in (default / o.new_name).glob('*.scsyndef')) if ok else []
    wanted = [f'{o.new_name}{n}{suffix}.scsyndef' for n in (1, 2)]
    good = ok and all(w in names for w in wanted)
    print(f'  default build: {"at " + o.sizes if good else "WRONG " + str(names)}')
    if not good: failed.append('default')
    if good:
        meta = default / o.new_name / f'{o.new_name}.txarcmeta'
        text = meta.read_bytes().decode('latin1') if meta.exists() else ''
        has = 'variableDefaults' in text
        print(f'  metadata: {"names the default" if has else "NO variableDefaults"}')
        if not has: failed.append('metadata')

    for value in ('1', '2'):
        values = '_'.join([value] * len(sizes))
        small, ok, log = build('new', o.new_source, [f'1_{values}', f'2_{values}'], 'small')
        built = ok and (small / o.new_name / f'{o.new_name}2_{values}.scsyndef').exists()
        print(f'  variable at {value}: {"builds" if built else "DOES NOT BUILD"}')
        if not built:
            failed.append(f'variable {value}')
            print('\n'.join(l for l in log.splitlines() if 'ERROR' in l or 'FAILED' in l)[:600])

    for n in (1, 2):
        installed = next(iter(sorted((eq.OA / 'Synthdefs').rglob(f'{o.old_name}{n}.scsyndef'))), None)
        if installed is None: print(f'  installed {n} ch: none'); continue
        b = new / o.new_name / f'{o.new_name}{n}{suffix}.scsyndef'
        print(f'  installed {n} ch: {"same graph" if body(installed) == body(b) else "installed differs (see nulltest)"}')

    print(('FAILED: ' + ', '.join(failed)) if failed else 'OK')
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
