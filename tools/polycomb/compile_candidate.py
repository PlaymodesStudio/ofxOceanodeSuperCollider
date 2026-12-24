#!/usr/bin/env python3
"""Compile PolycombBox's Defaults scripts into a folder of their own: a candidate build.

    python3 tools/polycomb/compile_candidate.py OUT [--source DIR] [--only polyCombExtras.scd ...]

Copies the .scd scripts of DIR (default: synthdefs/Defaults/PolyComb of this checkout) to OUT/src and runs them
there with the app's bundled sclang, so the builds land in OUT/src/CompiledSynthdefs/PolyComb and neither the
checkout's cache nor the app's installed builds are touched. Prints that folder; preset_null_test.py takes it as
--candidate. sclang sits idle after an error: it is killed on the first error line or when the scripts are done.
"""
import argparse, os, pathlib, shutil, subprocess, sys, time

ROOT = pathlib.Path(__file__).resolve().parents[2]
APP = pathlib.Path(os.environ.get('OCEANAUDIO_DATA', os.path.expanduser(
    '~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')))
SCLANG = APP / 'Supercollider/Sclang/osx/sclang'
SCRIPTS = ('polyCombParts.scd', 'polyCombOptions.scd', 'polyCombExtras.scd')


def sclang(work, script, timeout=900):
    """Run one script file with the bundled sclang (private HOME, no default paths). Returns its log."""
    work = pathlib.Path(work)
    home = work / 'home'
    home.mkdir(parents=True, exist_ok=True)
    config = work / 'sclang.yaml'
    paths = [ROOT / 'sclang/SCClassLibrary', ROOT / 'synthdefs/Oceanode',
             ROOT / 'ugens/OceanodeAnalog', ROOT / 'ugens/OceanodePrimitives']
    config.write_text('includePaths:\n' + ''.join('    - %s\n' % p for p in paths) +
                      'excludePaths: []\npostInlineWarnings: false\nexcludeDefaultPaths: true\n')
    log = work / (pathlib.Path(script).stem + '.log')
    env = dict(os.environ, HOME=str(home))
    with open(log, 'w') as out, open(os.devnull) as devnull:
        p = subprocess.Popen([str(SCLANG), '-l', str(config), str(script)], stdin=devnull, stdout=out,
                             stderr=subprocess.STDOUT, env=env, cwd=str(work))
        start = time.time()
        verdict = None
        while verdict is None:
            time.sleep(0.5)
            text = log.read_text(errors='replace')
            bad = [l for l in text.split('\n') if 'ERROR' in l and 'Class extension for nonexistent class' not in l]
            if 'PCBOX COMPILE DONE' in text: verdict = 'done'
            elif bad or 'PCBOX COMPILE FAILED' in text: verdict = 'error'
            elif p.poll() is not None: verdict = 'exit'
            elif time.time() - start > timeout: verdict = 'timeout'
        if p.poll() is None:
            p.terminate()
            try: p.wait(5)
            except subprocess.TimeoutExpired: p.kill()
    text = log.read_text(errors='replace')
    if verdict != 'done':
        raise SystemExit('sclang %s: see %s\n%s' % (verdict, log, text[-3000:]))
    return text


def compile_scripts(out, source=None, only=None):
    out = pathlib.Path(out).resolve()
    source = pathlib.Path(source) if source else ROOT / 'synthdefs/Defaults/PolyComb'
    src = out / 'src'
    src.mkdir(parents=True, exist_ok=True)
    names = [n for n in SCRIPTS if not only or n in only]
    for n in names: shutil.copy2(source / n, src / n)
    wrapper = out / 'compile.scd'
    body = ''.join('if(this.executeFile("%s").isNil) { Error("%s failed").throw };\n' % (src / n, n) for n in names)
    wrapper.write_text('try {\n' + body + '"PCBOX COMPILE DONE".postln;\n} { |e| e.reportError; "PCBOX COMPILE FAILED".postln; };\n')
    sclang(out, wrapper)
    built = src / 'CompiledSynthdefs/PolyComb'
    return built


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('out')
    ap.add_argument('--source')
    ap.add_argument('--only', nargs='*')
    a = ap.parse_args()
    t = time.time()
    built = compile_scripts(a.out, a.source, a.only)
    print('%d SynthDefs in %s (%.0f s)' % (len(list(built.glob('*.scsyndef'))), built, time.time() - t))
