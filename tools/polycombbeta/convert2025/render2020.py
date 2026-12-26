#!/usr/bin/env python3.14
"""Renders every slot of a "2020" bank through the node-style harness (scratchpad lfo/harness.py: the parts build as
the node makes them, the shared modulation's LFO / route / Delta synths fed as scPolycombBetaBox would), with the app's
INSTALLED SynthDefs (Defaults/PolycombBetaBox, Defaults/Modulation, Extensions/OceanodeAnalog + OceanodeGraph). The
effect stages (node-side MixerPro synths) are not in this harness: the renders are the dry instrument.

    render2020.py [BANK_FOLDER] [--out DIR] [--keys 0,1,..]

Scenario (compare.py): 20 s, 2 channels, 120 BPM, gate open, pitch 57, then 52 at 10 s, seed 1234. Per slot:
peak, RMS (dB), NaN / silence, spectral centroid, energy in 6 bands, and the strongest spectral peaks checked
against the notes the 2025 law gives at those held notes (pitch25.py).
"""
import json, math, os, pathlib, sys
S = pathlib.Path('/private/tmp/claude-501/s/082639364471/scratchpad')
os.environ.setdefault('CPUEVAL_DIR', str(S / 'p2025/cpueval'))
os.environ.setdefault('PITCH_NATIVE_DIR', str(S / 'p2025/native'))
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE)); sys.path.insert(0, str(S / 'lfo')); sys.path.insert(0, str(S / 'hm'))
import numpy as np
import harness as H, h, follow_parts, lfobanks          # noqa: E402
import build2020, pitch25                                # noqa: E402

DATA = pathlib.Path(os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider'))
H.MOD = DATA / 'Synthdefs/Defaults/Modulation'
H.NEW_PARTS = DATA / 'Synthdefs/Defaults/PolycombBetaBox'
ANALOG = DATA / 'Extensions/OceanodeAnalog'
_pp = h.plugin_path
h.plugin_path = lambda analog=None: _pp(analog) + ':' + str(DATA / 'Extensions/OceanodeGraph')
H.BANKS = ('2020',)
_lc = H.lfo_controls


def lfo_controls(st, li, n, ext, bpm=120.0, retrig=0):
    c = _lc(st, li, n, ext, bpm, retrig)
    if st.get('Sync') is False:          # (an LFO in Hz: the harness assumes Beats)
        hz = float(st['Hz'][0]); c['freq'] = [hz] * n; c['cpb'] = [hz / (bpm / 60.0)] * n
    return c


H.lfo_controls = lfo_controls


def migrated_v2(key):
    """a slot already in LFO_Version 2: its LFOs and matrix as they are (harness.migrated zeroes them)"""
    m = H.raw_slots()[key]
    lfos = int(m.get('polycombBetaModLfos', 0))
    sts = []
    for li in range(lfos):
        pre = 'LFO%d_' % (li + 1)
        sts.append({k[len(pre):].replace('_', ' '): v for k, v in m.items() if k.startswith(pre)})
    return m, sts


MIXPRO = DATA / 'Synthdefs/Defaults/MixerPro'


def fx_events(slot, t0, bpm=120.0):
    """the node's effect stages for a slot (scPolycombBetaBoxFx.inl sendStage), chained after the instrument's out synth:
    (messages at t0, defs). The out synth (node 5002) is moved onto the first stage's input bus."""
    import bank
    d = {k: v for k, v in bank.defaults().items()}
    g = lambda k: slot.get(k, d.get(k))
    stages = []
    if g('Comp_On'):
        stages.append(('mixerProComp2', dict(threshold=g('Comp_Threshold'), ratio=g('Comp_Ratio'), knee=g('Comp_Knee'), attack=g('Comp_Attack'),
                       release=g('Comp_Release'), makeup=g('Comp_Makeup'), automakeup=1.0 if g('Comp_Auto_Makeup') else 0.0, rms=g('Comp_RMS'),
                       schpf=g('Comp_SC_HPF'), mix=g('Comp_Mix'), on=1.0, grBus=-1.0)))
    if g('EQ_On'):
        c = {}
        for b, nm in enumerate(('Low', 'Lo_Mid', 'Mid', 'Hi_Mid', 'High')):
            k = 'b%d' % (b + 1)
            c[k + 'gain'] = g('EQ_' + nm); c[k + 'freq'] = g('EQ_' + nm + '_Freq')
            if b in (0, 4): c[k + 'slope'] = 1.0 / max(0.1, g('EQ_' + nm + '_Slope'))
            else: c[k + 'rq'] = 1.0 / max(0.01, g('EQ_' + nm + '_Q'))
        stages.append(('mixerProEQ2', c))
    if g('Echo_On'):
        delay = min(4.0, max(0.005, g('Echo_Beats') * 60.0 / bpm if g('Echo_Sync') else g('Echo_Delay')))
        if int(g('Echo_Model')) == 1:
            stages.append(('PCEchoR2', dict(delay=delay, spread=g('Echo_Spread'), feed=g('Echo_Feed'), hi=g('Echo_Hi'), lo=g('Echo_Lo'),
                                            res=g('Echo_Res'), mix=g('Echo_Mix'), on=1.0)))
        else:
            stages.append(('mixerProEcho2', dict(delay=delay, feed=g('Echo_Feed'), cutoff=g('Echo_Cutoff'), resonance=g('Echo_Resonance'),
                                                 filtertype=float(g('Echo_Filter')), pingpong=g('Echo_Ping-pong'), mix=g('Echo_Mix'), on=1.0)))
    if g('Reverb_On'):
        stages.append(('mixerProRvb2', dict(mix=g('Reverb_Mix'), decay=max(0.05, g('Reverb_Decay')), size=g('Reverb_Size'), predelay=g('Reverb_Predelay'),
                       position=g('Reverb_Late'), spread=g('Reverb_Spread'), lowpass=g('Reverb_Lowpass'), highdamp=g('Reverb_Hi_Damp'),
                       lowdamp=g('Reverb_Lo_Damp'), modfreq=g('Reverb_Mod_Rate'), spin=g('Reverb_Spin'), wander=g('Reverb_Wander'), on=1.0)))
    if not stages: return [], []
    ms, defs = [h.msg('/n_set', 5002, 'out', 64.0)], []
    for i, (name, c) in enumerate(stages):
        out = 0.0 if i == len(stages) - 1 else 64.0 + 2 * (i + 1)
        ms.append(h.msg('/s_new', name, 7000 + i, 1, 0, 'in', 64.0 + 2 * i, 'out', out, *h.args_of({k: float(v) for k, v in c.items()})))
        p = MIXPRO / (name + '.scsyndef')
        if not p.exists(): p = DATA / 'Synthdefs/Defaults/PolycombBetaBox' / (name + '.scsyndef')
        defs.append(p)
    return [(t0 + 1e-4, ms)], defs


BANDS = ((20, 120), (120, 400), (400, 1500), (1500, 5000), (5000, 12000), (12000, 20000))


def analyse(x, sr=44100):
    out = {}
    out['nan'] = bool(np.isnan(x).any() or np.isinf(x).any())
    y = np.nan_to_num(x).mean(axis=1)
    out['peak'] = float(np.abs(x).max()) if not out['nan'] else None
    for seg, (a, b) in (('a', (2.0, 10.0)), ('b', (11.0, 20.0))):
        z = y[int(a * sr):int(b * sr)]
        rms = float(np.sqrt(np.mean(z ** 2)) + 1e-12)
        out['rms_db_' + seg] = round(20 * math.log10(rms), 2)
        w = np.hanning(len(z)); X = np.abs(np.fft.rfft(z * w)); f = np.fft.rfftfreq(len(z), 1 / sr)
        P = X ** 2
        out['centroid_' + seg] = round(float((f * P).sum() / max(P.sum(), 1e-30)), 1)
        tot = max(P.sum(), 1e-30)
        out['bands_' + seg] = [round(10 * math.log10(max(P[(f >= lo) & (f < hi)].sum() / tot, 1e-12)), 1) for lo, hi in BANDS]
        # strongest peaks (local maxima, 30 .. 8000 Hz), as MIDI notes
        m = (f > 30) & (f < 8000)
        Xm = X.copy(); Xm[~m] = 0
        idx = [i for i in range(1, len(Xm) - 1) if Xm[i] > Xm[i - 1] and Xm[i] >= Xm[i + 1]]
        idx = sorted(idx, key=lambda i: -Xm[i])[:12]
        out['peaks_' + seg] = [round(69 + 12 * math.log2(f[i] / 440.0), 2) for i in idx if f[i] > 0]
    out['silent'] = out['rms_db_a'] < -90 and out['rms_db_b'] < -90
    return out


def pitch_match(peaks, notes):
    """the share of the spectral peaks that sit within 0.35 semitones of a note's harmonic (1 .. 16) or a note itself"""
    cands = []
    for n in notes:
        for k in range(1, 17): cands.append(n + 12 * math.log2(k))
    hit = sum(1 for p in peaks if any(abs(p - c) < 0.35 for c in cands))
    return round(hit / max(len(peaks), 1), 2)


def job(args):
    key, P = args
    try:
        p = H.preset(key)
        c = follow_parts.with_pmot(p)
        m, sts = migrated_v2(key)
        ev, defs = H.events_new(c, m, sts)
        a, _, pr = h.nrt(ev, defs, 2, tag='p25r_%d_%d' % (key[1], os.getpid()), seed=1234, analog=ANALOG)
        if a is None: return key[1], dict(error='no audio', problems=pr)
        np.save(OUT / ('slot%02d.npy' % (key[1] + 1)), a.astype(np.float32))
        r = analyse(a)
        fe, fd = fx_events(m, 0.05)          # (compare.single_events makes the synth at 0.05 s)
        if fe:
            b, _, pr2 = h.nrt(sorted(ev + fe, key=lambda e: e[0]), defs + fd, 2, tag='p25f_%d_%d' % (key[1], os.getpid()), seed=1234, analog=ANALOG)
            np.save(OUT / ('slot%02d_fx.npy' % (key[1] + 1)), b.astype(np.float32))
            rf = analyse(b)
            r['fx'] = dict(peak=rf['peak'], nan=rf['nan'], rms_db_a=rf['rms_db_a'], rms_db_b=rf['rms_db_b'], centroid_a=rf['centroid_a'],
                           bands_a=rf['bands_a'], problems=pr2, stages=[d.stem for d in fd])
        r['problems'] = pr; r['frames'] = len(a); r['lfos'] = len(sts)
        n57 = pitch25.notes(P, 0, 57.0); n52 = pitch25.notes(P, 0, 52.0)
        r['match_a'] = pitch_match(r['peaks_a'], n57['osc'] + n57['reso'])
        r['match_b'] = pitch_match(r['peaks_b'], n52['osc'] + n52['reso'])
        return key[1], r
    except Exception:
        import traceback
        return key[1], dict(error=traceback.format_exc())


if __name__ == '__main__':
    folder = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 and not sys.argv[1].startswith('--') else build2020.OUT)
    OUT = pathlib.Path(sys.argv[sys.argv.index('--out') + 1]) if '--out' in sys.argv else S / 'p2025/renders'
    OUT.mkdir(parents=True, exist_ok=True)
    H.D = folder
    presets = build2020.presets()
    keys = list(range(len(presets)))
    if '--keys' in sys.argv: keys = [int(k) for k in sys.argv[sys.argv.index('--keys') + 1].split(',')]
    from multiprocessing import Pool
    import multiprocessing as mp
    with mp.get_context("fork").Pool(8) as pool: res = dict(pool.map(job, [(("2020", k), presets[k]) for k in keys]))
    json.dump({str(k): v for k, v in res.items()}, open(OUT / 'result.json', 'w'), indent=1)
    for k in sorted(res):
        r = res[k]
        if 'error' in r: print(k + 1, presets[k]['name'], 'ERROR', r['error'][-600:]); continue
        fx = r.get('fx')
        print('%2d %-24s peak %.3g rms %.1f/%.1f dB centroid %.0f/%.0f Hz nan %s silent %s pitch-match %.2f/%.2f lfos %d %s | fx %s' % (
            k + 1, presets[k]['name'], r['peak'] or -1, r['rms_db_a'], r['rms_db_b'], r['centroid_a'], r['centroid_b'], r['nan'], r['silent'],
            r['match_a'], r['match_b'], r['lfos'], r['problems'] or '',
            ('peak %.3g rms %.1f dB centroid %.0f nan %s %s %s' % (fx['peak'] or -1, fx['rms_db_a'], fx['centroid_a'], fx['nan'], '+'.join(fx['stages']), fx['problems'] or '')) if fx else '-'))
