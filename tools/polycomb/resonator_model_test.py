#!/usr/bin/env python3.14
"""PolycombBox's Resonator Models Comb2 / Color against PolycombBetaBox's resonator, offline. Needs numpy.

    python3.14 tools/polycomb/resonator_model_test.py [--candidate DIR] [--out DIR]

Two comparisons, both rendered with scsynth -N:

1. Unit: PCCombTwo1 / PCCombColor1 and a reference SynthDef that holds PolycombBetaBox's resonator lines as they are
   in synthdefs/Source/Special/polycombbetabox.scd, both fed the same signal (a saw plus noise, stopped after 2 s so
   the loop rings out). Reported: the largest sample difference relative to the peak. The loop gain of the reference
   is the ensemble converter's own (tools/polycombbeta/convert/conv_audio.comb2_gain), so the SynthDef's Feed table is
   checked against it.
2. Instruments: PolycombBox (one voice, built as the node builds it: preset_null_test.score) against the installed
   PolycombBetaBox1 with everything around its resonator neutral, at the same pitch, feedback, color and mix. The
   source (white noise, each instrument its own) stops at 2 s and the loops ring out. Reported per case: the level
   while the source plays, and from the ring-out the tooth frequencies (cents apart) and each tooth's decay (dB / s).

--candidate: the folder with the PCCombTwo / PCCombColor builds under test (default: the installed ones).
"""
import argparse, json, os, pathlib, struct, subprocess, sys, tempfile
import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/polycomb'))
sys.path.insert(0, str(ROOT / 'tools/polycombbeta/convert'))
import preset_null_test as T
import compile_candidate
try:
    from conv_audio import comb2_gain
except Exception:                      # the converter's law, should its module not import here
    def comb2_gain(feed):
        points = [0, 0.25, 0.6, 0.81, 0.88, 0.98, 0.99, 1.012]
        p = min(7.0, max(0.0, 8.0 * feed)); k = min(6, int(p))
        x = 0.989 * (points[k] + (p - k) * (points[k + 1] - points[k]))
        return round(min(0.9999, max(0.0, (1.0 - 10 ** (-7.0 * x / 20.0) * (1.0 - x)) * 0.9995)), 6)

def comb2_table(feed):
    """comb2_gain without its rounding to 6 decimals."""
    points = [0, 0.25, 0.6, 0.81, 0.88, 0.98, 0.99, 1.012]
    p = min(7.0, max(0.0, 8.0 * feed)); k = min(6, int(p))
    x = 0.989 * (points[k] + (p - k) * (points[k + 1] - points[k]))
    return min(0.9999, max(0.0, (1.0 - 10 ** (-7.0 * x / 20.0) * (1.0 - x)) * 0.9995))


SR = T.SR
BETA = T.SC / 'Synthdefs/Source/Special/PolycombBetaBox'
OFF = 2.0            # the source stops here
DUR = 7.0

REFERENCE = r'''
// PolycombBetaBox's resonator, its lines as they are in polycombbetabox.scd (one voice; x: the signal after PRE-CUT)
SynthDef(\pcboxRefComb, { |in = 0, out = 0, pr = 57, combtype = 0, combgain = 0.994, combfb = 0.99, combshelf = -0.5, color = 8, combmix = 1, combsat = 48|
    var x = In.ar(in, 1), satL = combsat.dbamp, combFreq = pr.clip(0, 135).midicps;
    var p2fErr = { |p|
        var th = p * (2pi / 12);
        (0.092 + (5.039 * th.sin) - (0.588 * th.cos) - (0.716 * (2 * th).sin) + (0.463 * (2 * th).cos)) * 0.01
    };
    var lpA = ((0.8 * pr) + 36 + (60 * (127 - color) / 127)).clip(0, 140).midicps;
    var xin, y, wA, wB, w, m;
    xin = OnePole.ar(x, 1 - (2pi * 3464 * SampleDur.ir));
    xin = xin - OnePole.ar(xin, exp(-2pi * 8.18 * SampleDur.ir));
    y = ReaktorComb2.arExact(xin, combFreq * p2fErr.(pr).midiratio, combgain, lpA, 131.7, combshelf);
    wA = y - OnePole.ar(y, exp(-2pi * 8.18 * SampleDur.ir));
    wB = ReaktorColorComb.arSat(x, combFreq, combfb, (127 - color).clip(0, 140).midicps, 0, satL);
    w = Select.ar(combtype, [wA, wB]);
    m = combmix.clip(0, 1);
    x = (x * (m * 0.5pi).cos) + (w * (m * 0.5pi).sin);
    x = x.clip(-4, 4);
    x = x * (1 - (x.abs / 8));
    Out.ar(out, x);
}).writeDefFile("%DIR%");
// the unit test's signal: a saw and noise for `stop` seconds
SynthDef(\pcboxRefSource, { |out = 0, freq = 110, amp = 0.05, noise = 0.05, stop = 2|
    var on = Line.kr(0, stop, stop) < stop;
    Out.ar(out, ((Saw.ar(freq) * amp) + WhiteNoise.ar(noise)) * K2A.ar(on));
}).writeDefFile("%DIR%");
"PCBOX COMPILE DONE".postln;
'''


def scsynth(events, defs, out, channels):
    osc = str(out) + '.osc'
    with open(osc, 'wb') as f:
        for d in defs:
            b = T.bundle(0.0, [T.msg('/d_recv', pathlib.Path(d).read_bytes() if not isinstance(d, bytes) else d)])
            f.write(struct.pack('>i', len(b)) + b)
        for t, msgs in sorted(events, key=lambda e: e[0]):
            b = T.bundle(t, msgs); f.write(struct.pack('>i', len(b)) + b)
    empty = pathlib.Path(out).parent / 'nodefs'; empty.mkdir(exist_ok=True)
    cmd = [str(T.SC / 'Scsynth/bin/scsynth'), '-N', osc, '_', str(out), str(SR), 'WAV', 'float', '-o', str(channels), '-i', '0',
           '-U', T.plugin_path(), '-m', '262144', '-w', '4096', '-n', '4096']
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900, env=dict(os.environ, SC_SYNTHDEF_PATH=str(empty)))
    bad = [l for l in (r.stdout + r.stderr).split('\n') if any(w in l for w in ('FAILURE', 'not found', 'not installed', 'rror', 'exceeded'))]
    if bad or r.returncode: raise SystemExit('scsynth: ' + '; '.join(bad[:4]))
    b = pathlib.Path(out).read_bytes(); i = b.index(b'data')
    return np.frombuffer(b[i + 8:], '<f4').reshape(-1, channels).astype(np.float64)


# ── 1. unit ──────────────────────────────────────────────────────────────────────────────────────────────────────
def unit(work, folders):
    ref = work / 'ref'; ref.mkdir(parents=True, exist_ok=True)
    scd = ref / 'ref.scd'; scd.write_text(REFERENCE.replace('%DIR%', str(ref)))
    compile_candidate.sclang(ref, scd)
    seed = T.seed_def(work)
    rows = []
    cases = [('Comb2', dict(feed=f, color=c, mix=m, note=p)) for f, c, m, p in
             [(0.6, 8, 1, 57), (0.8, 8, 1, 57), (0.8, 60, 1, 57), (0.875, 8, 1, 57), (1.0, 8, 1, 45), (0.8, 8, 0.5, 70), (-0.8, 8, 1, 57)]]
    cases += [('Color', dict(feed=f, color=c, mix=m, note=p, sat=s)) for f, c, m, p, s in
              [(0.9, 8, 1, 57, 48), (0.99, 8, 1, 57, 48), (0.99, 60, 1, 57, 48), (0.99, 8, 0.5, 70, 48), (1.0, 8, 1, 57, 12),
               (1.05, 8, 1, 57, 12), (1.2, 8, 1, 45, 48), (-0.99, 8, 1, 57, 48)]]
    # Comb2 twice: against the gain the converter gives a Beta preset (rounded to 6 decimals), and against the same
    # table unrounded (what is left then is the last bit of the SynthDef's single-precision table)
    cases = [(m, c, e) for m, c in cases for e in ((False, True) if m == 'Comb2' else (False,))]
    for model, c, exact in cases:
        name = 'PCCombTwo1' if model == 'Comb2' else 'PCCombColor1'
        defs = [seed, ref / 'pcboxRefComb.scsyndef', ref / 'pcboxRefSource.scsyndef', T.find_def(name, folders)]
        feed = c['feed']
        mine = T.msg('/s_new', name, 1001, 1, 0, 'in', 16, 'out', 0, 'on', 1.0, 'note', 200, 'combmode', 1.0, 'combpitch', [float(c['note'])],
                     'combtranspose', [0.0], 'combdetune', [0.0], 'combglide', [0.0], 'combvibamt', [0.0], 'combfeed', [float(feed)],
                     'combmix', [float(c['mix'])], 'combcolor', [float(c['color'])], 'combshelf', [-0.5], 'satlevel', [float(c.get('sat', 48))],
                     'mcpitch', 300, 'mcfb', 300, 'mcmix', 300)
        gain = (comb2_table(abs(feed)) if exact else comb2_gain(abs(feed))) * (1 if feed >= 0 else -1)
        theirs = T.msg('/s_new', 'pcboxRefComb', 1002, 1, 0, 'in', 16, 'out', 1, 'pr', float(c['note']), 'combtype', 0.0 if model == 'Comb2' else 1.0,
                       'combgain', float(gain), 'combfb', float(feed), 'combshelf', -0.5, 'color', float(c['color']), 'combmix', float(c['mix']),
                       'combsat', float(c.get('sat', 48)))
        source = T.msg('/s_new', 'pcboxRefSource', 1000, 0, 0, 'out', 16, 'freq', 110.0, 'amp', 0.05, 'noise', 0.05, 'stop', OFF)
        ev = [(0.0, [T.msg('/s_new', 'pcboxSeed', 999, 0, 0, 'seed', 1234.0)]), (0.05, [source, mine, theirs]),
              (DUR, [T.msg('/g_freeAll', 0)]), (DUR + 0.01, [T.msg('/c_set', 0, 0.0)])]
        a = scsynth(ev, defs, work / 'unit.wav', 2)
        peak = np.abs(a[:, 1]).max(); d = np.abs(a[:, 0] - a[:, 1])
        tail = slice(int((OFF + 0.5) * SR), int((DUR - 0.2) * SR))
        rms = lambda x: 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-30)
        rows.append((model + (' unrounded' if exact else ''), c, peak, d.max(), rms(a[:int(OFF * SR), 0]) - rms(a[:int(OFF * SR), 1]), rms(a[tail, 1]), rms(a[tail, 0]) - rms(a[tail, 1])))
        print('unit %-6s%s feed %+5.3f color %3g mix %.1f note %2d sat %2d | peak %7.3f  max |box - beta lines| %9.2e (%s) | '
              'level while fed %+.4f dB, ring-out %+.4f dB (ring-out at %.1f dBFS)' % (
                  model, ' (gain unrounded)' if exact else '', feed, c['color'], c['mix'], c['note'], c.get('sat', 48), peak, d.max(),
                  'sample-identical' if d.max() == 0 else '%.1f dB re peak' % (20 * np.log10(d.max() / peak)),
                  rows[-1][4], rows[-1][6], rows[-1][5]), flush=True)
    return rows


# ── 2. the two instruments ───────────────────────────────────────────────────────────────────────────────────────
def box(work, folders, model, note, feed, color, mix, sat, amp, source='White', shelf=-0.5, off=OFF, dur=DUR):
    controls = {'Pitch_External': True, 'Drone': False, 'Amp_Attack': 0.001, 'Amp_Decay': 0.001, 'Amp_Sustain': 1.0, 'Amp_Release': 0.3,
                'Vel_Sens': 0.0, 'Saw': [0.0], source: [1.0], 'Osc_Amp': [float(amp)], 'Filter_On': False, 'Post_Filter_On': False,
                'Comb_On': True, 'Resonator_Model': model, 'Comb_Mode': 1, 'Comb_Pitch': [float(note)], 'Comb_Feedback': [float(feed)],
                'Comb_Mix': [float(mix)], 'Comb_Color': float(color), 'Comb_Shelf': float(shelf), 'Comb_Sat_Level': float(sat), 'Comb_Glide': 0.0,
                'Ring_Model': 1, 'Ring_Ratio': 1.0, 'LFO1_Model': 1, 'Osc_Map_Version': 2, 'Comb_Map_Version': 2}
    snap = {'controls': controls, 'voices': 1, 'lfos': 1, 'envs': 0, 'exts': 0, 'matrix': [], 'params': [{'key': '@span'}]}
    prep = T.prepare([('case', snap)], 1, note)[0]
    osc = 'PCOsc' + source + '1'
    opt = dict(channels=1, bpm=120, seed=1234, note=note, dur=dur, release=0.3, master=1.0, no_fx=True, no_seed=False, ids={},
               extra=[(off, lambda ids: T.msg('/n_setn', ids[osc], 'oscamp', 1, 0.0))] if off else [])
    ev, defs, notes = T.score(prep, snap, opt)
    data, problems = T.render(ev, defs, folders, work / 'box.wav', 1, work)
    if problems: raise SystemExit('PolycombBox render: ' + '; '.join(problems[:3]))
    return np.frombuffer(data, '<f4').astype(np.float64)


def beta(work, model, note, feed, color, mix, sat, amp, source='White', shelf=-0.5, off=OFF, dur=DUR):
    """PolycombBetaBox1, one voice, everything around its resonator neutral; both pitch sets on the incoming note."""
    c = dict(transpose=0, cut=1, viba=0, vibf=0, fine=0.5, bend=0.5, detune=0, level=1, velocity=127, attack=0.001, decay=0.001, sustain=1,
             release=0.05, ampcurve=1, voices=1, stereo=0, oscwave={'White': 5, 'Saw': 0}[source], oscshape=0, oscpw=0, fmamp=0, fmlfo2=0,
             osclfo1=0, osckey=0, osclevel=amp, pretype=5, precut=135, preres=0, premod1=0, premod2=0, posttype=2, postrnd=0, postres=0,
             postmod1=0, postmod2=0, postenv=16, postenva=0.001, postenvd=0.001, postenvs=1, postenvr=10, pretrem=0, posttrem=0,
             pretremlfo1=0, posttremlfo1=0, combtype=0 if model == 1 else 1, combgain=comb2_gain(abs(feed)) * (1 if feed >= 0 else -1),
             combfb=feed, combsat=sat, combshelf=shelf, color=color, combmix=mix, combmixlfo1=0, combmixmod=0, combkey=0, mixlaw=1,
             presatlfo1=0, ringamt=0, sublevel=0, outgain=0, mono1dest=0, mono2dest=0, mono1amt=0, mono2amt=0, lfo1am=0, lfo2am=0,
             deltagain=0, postdelta=0, oscdelta=0, combdelta=0, oscdet=0, oscdetrnd=0, oscvib=0, osclfo2=0, oscpitch=0, oscoct8=0, oscfine=0,
             combdet=0, combdetrnd=0, combvib=0, comblfo2=0, combpitch=0, comboct8=0, combfine=0, oscsinevib=0, gpitch=0, gtrans=0)
    args = ['PolycombBetaBox1', 1000, 0, 0, 'out', 0, 'gate', 0.0, 'pitch', 60.0]
    for k, v in c.items(): args += [k, float(v)]
    ext = [3.0, 7, 0, 2, 4, 5, 7, 9, 11, 0, 0, 0, 0, 0, 3, 0, 3, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0] + [float(note)] * 24     # Incoming Pitches: both sets
    ev = [(0.0, [T.msg('/s_new', 'pcboxSeed', 999, 0, 0, 'seed', 1234.0)]),
          (0.05, [T.msg('/s_new', *args), T.msg('/n_setn', 1000, 'ext', len(ext), *[float(x) for x in ext])]),
          (0.2, [T.msg('/n_set', 1000, 'gate', 1.0)]),
          (dur, [T.msg('/g_freeAll', 0)]), (dur + 0.01, [T.msg('/c_set', 0, 0.0)])]
    if off: ev.append((off, [T.msg('/n_set', 1000, 'osclevel', 0.0)]))
    return scsynth(ev, [T.seed_def(work), BETA / 'PolycombBetaBox1.scsyndef'], work / 'beta.wav', 1)[:, 0]


def teeth(x, f0, count=6):
    """From the ring-out: each tooth's frequency (Hz) and decay (dB / s), in a narrow band around k x f0.
    Frequency: the spectrum of the first second after the source stops. Decay: the tooth brought to 0 Hz and
    smoothed by a 0.1 s Hann window (the neighbouring teeth stay out), a line through its top 30 dB."""
    a = int((OFF + 0.05) * SR); seg = x[a:a + SR]
    spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 21)); hz = SR / (1 << 21)
    t = np.arange(len(x)) / SR
    n = int(0.1 * SR); win = np.hanning(n); win /= win.sum()
    out = []
    for k in range(1, count + 1):
        lo, hi = int((k - 0.4) * f0 / hz), int((k + 0.4) * f0 / hz)
        i = lo + int(np.argmax(spec[lo:hi]))
        y0, y1, y2 = np.log(spec[i - 1] + 1e-300), np.log(spec[i] + 1e-300), np.log(spec[i + 1] + 1e-300)
        f = (i + 0.5 * (y0 - y2) / (y0 - 2 * y1 + y2)) * hz
        env = np.abs(np.convolve(x * np.exp(-2j * np.pi * f * t), win, 'same'))
        s = slice(int((OFF + 0.15) * SR), int((DUR - 0.6) * SR))
        db = 20 * np.log10(env[s] + 1e-300)
        below = np.nonzero(db < db[0] - 30)[0]
        end = below[0] if len(below) else len(db)
        slope = np.polyfit(t[s][:end], db[:end], 1)[0] if end > SR * 0.05 else float('nan')
        out.append((f, slope, db[0]))
    return out


def harmonics(x, f0, a, b, count=10):
    """dB of the harmonics k x f0 of a steady tone between a and b seconds."""
    seg = x[int(a * SR):int(b * SR)]; w = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft(seg * w, 1 << 21)) / (w.sum() / 2); hz = SR / (1 << 21)
    return [20 * np.log10(spec[int((k * f0 - 3) / hz):int((k * f0 + 3) / hz)].max() + 1e-300) for k in range(1, count + 1)]


def instruments(work, folders, parts=('ringout', 'steady', 'above')):
    rms = lambda x: 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-300)
    fed = slice(int(1.0 * SR), int(OFF * SR)); late = slice(int(5.5 * SR), int(6.5 * SR))
    report = {}
    print('── dry path (Mix 0): what differs around the resonator ──')
    a = box(work, folders, 1, 57, 0.8, 8, 0.0, 48, 0.02); b = beta(work, 1, 57, 0.8, 8, 0.0, 48, 0.02)
    report['dry_noise_db'] = rms(a[fed]) - rms(b[fed])
    print('   white noise at 0.02: box %.2f dBFS, beta %.2f dBFS, box - beta %+.2f dB' % (rms(a[fed]), rms(b[fed]), report['dry_noise_db']))

    if 'ringout' in parts: print('── ring-out: white noise (each instrument its own) at 0.02 for 2 s, then the loop alone. Levels while fed depend on the noise sequence ──')
    cases = [(1, 57, 0.6, 8, 1, 48), (1, 57, 0.8, 8, 1, 48), (1, 57, 0.8, 40, 1, 48), (1, 45, 0.8, 8, 1, 48), (1, 69, 0.8, 8, 1, 48),
             (1, 57, 0.875, 8, 1, 48), (1, 57, 1.0, 8, 1, 48), (1, 57, 0.8, 8, 0.5, 48), (1, 57, -0.8, 8, 1, 48),
             (2, 57, 0.9, 8, 1, 48), (2, 57, 0.99, 8, 1, 48), (2, 57, 0.99, 30, 1, 48), (2, 45, 0.99, 8, 1, 48), (2, 69, 0.99, 8, 1, 48),
             (2, 57, 0.99, 8, 0.5, 48), (2, 57, -0.99, 8, 1, 48)]
    rows = []
    for model, note, feed, color, mix, sat in (cases if 'ringout' in parts else []):
        f0 = 440 * 2 ** ((note - 69) / 12) * (0.5 if feed < 0 else 1)
        a = box(work, folders, model, note, feed, color, mix, sat, 0.02); b = beta(work, model, note, feed, color, mix, sat, 0.02)
        ta, tb = teeth(a, f0), teeth(b, f0)
        cents = [1200 * np.log2(x[0] / y[0]) for x, y in zip(ta, tb)]
        row = dict(model='Comb2' if model == 1 else 'Color', note=note, feed=feed, color=color, mix=mix, sat=sat,
                   fed_box=rms(a[fed]), fed_beta=rms(b[fed]), f_box=[x[0] for x in ta], f_beta=[x[0] for x in tb], cents=cents,
                   decay_box=[x[1] for x in ta], decay_beta=[x[1] for x in tb])
        rows.append(row)
        print('%-5s note %2d feed %+6.3f color %2d mix %.1f | fed: box %6.1f beta %6.1f dBFS (%+.2f) | tooth 1 box %8.3f beta %8.3f Hz | '
              'teeth 1-6, box - beta, cents: %s | decay dB/s box: %s | beta: %s' % (
                  row['model'], note, feed, color, mix, row['fed_box'], row['fed_beta'], row['fed_box'] - row['fed_beta'], ta[0][0], tb[0][0],
                  ' '.join('%+.2f' % c for c in cents), ' '.join('%.1f' % x[1] for x in ta), ' '.join('%.1f' % x[1] for x in tb)), flush=True)
    report['ringout'] = rows

    # The two saws are not the same level: PolycombBox's band-limited Saw (SC's Saw.ar) against the ensemble's saw of
    # amplitude 1. Both loops end in a saturator, so the comparison is made at the same level into the resonator
    # (the box's Osc Amp scaled by the dry levels' ratio) and low enough for the saturators to stay out of it.
    amp = 0.002; scale = 1.0
    if 'steady' in parts:
        a = box(work, folders, 1, 57, 0.8, 8, 0.0, 48, 0.02, 'Saw', off=None, dur=3.2); b = beta(work, 1, 57, 0.8, 8, 0.0, 48, 0.02, 'Saw', off=None, dur=3.2)
        report['dry_saw_db'] = rms(a[SR:3 * SR]) - rms(b[SR:3 * SR])
        scale = 10 ** (-report['dry_saw_db'] / 20)
        print('── steady response: a saw at the resonator\'s note, harmonics 1-10 at 6-8 s ──')
        print('   the saws, dry, at the same Osc Amp / osclevel 0.02: box %.2f dBFS, beta %.2f dBFS, box - beta %+.2f dB: the box plays at Osc Amp x %.3f here' % (
            rms(a[SR:3 * SR]), rms(b[SR:3 * SR]), report['dry_saw_db'], scale))
        print('   per harmonic: (wet - dry) of the box, then that minus (wet - dry) of beta, dB; source level %.4f (beta), %.4f (box)' % (amp, amp * scale))
    rows = []
    for model, note, feed, color, sat in ([(1, 57, 0.6, 8, 48), (1, 57, 0.8, 8, 48), (1, 45, 0.8, 8, 48), (1, 57, 0.8, 40, 48), (1, 57, 0.875, 8, 48),
                                           (2, 57, 0.9, 8, 48), (2, 57, 0.99, 8, 48), (2, 45, 0.99, 8, 48), (2, 57, 0.99, 30, 48),
                                           (2, 57, 0.99, 8, 12)] if 'steady' in parts else []):
        f0 = 440 * 2 ** ((note - 69) / 12)
        h = {}
        for name, fn in (('box', lambda mix: box(work, folders, model, note, feed, color, mix, sat, amp * scale, 'Saw', off=None, dur=8.2)),
                         ('beta', lambda mix: beta(work, model, note, feed, color, mix, sat, amp, 'Saw', off=None, dur=8.2))):
            wet = fn(1.0); dry = fn(0.0)
            h[name] = (np.array(harmonics(wet, f0, 6, 8)), np.array(harmonics(dry, f0, 6, 8)), rms(wet[6 * SR:8 * SR]), rms(dry[6 * SR:8 * SR]))
        gain_box, gain_beta = h['box'][0] - h['box'][1], h['beta'][0] - h['beta'][1]
        diff = gain_box - gain_beta
        row = dict(model='Comb2' if model == 1 else 'Color', note=note, feed=feed, color=color, sat=sat, gain_box=list(gain_box), gain_beta=list(gain_beta),
                   diff=list(diff), dry_box_minus_beta=list(h['box'][1] - h['beta'][1]), wet_rms_box=h['box'][2], wet_rms_beta=h['beta'][2],
                   dry_rms_box=h['box'][3], dry_rms_beta=h['beta'][3])
        rows.append(row)
        print('%-5s note %2d feed %5.3f color %2d sat %2d | box: %s | box - beta: %s | wet level box %.2f beta %.2f dBFS (%+.2f; dry %+.2f)' % (
            row['model'], note, feed, color, sat, ' '.join('%+.1f' % g for g in gain_box), ' '.join('%+.2f' % d for d in diff),
            h['box'][2], h['beta'][2], h['box'][2] - h['beta'][2], h['box'][3] - h['beta'][3]), flush=True)
    report['steady'] = rows

    if 'above' in parts: print('── Color at and above a feedback of 1: white noise at 0.02 for 2 s, then the loop alone (does it hold, at what level and pitch) ──')
    rows = []
    for note, feed, sat, amp in ([(57, 1.0, 12, 0.02), (57, 1.0, 48, 0.02), (57, 1.05, 12, 0.02), (57, 1.05, 48, 0.02), (57, 1.2, 12, 0.02),
                                  (45, 1.2, 48, 0.02), (57, 1.05, 12, 1.0)] if 'above' in parts else []):
        f0 = 440 * 2 ** ((note - 69) / 12)
        r = {}
        for name, x in (('box', box(work, folders, 2, note, feed, 8, 1, sat, amp)), ('beta', beta(work, 2, note, feed, 8, 1, sat, amp))):
            seg = x[int(4.5 * SR):int(6.5 * SR)]
            spec = np.abs(np.fft.rfft((seg - seg.mean()) * np.hanning(len(seg)), 1 << 21)); hz = SR / (1 << 21)
            i = int(np.argmax(spec[int(20 / hz):int(5000 / hz)])) + int(20 / hz)
            r[name] = dict(fed=rms(x[fed]), held=rms(seg), dc=float(seg.mean()), peak=float(np.abs(seg).max()), hz=i * hz,
                           early=rms(x[int(2.2 * SR):int(2.7 * SR)]))
        rows.append(dict(note=note, feed=feed, sat=sat, amp=amp, **{k + '_' + n: v for n, d in r.items() for k, v in d.items()}))
        print('note %2d feed %.2f sat %2d dB source %.2f | 4.5-6.5 s: box %6.1f dBFS (peak %.3f, DC %+.3f, strongest %7.2f Hz), beta %6.1f dBFS (peak %.3f, DC %+.3f, strongest %7.2f Hz) | '
              'while fed: box %.1f beta %.1f dBFS' % (note, feed, sat, amp, r['box']['held'], r['box']['peak'], r['box']['dc'], r['box']['hz'],
                                                    r['beta']['held'], r['beta']['peak'], r['beta']['dc'], r['beta']['hz'], r['box']['fed'], r['beta']['fed']), flush=True)
    report['above_one'] = rows
    return report


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--candidate', action='append', default=[])
    ap.add_argument('--out', default=str(pathlib.Path(tempfile.gettempdir()) / 'polycomb-preset-null' / 'resonator'))
    ap.add_argument('--only', choices=('unit', 'instruments', 'ringout', 'steady', 'above'))
    a = ap.parse_args()
    work = pathlib.Path(a.out); work.mkdir(parents=True, exist_ok=True)
    folders = [pathlib.Path(p) for p in a.candidate] + T.INSTALLED
    report = {}
    if a.only in (None, 'unit'):
        report['unit'] = [dict(model=m, **c, peak=p, max_diff=d, fed_db=f, ringout_dbfs=r, ringout_db=rr) for m, c, p, d, f, r, rr in unit(work, folders)]
    if a.only != 'unit':
        report.update(instruments(work, folders, ('ringout', 'steady', 'above') if a.only in (None, 'instruments') else (a.only,)))
    (work / 'report.json').write_text(json.dumps(report, indent=1, default=float))
    print('report:', work / 'report.json')
