#!/usr/bin/env python3
"""Prove that a SynthDef source still builds the same graph after a change that should not alter its output
(OceanodeShare.mark, or terms hoisted out of a loop by hand).

    equivalence.py creator <source.scd under synthdefs/> <n>[,<n>...] [variable values, comma separated]
    equivalence.py script  <Defaults script under synthdefs/> ['<text>=><replacement>' ...]

The source is built twice with the app's sclang: from git HEAD ("base") and from the working tree ("new").
Each graph is then reduced: identical deterministic UGens become one, unread ones are dropped. The builds
are equivalent when every order-sensitive UGen that is left (random, bus and buffer I/O, FFT, demand-rate,
controls) matches one-to-one, in order, with identical inputs, the controls are the same, and no UGen
outside OceanodeShare's list has its wire buffers shared with other inputs than before (see alias_patterns).
A script's loops can be cut with '<text>=><replacement>' pairs, applied to both copies, to keep the run short.

The app's data folder (sclang, class library, extensions) is OceanAudio's unless OCEANODE_APP_DATA names
another .../bin/data/Supercollider. nulltest.py renders two builds and compares the samples.
"""
import sys, os, re, struct, subprocess, pathlib, shutil, collections, tempfile

ADDON = pathlib.Path(__file__).resolve().parents[2]
OA = pathlib.Path(os.environ.get('OCEANODE_APP_DATA', ADDON.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider'))
SCLANG = OA / 'Sclang/osx/sclang'
S = pathlib.Path(tempfile.gettempdir()) / 'oceanode_synthdef_share'
TREES = {'base': S / 'base/synthdefs', 'new': ADDON / 'synthdefs'}


def prepare():
    """A fresh copy of git HEAD's synthdefs to build the base from."""
    shutil.rmtree(S / 'base', ignore_errors=True)
    (S / 'base').mkdir(parents=True); (S / 'home').mkdir(exist_ok=True)
    archive = subprocess.run(['git', '-C', str(ADDON), 'archive', 'HEAD', 'synthdefs'], capture_output=True, check=True).stdout
    subprocess.run(['tar', '-x', '-C', str(S / 'base')], input=archive, check=True)
    for tree in TREES: (S / f'conf_{tree}.yaml').unlink(missing_ok=True)


class R:
    def __init__(s, b): s.b = b; s.p = 0
    def i32(s): v = struct.unpack_from('>i', s.b, s.p)[0]; s.p += 4; return v
    def i16(s): v = struct.unpack_from('>h', s.b, s.p)[0]; s.p += 2; return v
    def i8(s): v = s.b[s.p]; s.p += 1; return v
    def f32(s): v = struct.unpack_from('>f', s.b, s.p)[0]; s.p += 4; return v
    def pstr(s): n = s.i8(); v = s.b[s.p:s.p + n].decode('latin1'); s.p += n; return v


def parse(path):
    b = open(path, 'rb').read()
    r = R(b)
    assert b[:4] == b'SCgf'
    r.p = 4
    ver = r.i32(); nd = r.i16()
    I = r.i32 if ver >= 2 else r.i16
    defs = []
    for _ in range(nd):
        name = r.pstr()
        K = I(); consts = [r.f32() for _ in range(K)]
        P = I(); r.p += 4 * P
        N = I()
        for _ in range(N): r.pstr(); I()
        U = I(); ugens = []
        for _ in range(U):
            cls = r.pstr(); rate = r.i8(); ni = I(); no = I(); sp = r.i16()
            ins = tuple((I(), I()) for _ in range(ni))
            r.p += no
            ugens.append((cls, rate, sp, ins, no))
        V = r.i16()
        for _ in range(V):
            r.pstr(); r.p += 4 * P
        defs.append((name, consts, P, ugens))
    return defs



GROUPS = [
    ('rng', r'.*Noise.*|.*Rand.*|Dust2?|.*Chaos.*|Crackle|Logistic|.*Gendy.*|Hasher|CoinGate|TChoose|TWChoose|RandSeed|RandID|Grain.*|TGrains.*|.*N$|.*L$|.*C$'),
    ('demand', r'D[a-z]\w*|Demand|Duty|TDuty|DemandEnvGen'),
    ('buf', r'.*Buf.*|FFT|IFFT|PV_.*|Unpack.*|Pack.*|FFTTrigger|PartConv|Convolution.*|Warp1|Index.*|Shaper|Osc|OscN|COsc|VOsc|VOsc3|Tap|DiskIn|DiskOut|VDiskIn'),
    ('io', r'In|InFeedback|LagIn|InTrig|.*Out.*|LocalIn|SendReply|SendTrig|SendPeakRMS|Poll|Free.*|Done.*|Pause.*|DetectSilence'),
    ('ctl', r'Control|AudioControl|TrigControl|LagControl'),
]
GROUPS = [(g, re.compile('^(' + r + ')$')) for g, r in GROUPS]
# deterministic functions of their inputs (may hold state): shareable, and removable when unread
DET = re.compile(r'^(BinaryOpUGen|UnaryOpUGen|MulAdd|Sum3|Sum4|Select|Clip|Wrap|Fold|LinExp|LinLin|ExpLin|InRange|'
                 r'Lag|Lag2|Lag3|LagUD|Lag2UD|Lag3UD|VarLag|Ramp|Slew|OnePole|OneZero|LPF|HPF|BPF|BRF|RLPF|RHPF|Resonz|Ringz|Formlet|'
                 r'SinOsc|FSinOsc|Saw|Pulse|LFSaw|LFPulse|LFTri|LFPar|LFCub|VarSaw|SyncSaw|Formant|Blip|Impulse|Phasor|Sweep|'
                 r'DelayN|DelayL|DelayC|CombN|CombL|CombC|AllpassN|AllpassL|AllpassC|LeakDC|Pan2|PanAz|XFade2|LinXFade2|'
                 r'MidEQ|BPeakEQ|BLowShelf|BHiShelf|BLowPass|BHiPass|BBandPass|BAllPass|SOS|FOS|TwoPole|TwoZero|Integrator|Decay|Decay2|'
                 r'Sanitize|Schmidt|DegreeToKey|ModDif|MoogFF|K2A|A2K|T2A|T2K|DC|Latch|Gate|Trig|Trig1|TDelay|Timer|ToggleFF|SetResetFF|'
                 r'PulseCount|Stepper|PulseDivider|Changed|HPZ1|HPZ2|LPZ1|LPZ2|Slope|Peak|RunningMax|RunningMin|Amplitude|EnvGen|Linen|Line|XLine|'
                 r'BlockSize|SampleRate|SampleDur|ControlRate|ControlDur|RadiansPerSample|NumOutputBuses|NumInputBuses|NumAudioBuses|NumControlBuses|'
                 r'Median|Compander|Limiter|Normalizer|FreqShift|Hilbert|PitchShiftX|Rotate2|Balance2|APF|Lag.*|SVF|DFM1|BMoog|VarShapeOsc|TrigAvg|PanX)$')
# note: the DelayN/L/C, CombN.. names also match rng's ".*N$" etc; DET is tested first.


def group(cls):
    if DET.match(cls): return None
    for g, r in GROUPS:
        if r.match(cls): return g
    return 'other'


# The classes OceanodeShare merges (Oceanode/oceanodeShare.sc); every other UGen is one-to-one in both builds
SHARED = set(re.findall(r'"([A-Za-z0-9]+)"', (ADDON / 'synthdefs/Oceanode/oceanodeShare.sc').read_text().split('Set.newFrom(#[')[1].split(']);')[0]))
# UGens that are not merged but may see their inputs' buffers change, and do not mind: scsynth never lets
# them share a buffer with an input (DefineSimpleCantAliasUnit in the server's plugins) ...
CANT_ALIAS = set('Balance2 BeatTrack BeatTrack2 DecodeB2 Demand DemandEnvGen Duty GrainBuf GrainFM GrainIn GrainSin PanAz PanB2 PartConv PlayBuf TDuty TGrains Warp1'.split())
# ... or alias_test.py found their output the same with and without a shared buffer.
TESTED = set('BufRd Hasher HenonL LorenzL QuadL StandardL'.split())


def alias_patterns(ugens):
    """scsynth gives a UGen's audio output the wire buffer of an input that is read for the last time by that
    UGen (SC_GraphDef.cpp, DoBufferColoring). A UGen that reads an input after writing its output (EnvGen.ar
    with audio-rate inputs does) then behaves differently, so sharing must not change which inputs those are.
    Returns, per UGen, the input slots its outputs may share a buffer with."""
    n = len(ugens); refs = collections.Counter()
    for (cls, rate, sp, ins, no) in ugens:
        for (a, o) in ins:
            if a >= 0: refs[(a, o)] += 1
    out = [()] * n
    for j, (cls, rate, sp, ins, no) in enumerate(ugens):
        if rate == 3: continue                      # demand-rate UGens never release
        dying = []
        for i in range(len(ins) - 1, -1, -1):
            a, o = ins[i]
            if a >= 0 and ugens[a][1] == 2:
                refs[(a, o)] -= 1
                if refs[(a, o)] == 0: dying.append(i)
        if rate == 2 and no > 0: out[j] = tuple(sorted(dying)[:no])
    return out


INTERN = {}
def vid(key):
    v = INTERN.get(key)
    if v is None: v = INTERN[key] = len(INTERN)
    return v


def signature(ugens, consts):
    n = len(ugens)
    users = [0] * n
    for u in ugens:
        for (a, o) in u[3]:
            if a >= 0: users[a] += 1
    live = [True] * n
    for i in range(n - 1, -1, -1):
        cls, rate, sp, ins, no = ugens[i]
        if users[i] == 0 and no > 0 and group(cls) is None:
            live[i] = False
            for (a, o) in ins:
                if a >= 0: users[a] -= 1
    # Demand-rate UGens run when their consumer pulls them, not in graph order: number each one by when a
    # walk from the outputs (in order, inputs in slot order) first reaches it, so the numbering follows the
    # structure and not sclang's sort.
    reach = {}; seen = [False] * n
    for root in [i for i in range(n) if live[i] and group(ugens[i][0]) == 'io']:
        stack = [root]
        while stack:
            i = stack.pop()
            if seen[i]: continue
            seen[i] = True
            if group(ugens[i][0]) == 'demand': reach[i] = len(reach)
            stack.extend(a for (a, o) in reversed(ugens[i][3]) if a >= 0)
    order = sorted(range(n), key=lambda i: (0, i))
    ids = [None] * n; sig = collections.defaultdict(list); count = collections.Counter(); nlive = 0; distinct = set(); dsig = {}
    alias = alias_patterns(ugens); strict = collections.Counter(); loose = collections.defaultdict(set)
    for i, (cls, rate, sp, ins, no) in enumerate(ugens):
        if not live[i]: continue
        if group(cls) == 'demand' and i in reach:
            inp = tuple((ids[a], o) if a >= 0 else ('c', consts[o]) for (a, o) in ins)
            ids[i] = vid((cls, rate, sp, inp, no, 'demand', reach[i])); dsig[reach[i]] = ids[i]; distinct.add(ids[i]); nlive += 1
            continue
        nlive += 1
        inp = tuple((ids[a], o) if a >= 0 else ('c', consts[o]) for (a, o) in ins)
        g = group(cls)
        if g is None:
            ids[i] = vid((cls, rate, sp, inp, no))
        else:
            # Buffer UGens on a LocalBuf only have to keep their order among the UGens of that same buffer
            # (sclang's sort may interleave the channels differently); everything else keeps one order per group.
            res = g
            if g == 'buf' and cls != 'LocalBuf' and ins and ins[0][0] >= 0 and ugens[ins[0][0]][0] == 'LocalBuf':
                res = ('localbuf', ids[ins[0][0]])
            ids[i] = vid((cls, rate, sp, inp, no, res, count[res])); count[res] += 1
            sig[res].append(ids[i])
        distinct.add(ids[i])
    for i, (cls, rate, sp, ins, no) in enumerate(ugens):
        if not live[i] or rate != 2: continue
        if cls in SHARED: loose[ids[i]].add(alias[i])
        elif cls not in CANT_ALIAS and cls not in TESTED: strict[(ids[i], alias[i])] += 1
    sig = dict(sig); sig['demand-reached'] = [dsig[k] for k in sorted(dsig)]
    sig['buffer sharing of unmerged UGens'] = sorted(strict.items())
    return sig, n, len(distinct), loose


def sclang(run_args, tree, timeout=3600):
    conf = S / f'conf_{tree}.yaml'
    if not conf.exists():
        t = (OA / 'tmp/synthdefCompiler/sclang_conf.yaml').read_text()
        t = t.replace(str(OA / 'SynthdefSources/Oceanode') + '"', str(TREES[tree] / 'Oceanode') + '"')
        assert str(TREES[tree] / 'Oceanode') in t
        conf.write_text(t)
    r = subprocess.run([str(SCLANG), '-l', str(conf)] + run_args, capture_output=True, text=True, timeout=timeout,
                       stdin=subprocess.DEVNULL, env={'HOME': str(S / 'home'), 'PATH': '/usr/bin:/bin'})
    return r.stdout


def compile_creator(tree, rel, n, variables=()):
    out = S / 'out' / tree
    out.mkdir(parents=True, exist_ok=True)
    before = {p: p.stat().st_mtime_ns for p in out.rglob('*.scsyndef')}
    # Same language-side random numbers in both builds (some sources call .rand while building)
    wrap = S / f'exact_{tree}.scd'
    wrap.write_text('thisThread.randSeed = 20261214;\n"%s".load;\n' % (TREES[tree] / 'Oceanode/compileExact.scd'))
    log = sclang([str(wrap), str(out), str(TREES[tree] / rel), str(n)] + [str(v) for v in variables], tree)
    if 'COMPILE_EXACT_OK' not in log or 'ERROR' in log: raise SystemExit(f'compile failed {tree} {rel} {n}\n' + log[-3000:])
    new = [p for p in out.rglob('*.scsyndef') if before.get(p) != p.stat().st_mtime_ns]
    assert new, log[-2000:]
    return new


def compile_script(tree, rel, edits=()):
    """Defaults script: run a copy (loops cut by `edits`) from its own work folder."""
    work = S / 'out' / (tree + '_scripts') / pathlib.Path(rel).stem
    shutil.rmtree(work, ignore_errors=True); work.mkdir(parents=True)
    t = (TREES[tree] / rel).read_text()
    for a, b in edits:
        assert a in t, a
        t = t.replace(a, b)
    (work / 'src.scd').write_text(t)
    (work / 'run.scd').write_text('thisThread.randSeed = 20261214;\n"%s".load;\n"SCRIPT_DONE".postln;\n0.exit;\n' % (work / 'src.scd'))
    log = sclang([str(work / 'run.scd')], tree)
    if 'SCRIPT_DONE' not in log or 'ERROR' in log: raise SystemExit(f'script failed {tree} {rel}\n' + log[-3000:])
    return sorted(work.rglob('*.scsyndef'))


def compare(a, b, verbose=True):
    da = {d[0]: d for d in parse(a)}; db = {d[0]: d for d in parse(b)}
    ok = True
    for name in da:
        (_, ca, pa, ua), (_, cb, pb, ub) = da[name], db[name]
        sa, na, la, loose_a = signature(ua, ca); sb, nb, lb, loose_b = signature(ub, cb)
        same = sa == sb and pa == pb
        # merged UGens: a merged copy should share buffers the way one of the copies it replaces did
        moved = sum(1 for k, v in loose_b.items() if not v <= loose_a.get(k, set()))
        ok &= same
        if verbose:
            print(f"{'SAME ' if same else 'DIFF '} {name}: UGens {na} -> {nb}  (distinct after sharing {la} / {lb})" + (f"  merged UGens with new buffer sharing: {moved}" if moved else ""))
            if not same:
                for g in set(sa) | set(sb):
                    x, y = sa.get(g, []), sb.get(g, [])
                    if x != y: print(f'   {g}: {len(x)} vs {len(y)}; first mismatch at', next((i for i, (p, q) in enumerate(zip(x, y)) if p != q), min(len(x), len(y))))
    return ok


def check_creator(rel, ns, variables=()):
    ok = True
    for n in ns:
        A = {p.name: p for p in compile_creator('base', rel, n, variables)}
        B = {p.name: p for p in compile_creator('new', rel, n, variables)}
        assert set(A) == set(B), (A, B)
        for k in A: ok &= compare(A[k], B[k])
    return ok


def check_script(rel, edits=()):
    A = {p.name: p for p in compile_script('base', rel, edits)}
    B = {p.name: p for p in compile_script('new', rel, edits)}
    assert set(A) == set(B) and A, (sorted(A), sorted(B))
    return all([compare(A[k], B[k]) for k in sorted(A)])


if __name__ == '__main__':
    if len(sys.argv) < 3: raise SystemExit(__doc__)
    prepare()
    kind, rel = sys.argv[1], sys.argv[2]
    if kind == 'creator': ok = check_creator(rel, [int(x) for x in sys.argv[3].split(',')], sys.argv[4].split(',') if len(sys.argv) > 4 else ())
    else: ok = check_script(rel, [tuple(e.split('=>')) for e in sys.argv[3:]])
    print('RESULT', 'EQUIVALENT' if ok else 'NOT EQUIVALENT')
