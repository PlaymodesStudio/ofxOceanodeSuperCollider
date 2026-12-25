#!/usr/bin/env python3
# Per-voice modulation of PolycombBetaBox (the \modon / \mpitch ... inputs of polycombbetabox.scd): old build against
# new build, offline.
#
#   pvmod_test.py <scratch> null [step]     every step-th bank preset (default 1: all), no modulation: old vs new
#   pvmod_test.py <scratch> mod             the modulation inputs: same value for every voice (old vs new), per-voice values
#   pvmod_test.py <scratch> cpu             render time of old and new (no modulation, and new with it read per voice)
#   pvmod_test.py <scratch> modcpu          render time of one LFO + one route, 1 voice and 24 voices
#   pvmod_test.py <scratch> e2e             the whole chain: ModLfoX24 (Spread 1) -> ModRoute24 -> \mlevel; each voice's level phase
#   pvmod_test.py <scratch> gate            ModGate24 with the gate cable mapped to every voice ("/n_set gate_ar [a<bus> x 24]")
#
# Environment for null: PV_NAME (the build, default PolycombBetaBox4), PV_APP=1 (old \modon 1 / new \modon 2 with the
# bus controls set and nothing written: the node with an empty matrix), PV_OFFSET (first preset of every step-th).
#
# <scratch> holds  out_base/PolycombBetaBox/  the builds to compare against (a copy of the installed ones)
#                  out_new/PolycombBetaBox/   the builds under test
# each with PolycombBetaBox4.scsyndef and pcbSeed.scsyndef (seed.scd: the server's random generator from a fixed seed;
# without it two renders never draw the same). The buses are written by PvBus* helper SynthDefs this script compiles
# into both folders with the app's sclang.
import sys, os, json, struct, subprocess, time, math
import numpy as np
from multiprocessing import Pool

R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # (this file in tools/polycombbeta/)
sys.path.insert(0, R + '/tools/polycombbeta'); sys.path.insert(0, R + '/tools/sandglassdust')
import bank
from nrtlib import bundle
sys.path.insert(0, R + '/tools/polycombbeta/pitchdesign')
import pitchlib                      # the node's pitch model: a sound's old pitch controls as the arrays of builds since the pitch map
from nullrender import msg           # (OSC arrays: \\pgeo \\pset ...)

SC = os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider')
BANKS = SC.replace('/Supercollider', '') + '/nodeSnapshots/PolycombBetaBox/banks'
import census                        # (pitchdesign/: the banks as the older controls, census.BANKS, once the app's hold map settings)
BANKS = str(census.BANKS)
SR = 44100
NV = 24
BY = {c['key']: c for c in bank.sound_controls() + bank.legacy_pitch_controls()}
TARGETS = ['mpitch', 'mcut', 'mprecut', 'mres', 'mmix', 'mcombpitch', 'mdetune', 'mviba', 'mlevel', 'mamp']
BUS0 = 100          # the first target's bus; each target 32 channels on (the node's stride)
STRIDE = 32


def bus(target): return BUS0 + TARGETS.index(target) * STRIDE


_KIND = {}


def takes_arrays(defdir, name):
    """a build since the pitch map (2026-12-25) takes the pitch as \\pgeo \\pset \\pseq \\ptab, not the old named controls"""
    key = (defdir, name)
    if key not in _KIND:
        _KIND[key] = b'\x04pset' in open(os.path.join(defdir, name + '.scsyndef'), 'rb').read()
    return _KIND[key]


DEFAULTS = {c['sc']: c['def'] for c in bank.sound_controls() + bank.legacy_pitch_controls()}


def for_build(defdir, name, controls):
    """the controls as the build takes them: the old pitch controls (with the others' defaults) through the node's model"""
    if not takes_arrays(defdir, name): return controls
    full = dict(DEFAULTS); full.update(controls); full.pop('bpm', None)
    out = pitchlib.new_controls(full)
    for k in list(out):
        if k not in controls and k in DEFAULTS and k not in ('oscdet', 'combdet'): del out[k]   # (what the sound did not set stays the build's default)
    return out


def render(defdir, out, controls, events=(), dur=5.0, note=57, gate_off=None, name='PolycombBetaBox4'):
    """events: (time, osc message) pairs added to the score; the synth is node 1000, made at 0.05, gate at 0.2"""
    ev = [(0.0, msg('/s_new', 'pcbSeed', 999, 0, 0))]
    args = [name, 1000, 0, 0, 'out', 0, 'gate', 0.0, 'pitch', float(note)]
    for k, v in for_build(defdir, name, controls).items(): args += [k, [float(x) for x in v] if isinstance(v, (list, tuple)) else float(v)]
    ev.append((0.05, msg('/s_new', *args)))
    ev.append((0.2, msg('/n_set', 1000, 'gate', 1.0)))
    ev.append((dur - 2.0 if gate_off is None else gate_off, msg('/n_set', 1000, 'gate', 0.0)))
    ev += list(events)
    ev.append((dur, msg('/g_freeAll', 0))); ev.append((dur + 0.01, msg('/c_set', 0, 0)))
    ev.sort(key=lambda e: e[0])
    with open(out + '.osc', 'wb') as f:
        for t, m in ev:
            b = bundle(t, [m]); f.write(struct.pack('>i', len(b)) + b)
    E = SC + '/Extensions/'
    cmd = [SC + '/Scsynth/bin/scsynth', '-N', out + '.osc', '_', out, str(SR), 'WAV', 'float', '-o', '4', '-U',
           SC + '/Scsynth/bin/plugins:' + E + 'OceanodeAnalog:' + E + 'OceanodePrimitives:' + E + 'Oceanode', '-m', '262144']
    env = dict(os.environ); env['SC_SYNTHDEF_PATH'] = defdir
    t0 = time.time()
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900, env=env)
    took = time.time() - t0
    bad = [l for l in (r.stdout + r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'not found' in l]
    if bad: print('scsynth:', bad[:3], flush=True)
    b = open(out, 'rb').read(); i = b.index(b'data')
    a = np.frombuffer(b[i + 8:], '<f4').reshape(-1, 4).copy()
    os.remove(out); os.remove(out + '.osc')
    render.took = took
    return a


def slots():
    out = []
    for bn in ('SELECTED', 'Bank 2', '2018', 'Factory'):
        j = json.load(open(BANKS + '/%s.json' % bn))
        for i, s in enumerate(j['slots']):
            if s: out.append((bn, i, s))
    return out


def controls_of(slot): return {BY[k]['sc']: v for k, v in slot.items() if k in BY and BY[k]['sc'] != 'bpm'}


# ── null test ────────────────────────────────────────────────────────────────
NAME = os.environ.get('PV_NAME', 'PolycombBetaBox4')
APP = os.environ.get('PV_APP', '0') == '1'     # 1: as the node plays it with an empty matrix: old \modon 1, new \modon 2, buses set (nothing written)


def _null_one(job):
    S, n, bn, i, s = job
    c = controls_of(s)
    ca, cb, ev = c, c, []
    if APP:
        ca = dict(c, modon=1); cb = dict(c, modon=2); ev = [(0.05, msg('/n_set', 1000, *bus_args()))]
    a = render(S + '/out_base/PolycombBetaBox', '%s/n%d_a.wav' % (S, n), ca, ev, name=NAME)
    b = render(S + '/out_new/PolycombBetaBox', '%s/n%d_b.wav' % (S, n), cb, ev, name=NAME)
    m = min(len(a), len(b))
    return bn, i, str(s.get('name'))[:28], float(np.abs(a).max()), float(np.abs(a[:m] - b[:m]).max()), len(a) == len(b)


def null(S, step):
    alls = slots()
    off = int(os.environ.get('PV_OFFSET', '0'))
    jobs = [(S, n, bn, i, s) for n, (bn, i, s) in enumerate(alls[off::step])]
    print('build', NAME, '| app mode' if APP else '| modon 0', '| every', step, 'from', off)
    worst = 0; silent = 0; differ = []
    with Pool(max(1, (os.cpu_count() or 4) - 2)) as pool:
        for bn, i, name, pk, d, same in pool.imap(_null_one, jobs):
            worst = max(worst, d); silent += pk < 1e-6
            if d > 0 or not same: differ.append((bn, i, name, d))
            print('%-9s %3d %-28s peak %.4f  max |new-old| %g' % (bn, i, name, pk, d), flush=True)
    print('presets', len(jobs), 'of', len(alls), '| silent renders', silent, '| differing', len(differ), '| worst difference', worst)
    for d in differ: print('  DIFFERS', d)
    return worst


# ── the modulation inputs ────────────────────────────────────────────────────
HELPERS = r'''
// PvBusLfo: one sine for every channel of a bus (n channels) / PvBusSet: a constant per channel, set with /n_setn \v
SynthDef(\PvBusLfo, { |out = 0, n = 1, freq = 1, amp = 1, add = 0|
    var s = SinOsc.kr(freq) * amp + add;
    Out.kr(out, s ! 32 * ((0 .. 31) < n));
}).writeDefFile("%s");
SynthDef(\PvBusSet, { |out = 0| Out.kr(out, \v.kr(0 ! 32)); }).writeDefFile("%s");
'''


def helpers(S):
    src = ''.join(HELPERS % (S + '/out_%s/PolycombBetaBox' % k, S + '/out_%s/PolycombBetaBox' % k) for k in ('base', 'new'))
    open(S + '/pvhelpers.scd', 'w').write('(\n' + src + '\n"PV_DONE".postln; 0.exit;\n)\n')
    conf = S + '/conf.yaml'
    if not os.path.exists(conf):
        open(conf, 'w').write('includePaths:\n' + ''.join('  - %s\n' % (R + p) for p in (
            '/sclang/SCClassLibrary', '/synthdefs/Oceanode', '/ugens/OceanodeAnalog', '/ugens/OceanodePrimitives')) + 'excludeDefaultPaths: true\n')
    os.makedirs(S + '/home', exist_ok=True)
    env = dict(os.environ); env['HOME'] = S + '/home'
    r = subprocess.run([SC + '/Sclang/osx/sclang', '-l', conf, S + '/pvhelpers.scd'], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120, env=env)
    assert 'PV_DONE' in r.stdout, r.stdout[-2000:]


def bus_args():
    a = []
    for t in TARGETS: a += [t, float(bus(t))]
    return a


def lfo_events(target, freq, amp, add=0.0, n=1):
    """a sine on the first n channels of the target's bus, before the synth (added to the head at 0.01)"""
    return [(0.01, msg('/s_new', 'PvBusLfo', 900 + TARGETS.index(target), 0, 0, 'out', float(bus(target)), 'n', float(n), 'freq', float(freq), 'amp', float(amp), 'add', float(add)))]


def set_events(target, values, at=0.01, node=None):
    node = node or 950 + TARGETS.index(target)
    v = list(values) + [0.0] * (32 - len(values))
    return [(at, msg('/s_new', 'PvBusSet', node, 0, 0, 'out', float(bus(target)))), (at, msg('/n_setn', node, 'v', 32, *[float(x) for x in v]))]


def pitches_of(x, lo=40.0, hi=4000.0, count=NV, floor_db=-40.0):
    """the strongest spectral lines of a mono signal as MIDI pitches (parabolic peak of a long Hann FFT)"""
    n = len(x); w = np.hanning(n); X = np.abs(np.fft.rfft(x * w, 8 * n)); f = np.fft.rfftfreq(8 * n, 1 / SR)   # 8x zero-padded
    keep = (f >= lo) & (f <= hi); mag = np.where(keep, X, 0)
    peaks = [k for k in range(2, len(mag) - 2) if mag[k] > mag[k - 1] and mag[k] >= mag[k + 1] and mag[k] > mag.max() * 10 ** (floor_db / 20)]
    peaks.sort(key=lambda k: -mag[k])
    out = []
    for k in peaks[:count]:
        a, b, c = np.log(mag[k - 1] + 1e-30), np.log(mag[k] + 1e-30), np.log(mag[k + 1] + 1e-30)
        d = 0.5 * (a - c) / (a - 2 * b + c); fr = (k + d) * SR / (8 * n)
        out.append((69 + 12 * math.log2(fr / 440), 20 * math.log10(mag[k] / mag.max())))
    return sorted(out)


# a plain sound for the measurements: 24 sines, one pitch, no resonator, no built-in LFO, filters open, no random pitch
PLAIN = {'oscwave': 4, 'oscshape': 0, 'osclfo1': 0, 'osckey': 0, 'combmix': 0, 'combmixmod': 0, 'combmixlfo1': 0, 'combkey': 0,
         'pretrem': 0, 'posttrem': 0, 'pretremlfo1': 0, 'posttremlfo1': 0, 'premod1': 0, 'premod2': 0, 'postmod1': 0, 'postmod2': 0,
         'precut': 135, 'cut': 1, 'postres': 0, 'preres': 0, 'pretype': 2, 'posttype': 2, 'oscdet': 0, 'oscdetrnd': 0, 'combdet': 0, 'combdetrnd': 0,
         'oscvib': 0, 'combvib': 0, 'fmamp': 0, 'fmlfo2': 0, 'mono1amt': 0, 'mono2amt': 0, 'gpitch': 0, 'osctrans': 0, 'oscstep': 0, 'oscrand': 0,
         'combstep': 0, 'combrand': 0, 'level': 1, 'velocity': 127, 'attack': 0.001, 'decay': 0.001, 'sustain': 1, 'release': 0.05,
         'stereo': 0, 'voices': 24, 'osclevel': 1, 'oscoctrand': 0, 'comboctrand': 0, 'osckeyrand': 0, 'combkeyrand': 0}


def known(c):
    names = {x['sc'] for x in bank.sound_controls() + bank.legacy_pitch_controls()}
    return {k: v for k, v in c.items() if k in names}


def mod(S):
    helpers(S)
    base, new = S + '/out_base/PolycombBetaBox', S + '/out_new/PolycombBetaBox'
    alls = slots()
    ok = True

    # 1. the same value on every voice: old (reads one channel) against new, \modon 1 and \modon 2 with 24 equal channels
    print('── 1. one value for all voices: old build against new build, through the buses ──')
    cases = [('Pitch +-7 st 0.7 Hz', [('mpitch', 0.7, 7, 0)]),
             ('Cut +-0.3 2 Hz', [('mcut', 2.0, 0.3, 0)]),
             ('Pre Cut +-30 st 3 Hz', [('mprecut', 3.0, 30, 0)]),
             ('Resonance +0.4 1 Hz', [('mres', 1.0, 0.2, 0.2)]),
             ('Comb Mix +-0.3 1.3 Hz', [('mmix', 1.3, 0.3, 0)]),
             ('Comb Pitch +-12 st 0.5 Hz', [('mcombpitch', 0.5, 12, 0)]),
             ('Detune 0..1 0.4 Hz', [('mdetune', 0.4, 0.5, 0.5)]),
             ('Vib A 0..1 0.3 Hz', [('mviba', 0.3, 0.5, 0.5)]),
             ('Level +-1 4 Hz', [('mlevel', 4.0, 1.0, 0)]),
             ('Amp +-1.5 5 Hz', [('mamp', 5.0, 1.5, 0)]),
             ('all ten at once', [('mpitch', 0.7, 7, 0), ('mcut', 2.0, 0.3, 0), ('mprecut', 3.0, 30, 0), ('mres', 1.0, 0.2, 0.2), ('mmix', 1.3, 0.3, 0),
                                  ('mcombpitch', 0.5, 12, 0), ('mdetune', 0.4, 0.5, 0.5), ('mviba', 0.3, 0.5, 0.5), ('mlevel', 4.0, 1.0, 0), ('mamp', 5.0, 1.5, 0)])]
    presets = [alls[k] for k in (0, 37, 131, 200, 290)]
    worst = 0
    for bn, i, s in presets:
        c = controls_of(s); c['vibf'] = max(c.get('vibf', 0), 0.3)
        for label, lfos in cases:
            row = []
            for modon, n, d in ((1, 1, base), (1, 1, new), (2, NV, new), (2, 1, new)):
                ev = []
                for t, fr, amp, add in lfos: ev += lfo_events(t, fr, amp, add, n)
                cc = dict(c); cc['modon'] = modon
                ev.append((0.05, msg('/n_set', 1000, *bus_args())))
                # the bus numbers as creation arguments would be cleaner; /n_set in the same block as /s_new does the same
                row.append(render(d, '%s/m_%d.wav' % (S, len(row)), cc, ev))
            old, new1, new2, new2one = row
            # the reference without modulation: the case must move the sound, or it proves nothing
            ref = render(base, S + '/m_ref.wav', dict(c, modon=0))
            moved = float(np.abs(old - ref).max())
            d1 = float(np.abs(old - new1).max()); d2 = float(np.abs(old - new2).max()); worst = max(worst, d1, d2)
            print('%-9s %3d %-20s %-26s old-vs-unmodulated %.4f | new modon 1: %g | new modon 2, 24 equal channels: %g | (modon 2, only channel 0 written: %.4f)'
                  % (bn, i, str(s.get('name'))[:20], label, moved, d1, d2, float(np.abs(old - new2one).max())), flush=True)
    print('worst |new - old| with one value for all voices:', worst); ok = ok and worst == 0

    # 2. per-voice pitch: 24 sines at one pitch, each voice its own offset on the Pitch bus
    print('── 2. per-voice Pitch: voice V gets V - 1 semitones on its channel; the pitches that sound ──')
    c = known(PLAIN)
    for voices in (24, 8, 10):
        cc = dict(c, modon=2, voices=voices)
        offs = [float(k) for k in range(NV)]
        ev = set_events('mpitch', offs) + [(0.05, msg('/n_set', 1000, *bus_args()))]
        a = render(new, S + '/p.wav', cc, ev, dur=6.0, note=48)
        x = a[int(1.0 * SR):int(3.5 * SR), 0].astype(np.float64)
        got = pitches_of(x, count=voices, lo=60, hi=3000)
        base_pitch = min(p for p, _ in got)
        rel = [round(p - base_pitch, 2) for p, _ in got]
        want = [float(math.floor(v * NV / voices)) for v in range(voices)]
        err = max(abs(a - b) for a, b in zip(rel, want)) if len(rel) == len(want) else float('nan')
        print('Voices %2d: %d lines, lowest at MIDI %.2f; semitones above it: %s' % (voices, len(got), base_pitch, rel))
        print('           expected (channel floor((V-1) x 24 / Voices)): %s | largest error %.3f st' % (want, err))
        # (up to 0.05 st off: the ensemble's approximate pitch-to-frequency conversion on the Sine, p2fErr in the .scd,
        #  0 at each octave and growing through it; the lines are a semitone apart, so 0.06 cannot pick a wrong one)
        ok = ok and len(rel) == len(want) and err < 0.06
    # the same with \modon 1: every voice the first channel's value (0): one pitch
    a = render(new, S + '/p.wav', dict(c, modon=1), set_events('mpitch', [float(k) for k in range(NV)]) + [(0.05, msg('/n_set', 1000, *bus_args()))], dur=6.0, note=48)
    got = pitches_of(a[int(1.0 * SR):int(3.5 * SR), 0].astype(np.float64), count=NV, lo=60, hi=3000)
    strong = [p for p, db in got if db > -20]      # (the saturator's odd harmonics are lines too, far below)
    print('modon 1, same bus values: lines (MIDI, dB) %s; within 20 dB of the strongest: %s' % ([(round(p, 2), round(db, 1)) for p, db in got], [round(p, 2) for p in strong]))
    ok = ok and len(strong) == 1

    # voices half a semitone apart: all 24 lines inside 12 semitones, clear of the saturator's 3rd harmonics (+19 st)
    OFFS = [k * 0.5 for k in range(NV)]
    # 3. per-voice Level / Amp: each voice at its own pitch (from 2.) and its own level; the lines' levels
    print('── 3. per-voice Level (and Amp): voice V at (V - 1) / 2 semitones (below the 3rd harmonic of the lowest), Level value per voice; each line\'s level against voice 1 ──')
    for target, vals in (('mlevel', [-(k / 24.0) for k in range(NV)]), ('mamp', [(-1.0 if k % 2 else 0.5) for k in range(NV)]),
                         ('mlevel', [(-1.0 if k < 12 else 0.0) for k in range(NV)])):
        ev = set_events('mpitch', OFFS) + set_events(target, vals) + [(0.05, msg('/n_set', 1000, *bus_args()))]
        a = render(new, S + '/l.wav', dict(c, modon=2), ev, dur=6.0, note=72)
        evr = set_events('mpitch', OFFS) + [(0.05, msg('/n_set', 1000, *bus_args()))]
        r = render(new, S + '/l.wav', dict(c, modon=2), evr, dur=6.0, note=72)
        seg = slice(int(1.0 * SR), int(3.5 * SR))
        low = (min(p for p, _ in pitches_of(r[seg, 0].astype(np.float64), count=NV, lo=40, hi=3000)))   # voice 1's line

        def line_levels(x):
            n = len(x); w = np.hanning(n); X = np.abs(np.fft.rfft(x * w)); out = []
            for k in range(NV):
                f = 440 * 2 ** ((low + OFFS[k] - 69) / 12); b = int(round(f * n / SR)); out.append(X[b - 2:b + 3].max())
            return np.array(out)
        la, lr = line_levels(a[seg, 0].astype(np.float64)), line_levels(r[seg, 0].astype(np.float64))
        gain = la / lr
        if target == 'mlevel': want = np.array([max(0.0, 1 + v) for v in vals])
        else: want = np.array([min(2.0, max(0.0, 1 + v)) for v in vals])
        err = float(np.abs(gain - want).max())
        print('%s values %s' % (target, [round(v, 3) for v in vals]))
        print('   measured gain per voice %s' % [round(float(g), 3) for g in gain])
        print('   expected               %s | largest error %.4f' % ([round(float(g), 3) for g in want], err))
        ok = ok and err < 0.01

    # 4. per-voice Cut: voices at their own pitch, the post filter closed on the upper half only
    print('── 4. per-voice Cut: Cut -1 (closed) on voices 13..24 only; the lines\' levels against the open filter ──')
    vals = [(0.0 if k < 12 else -1.0) for k in range(NV)]
    cc = dict(c, modon=2, posttype=5)
    ev = set_events('mpitch', OFFS) + set_events('mcut', vals) + [(0.05, msg('/n_set', 1000, *bus_args()))]
    a = render(new, S + '/c.wav', cc, ev, dur=6.0, note=60)
    r = render(new, S + '/c.wav', cc, set_events('mpitch', OFFS) + [(0.05, msg('/n_set', 1000, *bus_args()))], dur=6.0, note=60)
    seg = slice(int(1.0 * SR), int(3.5 * SR))
    n = seg.stop - seg.start; w = np.hanning(n)
    A, Rf = np.abs(np.fft.rfft(a[seg, 0] * w)), np.abs(np.fft.rfft(r[seg, 0] * w))
    low = (min(p for p, _ in pitches_of(r[seg, 0].astype(np.float64), count=NV, lo=40, hi=4000)))   # voice 1's line
    db = []
    for k in range(NV):
        f = 440 * 2 ** ((low + OFFS[k] - 69) / 12); b = int(round(f * n / SR)); db.append(20 * math.log10((A[b - 2:b + 3].max() + 1e-12) / Rf[b - 2:b + 3].max()))
    print('   dB per voice: %s' % [round(x, 1) for x in db])
    ok = ok and max(abs(x) for x in db[:12]) < 0.1 and max(db[12:]) < -40
    print('ALL PROOFS PASS' if ok else 'SOMETHING FAILED')
    return ok


def cpu(S):
    helpers(S)
    base, new = S + '/out_base/PolycombBetaBox', S + '/out_new/PolycombBetaBox'
    alls = slots()
    dur = 62.0
    for k in (0, 131):
        bn, i, s = alls[k]; c = controls_of(s)
        t = {}
        for label, d, cc, ev in (('old', base, c, []), ('new, modon 0', new, c, []),
                                 ('old, modon 1 + LFO on Cut', base, dict(c, modon=1), lfo_events('mcut', 2.0, 0.2, 0, 1) + [(0.05, msg('/n_set', 1000, *bus_args()))]),
                                 ('new, modon 2 + LFO on Cut, 24 ch', new, dict(c, modon=2), lfo_events('mcut', 2.0, 0.2, 0, NV) + [(0.05, msg('/n_set', 1000, *bus_args()))])):
            best = 1e9
            for rep in range(3):
                render(d, S + '/cpu.wav', cc, ev, dur=dur, gate_off=dur - 1.0); best = min(best, render.took)
            t[label] = best
            print('%-9s %3d %-20s %-34s %.2f s for %.0f s of sound = %.2f %% of one core' % (bn, i, str(s.get('name'))[:20], label, best, dur, 100 * best / dur), flush=True)


def modcpu(S):
    """the modulation's own server synths for one LFO routed to one target: ModLfoX<N> + ModRoute<N>, N = 1 and 24
    (the installed Defaults/Modulation builds), 20 copies for 120 s each, against an empty score"""
    mdir = SC + '/Synthdefs/Defaults/Modulation'
    copies, dur = 20, 120.0

    def run(n, what='lfo'):
        ev = []
        for c in range(copies):
            if n and what == 'gate':   # the note's gate (always running): ModGate<N>, a gate pulse as Oceanode values
                ev.append((0.0, msg('/s_new', 'ModGate%d' % n, 2000 + c, 1, 0, 'out', 512 + c * 32, 'vel', 1000 + c * 64, 'rnd', 1032 + c * 64)))
            elif n:
                src, dst = 1000 + c * 64, 3000 + c * 64
                ev.append((0.0, msg('/s_new', 'ModLfoX%d' % n, 2000 + 2 * c, 1, 0, 'out', src, 'freq', 1.0 + c * 0.01)))
                ev.append((0.0, msg('/s_new', 'ModRoute%d' % n, 2001 + 2 * c, 1, 0, 'src', src, 'out', dst, 'amount', 0.5, 'scale', 1.0)))
        ev.append((dur, msg('/c_set', 0, 0)))
        with open(S + '/mc.osc', 'wb') as f:
            for t, m in ev:
                b = bundle(t, [m]); f.write(struct.pack('>i', len(b)) + b)
        env = dict(os.environ); env['SC_SYNTHDEF_PATH'] = mdir
        best = 1e9
        for rep in range(3):
            t0 = time.time()
            r = subprocess.run([SC + '/Scsynth/bin/scsynth', '-N', S + '/mc.osc', '_', S + '/mc.wav', str(SR), 'WAV', 'float', '-o', '2',
                                '-U', SC + '/Scsynth/bin/plugins', '-m', '262144', '-a', '4096'], capture_output=True, text=True, env=env)
            best = min(best, time.time() - t0)
            bad = [l for l in (r.stdout + r.stderr).split('\n') if 'FAIL' in l or 'not found' in l]
            if bad: print(bad[:2])
        return best
    empty = run(0)
    for n in (1, 24):
        t = run(n) - empty
        print('ModLfoX%d + ModRoute%d: %.3f s over the empty score for %d copies x %.0f s = %.4f %% of one core per LFO route'
              % (n, n, t, copies, dur, 100 * t / (copies * dur)), flush=True)
    for n in (1, 24):
        t = run(n, 'gate') - empty
        print('ModGate%d: %.3f s over the empty score for %d copies x %.0f s = %.4f %% of one core' % (n, t, copies, dur, 100 * t / (copies * dur)), flush=True)


# ── the whole chain, as the node runs it ─────────────────────────────────────
MODDEFS = SC + '/Synthdefs/Defaults/Modulation'


def amsg(addr, *args):
    """msg() with OSC arrays: '[' and ']' as arguments"""
    pad = lambda b: b + b'\0' * ((4 - len(b) % 4) % 4)
    tags = ','; data = b''
    for a in args:
        if isinstance(a, str) and a in ('[', ']'): tags += a
        elif isinstance(a, int): tags += 'i'; data += struct.pack('>i', a)
        elif isinstance(a, float): tags += 'f'; data += struct.pack('>f', a)
        else: tags += 's'; data += pad(a.encode() + b'\0')
    return pad(addr.encode() + b'\0') + pad(tags.encode() + b'\0') + data


def e2e(S):
    r"""ModLfoX24 (Classic, 0.25 Hz, Spread 1: voice i phase i / 24) -> ModRoute24 (bipolar, amount 0.5) -> \mlevel of the new
    build; every voice at its own pitch (\mpitch offsets) so its level can be followed in the spectrum"""
    import shutil
    D = S + '/e2edefs'; os.makedirs(D, exist_ok=True)
    for f in ('ModLfoX24', 'ModRoute24'): shutil.copy(MODDEFS + '/%s.scsyndef' % f, D)
    for f in ('PolycombBetaBox4', 'pcbSeed', 'PvBusSet'): shutil.copy(S + '/out_new/PolycombBetaBox/%s.scsyndef' % f, D)
    LFO_HZ, SRC, TBUS = 0.25, 1000, 2000
    OFFS = [k * 0.5 for k in range(NV)]
    ok = True
    for voices in (24, 8, 10):
        chans = [int(math.floor(v * NV / voices)) for v in range(voices)]
        c = known(PLAIN); c.update(modon=2, voices=voices)
        lfo = ['ModLfoX24', 800, 0, 0, 'out', float(SRC), 'transportbus', float(TBUS), 'freq', '[', *[LFO_HZ] * NV, ']',
               'phoff', '[', *[i / NV for i in range(NV)], ']', 'centered', 1.0, 'modeweights', '[', 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, ']']
        route = ['ModRoute24', 801, 3, 800, 'src', float(SRC), 'out', float(bus('mlevel')), 'bipolar', 1.0, 'amount', 0.5, 'scale', 1.0]
        ev = set_events('mpitch', OFFS) + [(0.01, amsg('/s_new', *lfo)), (0.01, amsg('/s_new', *route)), (0.05, msg('/n_set', 1000, *bus_args()))]
        x = render(D, S + '/e2e.wav', c, ev, dur=12.0, note=84, gate_off=11.5)[:, 0].astype(np.float64)
        win, hop = int(0.2 * SR), int(0.05 * SR); w = np.hanning(win); t0, t1 = int(1.0 * SR), int(11.0 * SR)
        low = min(p for p, _ in pitches_of(x[t0:t1], count=voices, lo=500, hi=4000))
        t, L = [], []
        for s0 in range(t0, t1 - win, hop):
            X = np.abs(np.fft.rfft(x[s0:s0 + win] * w)); row = []
            for ch in chans:
                b = int(round(440 * 2 ** ((low + OFFS[ch] - 69) / 12) * win / SR)); row.append(X[b - 1:b + 2].max())
            L.append(row); t.append((s0 + win / 2) / SR)
        t, L = np.array(t), np.array(L)
        A = np.stack([np.ones_like(t), np.cos(2 * np.pi * LFO_HZ * t), np.sin(2 * np.pi * LFO_HZ * t)], 1)
        res = []
        for k in range(voices):
            co = np.linalg.lstsq(A, L[:, k], rcond=None)[0]
            res.append((math.atan2(-co[2], co[1]) / (2 * math.pi), math.hypot(co[1], co[2]) / co[0]))
        rel = [((p - res[0][0]) % 1.0) for p, _ in res]
        want = [ch / NV for ch in chans]
        err = max(min(abs(a - b), 1 - abs(a - b)) for a, b in zip(rel, want))
        print('Voices %2d: each voice\'s level swing, phase after voice 1 (cycles): %s' % (voices, [round(r, 3) for r in rel]))
        print('           expected (its channel / 24: the LFO\'s Spread 1 phases):    %s | largest error %.4f cycles' % ([round(v, 3) for v in want], err))
        print('           depth (swing / mean): %.3f .. %.3f (Level +-0.5: 0.5)' % (min(d for _, d in res), max(d for _, d in res)))
        ok = ok and err < 0.01 and all(abs(d - 0.5) < 0.02 for _, d in res)
    print('E2E PASS' if ok else 'E2E FAILED')
    return ok


def gate(S):
    r"""ModGate24 as the node makes it with a gate cable: \gate_sel 0 at /s_new, then every voice's \gate_ar mapped to the
    cable's one channel; a pulse at 0.7 on the cable. All 24 gate channels must follow it; Random draws 24 values a note"""
    D = S + '/gatedefs'; os.makedirs(D, exist_ok=True)
    import shutil; shutil.copy(MODDEFS + '/ModGate24.scsyndef', D)
    src = (r'SynthDef(\PvGateSrc, { |out = 64| Out.ar(out, LFPulse.ar(2, 0, 0.5) * 0.7) }).writeDefFile("%s");' % D +
           r'SynthDef(\PvRec, { |g = 70, r = 200, v = 230| Out.ar(0, In.ar(g, 24)); Out.ar(24, K2A.ar(In.kr(r, 24))); Out.ar(48, K2A.ar(In.kr(v, 24))) }).writeDefFile("%s");' % D)
    open(S + '/pvgate.scd', 'w').write('(\n' + src + '\n"PV_DONE".postln; 0.exit;\n)\n')
    env = dict(os.environ); env['HOME'] = S + '/home'
    r = subprocess.run([SC + '/Sclang/osx/sclang', '-l', S + '/conf.yaml', S + '/pvgate.scd'], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=120, env=env)
    assert 'PV_DONE' in r.stdout, r.stdout[-2000:]
    ev = [(0.0, [msg('/s_new', 'PvGateSrc', 900, 0, 0, 'out', 64)]),
          (0.0, [amsg('/s_new', 'ModGate24', 901, 3, 900, 'out', 70, 'vel', 230, 'rnd', 200, 'gate_sel', 0.0, 'velocity', '[', *([1.0] * NV), ']'),
                 amsg('/n_set', 901, 'gate_ar', '[', *(['a64'] * NV), ']', 'gate_sel', 1.0)]),
          (0.0, [msg('/s_new', 'PvRec', 902, 3, 901)]), (2.0, [msg('/c_set', 0, 0)])]
    with open(S + '/gt.osc', 'wb') as f:
        for t, ms in ev:
            b = bundle(t, ms); f.write(struct.pack('>i', len(b)) + b)
    env = dict(os.environ); env['SC_SYNTHDEF_PATH'] = D
    subprocess.run([SC + '/Scsynth/bin/scsynth', '-N', S + '/gt.osc', '_', S + '/gt.wav', str(SR), 'WAV', 'float', '-o', '72', '-U', SC + '/Scsynth/bin/plugins'], capture_output=True, env=env)
    b = open(S + '/gt.wav', 'rb').read(); i = b.index(b'data'); a = np.frombuffer(b[i + 8:], '<f4').reshape(-1, 72); os.remove(S + '/gt.wav')
    g, rnd = a[:, :NV], a[:, NV:2 * NV]
    same = bool(np.all(g == g[:, :1])); top = float(g.max()); frac = float((g[:, 0] > 0).mean())
    draws = [len(set(np.round(rnd[int(t * SR)], 6))) for t in (0.1, 0.6, 1.1, 1.6)]
    print('gate: 24 channels identical %s, peak %.3f (the cable\'s 0.7), open %.3f of the time; Random: distinct values per note %s' % (same, top, frac, draws))
    ok = same and abs(top - 0.7) < 1e-6 and abs(frac - 0.5) < 0.01 and all(d == NV for d in draws)
    print('GATE PASS' if ok else 'GATE FAILED')
    return ok


if __name__ == '__main__':
    S = os.path.abspath(sys.argv[1]); what = sys.argv[2] if len(sys.argv) > 2 else 'null'
    if what == 'null': sys.exit(0 if null(S, int(sys.argv[3]) if len(sys.argv) > 3 else 1) == 0 else 1)
    if what == 'mod': sys.exit(0 if mod(S) else 1)
    if what == 'cpu': cpu(S)
    if what == 'modcpu': modcpu(S)
    if what == 'e2e': sys.exit(0 if e2e(S) else 1)
    if what == 'gate': sys.exit(0 if gate(S) else 1)
