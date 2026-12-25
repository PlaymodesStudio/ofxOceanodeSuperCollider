#!/usr/bin/env python3
"""The six SANTI_1 presets converted (pb_to_beta.py) and rendered on polycombBetaBox, against PolycombBox (REPORT.md §5.2).

    python3.14 beta_render.py [--name TREMOLO] [--seeds 3] [--bank DIR]

Each side is rendered in the same scenario as ref_render.py (45 s, 120 BPM, 2 channels, dry, Pitch 60 then 55 at 25 s;
MOVING SAWS: the chords), server seeded, and the shared modulation's LFOs / envelopes are the SAME synths on both sides
(PolycombBox's score from tools/polycomb/preset_null_test.py, its LFO seeds fixed by that harness): polycombBetaBox
gets the converted slot's routes (its own targets, ranges and amounts, as its node would make them) and reads them per
voice with \\modon 3. So the LFO-driven movement is the same signal on both sides and can be compared frame by frame.

The converted slot is read as the node plays it: the bank file written by pb_to_beta.py through
pitchdesign/mapbanks.presets (map settings -> the pitch arrays), \\pmot from the map's motion settings, \\ext with the
Extra voices rule, the node's Drone (gate held open).

Prints per preset the §5.2 measures of both sides and whether each is within tolerance; writes santi1/compare.json.
"""
import argparse, json, math, os, pathlib, struct, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools/polycomb')); sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / 'tools/polycombbeta')); sys.path.insert(0, str(ROOT / 'tools/polycombbeta/pitchdesign'))
os.environ.setdefault('PITCH_NATIVE_DIR', '/private/tmp/claude-501/s/082639364471/scratchpad/santi1impl/native')
import preset_null_test as P          # noqa: E402
import analyze                        # noqa: E402
import ref_render as RR               # noqa: E402
import pb_to_beta as CV               # noqa: E402
import mapbanks                       # noqa: E402

DUR, CHANGE, SEGMENTS = RR.DUR, RR.CHANGE, RR.SEGMENTS
BETA_DEFS = P.SC / 'Synthdefs/Source/Special/PolycombBetaBox'
BLOCK = 10000                         # polycombBetaBox's target buses: one block, 24 channels per target (as its node)
KEEP = ('ModGate', 'ModLfoX', 'ModEnv')   # PolycombBox's score: its modulation sources (not ModEnvAr: its amp envelope)


def def_name(m):
    """the SynthDef name of an /s_new message (bytes)"""
    if not m.startswith(b'/s_new'): return None
    i = m.index(b',', 8)
    tags_end = m.index(b'\0', i); i = (tags_end + 4) & ~3
    return m[i:m.index(b'\0', i)].decode()


def beta_controls(slot_name, folder):
    """the converted slot as the node sends it: SynthDef controls (mapbanks: the arrays from the map), \\pmot, the slot"""
    p = [x for x in mapbanks.presets(str(folder), banks=('Santi',)) if x['name'] == slot_name][0]
    slot = [s for s in json.load(open(folder / 'Santi.json'))['slots'] if s and s['name'] == slot_name][0]
    c = dict(p['controls'])
    c['pmot'] = [float(slot.get('Osc_Map_Voice_Glide', 0)), float(slot.get('Comb_Map_Voice_Glide', 0)), float(slot.get('Pitch_Vibrato_Law', 0)),
                 float(slot.get('Osc_Map_Vib_Random', 0)), float(slot.get('Comb_Map_Vib_Random', 0)),
                 1.0 if slot.get('Pitch_Detune_Once') else 0.0, 0.0, 0.0]
    return c, slot, p


def voice_notes(notes, n, rule):
    return [float(x) for x in ([(notes[min(v, len(notes) - 1)] if rule == 1 else notes[v % len(notes)] + (12 * (v // len(notes)) if rule == 2 else 0))
                                for v in range(24)])]


def beta_job(name, snap, seed, folder, work):
    prep_a = P.prepare([(name, snap)], 16, 60.0)[0]
    n = prep_a['voices']
    c, slot, p = beta_controls(name, folder)
    opt = dict(channels=2, bpm=120.0, seed=seed, no_seed=False, no_fx=True, master=0.8, dur=DUR, release=0.5, note=60.0, extra=[], ids={})
    ev, defs, _ = P.score(prep_a, snap, opt)
    keepdefs = []
    out = []
    for t, msgs in ev:
        kept = []
        for m in msgs:
            d = def_name(m)
            if d is None:
                if m.startswith(b'/n_setn') or m.startswith(b'/n_set'): continue      # (PolycombBox's gate / notes: not ours)
                kept.append(m); continue
            if d.startswith(KEEP) and not d.startswith('ModEnvAr'):
                kept.append(m)
                if d not in keepdefs: keepdefs.append(d)
        out.append((t, kept))
    # polycombBetaBox's routes from the converted matrix (its node's ModRoute per cell)
    matrix = slot['polycombBetaModMatrix']
    bip = set(next(x for x in slot['polycombBetaModParams'] if x['key'] == '@routes')['bipolar'])
    routes = []
    nid = 7000
    for s in range(CV.BETA_SOURCES):
        for u in range(CV.NT):
            a = matrix[s * CV.NT + u]
            if abs(a) <= 1e-4: continue
            nid += 1
            routes.append(P.msg('/s_new', 'ModRoute%d' % n, nid, 1, P.GROUP['Route'], 'src', float(P.K_SRC + s * P.W), 'out', float(BLOCK + u * 24),
                                'bipolar', 1.0 if (s * CV.NT + u) in bip and s < 8 else 0.0, 'scale', float(CV.BETA_RANGE[u]), 'amount', float(a),
                                'decor', 1.0 if s == P.SRC_RND else 0.0, 'salt', u * 7.31 + 1.0))
    if routes and 'ModRoute%d' % n not in keepdefs: keepdefs.append('ModRoute%d' % n)
    # the synth, as the node makes it: every control a creation argument, the gate open (Drone)
    args = ['PolycombBetaBox2', 6900, 1, P.GROUP['Spread'], 'out', 0.0, 'gate', 1.0, 'pitch', 60.0, 'bpm', 120.0, 'modon', 3.0]
    targets = ['mpitch', 'mcut', 'mprecut', 'mres', 'mmix', 'mcombpitch', 'mdetune', 'mviba', 'mlevel', 'mamp']
    for t, k in enumerate(targets): args += [k, float(BLOCK + t * 24)]
    args += ['mbox', float(BLOCK + 10 * 24)]
    played = int(p['arrays']['played'])
    rule = int(slot.get('Pitch_Extra_Voices', 0))
    chords = RR.CHORDS.get(name)
    ext = list(c.pop('ext'))
    if played and chords:
        ext[16:40] = voice_notes(chords[0], n, rule)
    c['ext'] = ext
    for k, v in c.items():
        if k in ('pitch', 'gate', 'out', 'bpm', 'modon'): continue
        args += [k, [float(x) for x in v] if isinstance(v, (list, tuple)) else float(v)]
    t0 = out[1][0] if len(out) > 1 else 0.05
    # (the routes after the score's routes group exists; the synth after the sources)
    out.append((t0 + 1e-4, routes + [P.msg('/s_new', *args)]))
    if played and chords:
        e2 = list(ext); e2[16:40] = voice_notes(chords[1], n, rule)
        out.append((CHANGE, [P.msg('/n_setn', 6900, 'ext', 42, *e2)]))
    else:
        out.append((CHANGE, [P.msg('/n_set', 6900, 'pitch', 55.0)]))
    out.sort(key=lambda e: e[0])
    wav = pathlib.Path(work) / ('beta_%s_%d.wav' % (name.replace(' ', '_'), seed))
    data, problems = P.render(out, keepdefs + ['PolycombBetaBox2'], [BETA_DEFS] + P.INSTALLED, wav, 2, work)
    x = np.frombuffer(data, dtype='<f4'); x = x[:len(x) // 2 * 2].reshape(-1, 2)
    return x, problems


def pb_job(name, snap, seed, work):
    r = RR.job(name, snap, seed, False, work)
    return r


def series(x, size=8192):
    c, b, lr = analyze.spectral_series(x[int(3 * analyze.SR):int(24 * analyze.SR)], analyze.SR, size)
    env = 20 * np.log10(np.maximum(analyze.frames_rms(x[int(3 * analyze.SR):int(24 * analyze.SR)].mean(1), 8192, 8192), 1e-5))
    return c, env


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--name', action='append', default=[])
    ap.add_argument('--seeds', type=int, default=3)
    ap.add_argument('--bank', default='/private/tmp/claude-501/s/082639364471/scratchpad/santi1impl/banktest')
    ap.add_argument('--work', default='/private/tmp/claude-501/s/082639364471/scratchpad/santi1impl/render')
    ap.add_argument('--jobs', type=int, default=6)
    ap.add_argument('--pb', action='store_true', help='also render PolycombBox (for the frame-by-frame correlation)')
    a = ap.parse_args()
    work = pathlib.Path(a.work); work.mkdir(parents=True, exist_ok=True)
    P.seed_def(work)
    import pitchlib; pitchlib.build()        # (once, before the threads: they would race to rebuild it)
    mapbanks.fields()                        # (likewise: its cache is filled step by step, a thread could read it half full)
    snaps = [(s['name'], s) for s in json.load(open(P.SNAPSHOTS / 'banks/SANTI_1.json'))['slots'] if isinstance(s, dict) and (not a.name or s['name'] in a.name)]
    seeds = [1234, 5678, 9012, 3456, 7890][:a.seeds]
    folder = pathlib.Path(a.bank)
    report = {}
    for name, snap in snaps:
        with ThreadPoolExecutor(max_workers=a.jobs) as pool:
            bj = list(pool.map(lambda sd: beta_job(name, snap, sd, folder, work), seeds))
            pj = list(pool.map(lambda sd: pb_job(name, snap, sd, work), seeds[:1])) if a.pb else []
        ref = json.load(open(HERE / 'reference' / (name.replace(' ', '_') + '.json')))['dry']
        bm = [analyze.metrics(x, analyze.SR, SEGMENTS) for x, _ in bj]
        probs = sorted(set(sum((p for _, p in bj), [])))
        sp_b = analyze.spread(bm); sp_r = ref['spread']
        corr = {}
        if a.pb:
            # the PolycombBox render again, with the audio kept, for the series (seed 1234 on both sides)
            prep_a = P.prepare([(name, snap)], 16, 60.0)[0]
            x_pb = pb_audio(name, snap, seeds[0], work)
            cb, eb = series(bj[0][0]); cp, ep = series(x_pb)
            k = min(len(cb), len(cp))
            corr = dict(centroid=round(float(np.corrcoef(cb[:k], cp[:k])[0, 1]), 3), env=round(float(np.corrcoef(eb[:k], ep[:k])[0, 1]), 3))
            # the ceiling: PolycombBox against itself with another server seed (the same LFOs, other in-synth draws)
            cp2, ep2 = series(pb_audio(name, snap, seeds[1] if len(seeds) > 1 else 5678, work))
            k = min(k, len(cp2))
            corr.update(pb_pb_centroid=round(float(np.corrcoef(cp[:k], cp2[:k])[0, 1]), 3), pb_pb_env=round(float(np.corrcoef(ep[:k], ep2[:k])[0, 1]), 3))
        report[name] = dict(beta=sp_b, ref=sp_r, beta_runs=bm, corr=corr, problems=probs)
        print_one(name, sp_b, sp_r, bm, ref, corr, probs)
    (HERE / 'compare.json').write_text(json.dumps(report, indent=1))


def pb_audio(name, snap, seed, work):
    """PolycombBox's render of ref_render.job, the audio kept"""
    prep_a = P.prepare([(name, snap)], 16, 60.0)[0]; prep_b = P.prepare([(name, snap)], 16, 55.0)[0]
    n = prep_a['voices']
    if name in RR.CHORDS:
        prep_a['osc'] = RR.expand_chord(RR.CHORDS[name][0], n); prep_b['osc'] = RR.expand_chord(RR.CHORDS[name][1], n)
    ids = {}
    extra = [(CHANGE, lambda ids, n=n, p=prep_b['osc']: P.msg('/n_setn', ids['PCPitch%d' % n], 'pitch', n, *[float(v) for v in p]))]
    for prm in snap.get('params') or []:
        if not isinstance(prm, dict) or str(prm.get('key', '')).startswith('@'): continue
        ctl = {'Trem_Depth': ('tremdepth', 1.0), 'Trem_Rate': ('tremrate', 20.0)}.get(prm['key'])
        if ctl is None: continue
        for src, amount in (prm.get('amounts') or {}).items():
            bus = 3000 + len(extra) * P.W; nid = 6000 + len(extra)
            extra.append((0.0501, lambda ids, n=n, src=int(src), amount=float(amount), bus=bus, nid=nid, scale=ctl[1]: P.msg(
                '/s_new', 'ModRoute%d' % n, nid, 1, P.GROUP['Route'], 'src', float(P.K_SRC + src * P.W), 'out', float(bus),
                'bipolar', 0.0, 'scale', scale, 'amount', amount, 'decor', 0.0, 'salt', 0.0)))
            extra.append((0.0502, lambda ids, n=n, bus=bus, c=ctl[0]: P.msg('/n_mapn', ids['PCAmp%d' % n], c, bus, n)))
    opt = dict(channels=2, bpm=120.0, seed=seed, no_seed=False, no_fx=True, master=0.8, dur=DUR, release=0.5, note=60.0, extra=extra, ids=ids)
    ev, defs, _ = P.score(prep_a, snap, opt)
    out = pathlib.Path(work) / ('pb_%s_%d.wav' % (name.replace(' ', '_'), seed))
    data, problems = P.render(ev, defs, P.INSTALLED, out, 2, work)
    x = np.frombuffer(data, dtype='<f4'); return x[:len(x) // 2 * 2].reshape(-1, 2)


TOL = dict(level=1.0, band=1.5, pitch=0.1, chroma=0.95, env=0.5, am_frac=0.05, am_peak=0.3, cent_mean=0.5, cent_std=0.25, lr_std=0.25, corr=0.1)


def print_one(name, b, r, bm, ref, corr, probs):
    seg = '3-24'
    bb, rr = b[seg], r[seg]
    lv = bb['level']['mean'] - rr['level']['mean']
    bands = [x - y for x, y in zip(bb['bands']['mean'], rr['bands']['mean'])]
    rb = rr['bands']['mean']
    worst_band = max((abs(d) for d, lvl in zip(bands, rb) if lvl > -50), default=0)
    print('== %s  (problems: %s)' % (name, probs[:2] or 'none'))
    print('   level  beta %.2f  ref %.2f  diff %+.2f dB %s' % (bb['level']['mean'], rr['level']['mean'], lv, 'OK' if abs(lv) <= TOL['level'] else 'OUT'))
    print('   bands diff (dB, where ref > -50) %s  worst %.1f %s' % ([round(d, 1) for d in bands], worst_band, 'OK' if worst_band <= TOL['band'] else 'OUT'))
    m0 = bm[0][seg]; r0 = ref['runs'][0]['metrics'][seg]
    bp = sorted(p for p, _ in m0['peaks'][:8]); rp = sorted(p for p, _ in r0['peaks'][:8])
    print('   peaks beta %s' % bp); print('   peaks ref  %s' % rp)
    ch = float(np.corrcoef(m0['chroma'], r0['chroma'])[0, 1])
    print('   chroma corr %.3f %s' % (ch, 'OK' if ch >= TOL['chroma'] else 'OUT'))
    es = bb['env']['std']['mean'] - rr['env']['std']['mean']
    print('   env std beta %.2f ref %.2f  diff %+.2f %s' % (bb['env']['std']['mean'], rr['env']['std']['mean'], es, 'OK' if abs(es) <= TOL['env'] else 'OUT'))
    am_b = {k: bb['am'][k]['mean'] for k in ('0.05-0.5', '0.5-2', '2-8', '8-30', 'peak_hz')}     # (means over the seeds)
    am_r = {k: rr['am'][k]['mean'] for k in ('0.05-0.5', '0.5-2', '2-8', '8-30', 'peak_hz')}
    fr = max(abs(am_b[k] - am_r[k]) for k in ('0.05-0.5', '0.5-2', '2-8', '8-30'))
    print('   AM fractions beta %s ref %s  worst %.3f %s; peak %.2f / %.2f Hz' % ([am_b[k] for k in ('0.05-0.5', '0.5-2', '2-8', '8-30')],
          [am_r[k] for k in ('0.05-0.5', '0.5-2', '2-8', '8-30')], fr, 'OK' if fr <= TOL['am_frac'] else 'OUT', am_b['peak_hz'], am_r['peak_hz']))
    cm = bb['centroid']['mean']['mean'] - rr['centroid']['mean']['mean']
    cs_b, cs_r = bb['centroid']['std']['mean'], rr['centroid']['std']['mean']
    print('   centroid mean %+.2f st %s; std beta %.2f ref %.2f (%+.0f %%) %s' % (cm, 'OK' if abs(cm) <= TOL['cent_mean'] else 'OUT', cs_b, cs_r,
          100 * (cs_b / max(cs_r, 1e-6) - 1), 'OK' if abs(cs_b / max(cs_r, 1e-6) - 1) <= TOL['cent_std'] else 'OUT'))
    lb, lr = m0.get('stereo', {}), r0.get('stereo', {})
    if lb and lr:
        print('   L-R std beta %s ref %s; corr beta %s ref %s' % (lb.get('lr_std'), lr.get('lr_std'), lb.get('corr'), lr.get('corr')))
    if corr: print('   frame correlation with PolycombBox (seed 1234): centroid %s  envelope %s   (PolycombBox with itself, another seed: %s / %s)'
                   % (corr['centroid'], corr['env'], corr.get('pb_pb_centroid'), corr.get('pb_pb_env')))


if __name__ == '__main__':
    main()
