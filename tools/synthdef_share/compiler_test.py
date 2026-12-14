#!/usr/bin/env python3
"""Do the faster compiler steps in synthdefs/Oceanode/SystemOverwrites write the same SynthDefs?

    compiler_test.py [text ...]      only the sources whose path contains one of the texts; none: all

Every ~synthCreator source is built twice with the app's sclang, three builds each (the smallest installed
channel count, 2, and the largest): once with the class library as it is (SystemOverwrites excluded) and
once with it, with OceanodeReplaceIndex.verify on. The files must be equal byte for byte and sclang must
never post OCEANODE_REPLACE_MISSED. Prints the time of both runs.
"""
import sys, re, pathlib, collections, shutil, subprocess, time
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import equivalence as eq

A = eq.ADDON / 'synthdefs'
OVER = A / 'Oceanode/SystemOverwrites'


def sclang(args, without):
    fast = eq.S / 'conf_new.yaml'
    if not fast.exists():   # as equivalence.sclang writes it: the app's config with this checkout's Oceanode folder
        text = (eq.OA / 'tmp/synthdefCompiler/sclang_conf.yaml').read_text()
        fast.write_text(text.replace(str(eq.OA / 'SynthdefSources/Oceanode') + '"', str(A / 'Oceanode') + '"'))
    conf = fast
    if without:
        conf = eq.S / 'conf_plain.yaml'
        text = fast.read_text()
        assert 'excludePaths:' in text
        conf.write_text(text.replace('excludePaths:', 'excludePaths:\n    -   "%s"' % OVER, 1))
    r = subprocess.run([str(eq.SCLANG), '-l', str(conf)] + args, capture_output=True, text=True, timeout=3600,
                       stdin=subprocess.DEVNULL, env={'HOME': str(eq.S / 'home'), 'PATH': '/usr/bin:/bin'})
    return r.stdout


def jobs(filters):
    cre = re.compile(r'~synthCreator\s*\.\s*(?:value\s*)?\(\s*"([^"]+)"')
    installed = collections.defaultdict(list)
    for f in (eq.OA / 'Synthdefs').rglob('*.scsyndef'): installed[f.parent.name].append(f)
    out = []
    for p in sorted(A.rglob('*.scd')):
        rel = p.relative_to(A)
        if rel.parts[0] in ('Oceanode', 'OceanodeCode', 'WIP') or 'CompiledSynthdefs' in rel.parts: continue
        if filters and not any(f in str(rel) for f in filters): continue
        builds = set()
        for name in cre.findall(p.read_text(errors='ignore')):
            got = []
            for f in installed.get(name, []):
                m = re.fullmatch(re.escape(name) + r'(\d+)((?:_\d+)*)', f.stem)
                if m: got.append((int(m.group(1)), tuple(int(x) for x in m.group(2).split('_') if x)))
            if not got: continue
            got.sort(); builds |= {got[0], got[-1]} | set([g for g in got if g[0] == 2][:1])
        if builds: out.append((str(p), sorted(builds)))
    return out


def build(todo, without):
    out = eq.S / ('compiler_plain' if without else 'compiler_fast')
    shutil.rmtree(out, ignore_errors=True); out.mkdir(parents=True)
    wrap = out / 'wrap.scd'
    wrap.write_text(('' if without else 'OceanodeReplaceIndex.verify = true;\n')
                    + 'thisThread.randSeed = 20261214;\n"%s".load;\n' % (A / 'Oceanode/syncCompile.scd'))
    files, missed, failed, start = {}, 0, [], time.time()
    for k in range(0, len(todo), 12):
        chunk = todo[k:k + 12]; folder = out / f'b{k}'; folder.mkdir()
        text = sclang([str(wrap), 'stereo', str(folder)] + [s + '::' + ','.join('_'.join(str(x) for x in (n,) + v) for n, v in b) for s, b in chunk], without)
        missed += text.count('OCEANODE_REPLACE_MISSED')
        failed += [s for s, b in chunk if ('OCEANODE_SYNC_OK ' + s) not in text]
        for f in folder.rglob('*.scsyndef'): files[f.name] = f
    return files, missed, failed, time.time() - start


if __name__ == '__main__':
    eq.prepare()
    todo = jobs(sys.argv[1:])
    print(len(todo), 'sources,', sum(len(b) for _, b in todo), 'builds each way')
    plain, _, failed_plain, t_plain = build(todo, True)
    fast, missed, failed_fast, t_fast = build(todo, False)
    same = [n for n in plain if n in fast and plain[n].read_bytes() == fast[n].read_bytes()]
    different = sorted(set(plain) ^ set(fast)) + [n for n in plain if n in fast and n not in same]
    print(f'class library as it is: {t_plain:.0f} s   with SystemOverwrites (and its check on): {t_fast:.0f} s')
    print(f'{len(same)} files byte-identical, {len(different)} different {different[:10]}; index misses {missed}')
    if failed_plain or failed_fast: print('did not build:', sorted(set(failed_plain + failed_fast))[:10])
    ok = not different and missed == 0 and failed_plain == failed_fast
    print('RESULT', 'SAME SYNTHDEFS' if ok else 'DIFFERENT')
    sys.exit(0 if ok else 1)
