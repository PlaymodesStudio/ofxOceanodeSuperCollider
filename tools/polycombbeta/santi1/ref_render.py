#!/usr/bin/env python3
"""Reference renders of the SANTI_1 bank on PolycombBox (the installed builds), analysed; only the analysis is kept.

    python3.14 tools/polycombbeta/santi1/ref_render.py                 # all six, 3 seeds, with and without effects
    python3.14 tools/polycombbeta/santi1/ref_render.py --name TREMOLO --seeds 1

The score is tools/polycomb/preset_null_test.py's (the node's own recall arithmetic through its helper, the node's
groups, order, buses and creation arguments), plus what that harness leaves out and these presets need:

  * a second note: Pitch 60 from the start, Pitch 55 at 25 s (the maps recomputed by the node's helper and sent to
    PCPitch as the node does), so the 1.93 s glides (Glide, Comb Glide) are heard. MOVING SAWS plays Incoming
    pitches (Pitch External): the chord [48 55 60 63] then [46 53 58 62] (4 notes on 6 voices: the extra voices play
    the last note, as the node expands a Pitch vector).
  * TREMOLO's "Modulate with" controls (Trem Depth <- LFO 4 x 1, Trem Rate <- LFO 5 x 20 Hz, unipolar, per voice):
    the node moves them from C++ every frame; here a ModRoute per control writes LFO x range to a control bus and
    PCAmp's \\tremdepth / \\tremrate are mapped to it (/n_mapn): the same values at control rate instead of frame rate.

Every preset is a drone (Drone on, or the older Env Mode 2), so the gate stays open whatever the score sends.
120 BPM (the harness's), 2 channels, Master 0.8. Output: santi1/reference/<preset>.json (metrics per seed, their
spread, and the score's notes). The WAV files are deleted as soon as they are measured.
"""
import argparse, json, pathlib, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools/polycomb'))
sys.path.insert(0, str(HERE))
import preset_null_test as P          # noqa: E402
import analyze                        # noqa: E402

DUR, CHANGE = 45.0, 25.0
SEGMENTS = ((3.0, 24.0), (24.5, 31.0), (31.0, 45.0))
CHORDS = {'MOVING SAWS': ([48, 55, 60, 63], [46, 53, 58, 62])}


def expand_chord(chord, n):
    return [float(x) for x in (chord + [chord[-1]] * n)[:n]]


def job(name, snap, seed, fx, work):
    prep_a = P.prepare([(name, snap)], 16, 60.0)[0]
    prep_b = P.prepare([(name, snap)], 16, 55.0)[0]
    n = prep_a['voices']
    notes = []
    if name in CHORDS:
        prep_a['osc'] = expand_chord(CHORDS[name][0], n)
        prep_b['osc'] = expand_chord(CHORDS[name][1], n)
        notes.append('Pitch vector %s then %s' % CHORDS[name])
    ids = {}
    extra = [(CHANGE, lambda ids, n=n, p=prep_b['osc']: P.msg('/n_setn', ids['PCPitch%d' % n], 'pitch', n, *[float(v) for v in p]))]
    for prm in snap.get('params') or []:
        if not isinstance(prm, dict) or str(prm.get('key', '')).startswith('@'): continue
        key = prm['key']
        ctl = {'Trem_Depth': ('tremdepth', 1.0), 'Trem_Rate': ('tremrate', 20.0)}.get(key)
        if ctl is None:
            notes.append('Modulate with on %s NOT rendered' % key); continue
        for src, amount in (prm.get('amounts') or {}).items():
            bus = 3000 + len(extra) * P.W
            nid = 6000 + len(extra)
            extra.append((0.0501, lambda ids, n=n, src=int(src), amount=float(amount), bus=bus, nid=nid, scale=ctl[1]: P.msg(
                '/s_new', 'ModRoute%d' % n, nid, 1, P.GROUP['Route'], 'src', float(P.K_SRC + src * P.W), 'out', float(bus),
                'bipolar', 0.0, 'scale', scale, 'amount', amount, 'decor', 0.0, 'salt', 0.0)))
            extra.append((0.0502, lambda ids, n=n, bus=bus, c=ctl[0]: P.msg('/n_mapn', ids['PCAmp%d' % n], c, bus, n)))
            notes.append('%s <- source %s x %g (x range %g), mapped at control rate' % (key, src, amount, ctl[1]))
    opt = dict(channels=2, bpm=120.0, seed=seed, no_seed=False, no_fx=not fx, master=0.8, dur=DUR, release=0.5, note=60.0,
               extra=extra, ids=ids)
    ev, defs, sn = P.score(prep_a, snap, opt)
    out = pathlib.Path(work) / ('%s_%d_%d.wav' % (name.replace(' ', '_'), seed, fx))
    data, problems = P.render(ev, defs, P.INSTALLED, out, 2, work)
    x = np.frombuffer(data, dtype='<f4')
    x = x[:len(x) // 2 * 2].reshape(-1, 2)
    m = analyze.metrics(x, analyze.SR, SEGMENTS)
    return dict(seed=seed, fx=fx, problems=problems, notes=sn + notes, defs=defs, peak=round(float(np.abs(x).max()), 4) if len(x) else 0,
                voices=n, osc_a=prep_a['osc'], osc_b=prep_b['osc'], metrics=m)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--name', action='append', default=[])
    ap.add_argument('--seeds', type=int, default=3)
    ap.add_argument('--jobs', type=int, default=6)
    ap.add_argument('--work', default='/private/tmp/claude-501/s/082639364471/scratchpad/santi1/render')
    ap.add_argument('--out', default=str(HERE / 'reference'))
    a = ap.parse_args()
    work = pathlib.Path(a.work); work.mkdir(parents=True, exist_ok=True)
    outdir = pathlib.Path(a.out); outdir.mkdir(parents=True, exist_ok=True)
    P.seed_def(work)
    bank = json.loads((P.SNAPSHOTS / 'banks/SANTI_1.json').read_text())
    sel = [(s['name'], s) for s in bank['slots'] if not a.name or s['name'] in a.name]
    seeds = [1234, 5678, 9012, 3456, 7890][:a.seeds]
    jobs = [(name, snap, seed, fx) for name, snap in sel for fx in (True, False) for seed in seeds]
    with ThreadPoolExecutor(max_workers=a.jobs) as pool:
        results = list(pool.map(lambda j: job(*j, work), jobs))
    for name, snap in sel:
        mine = [r for (nm, _, _, _), r in zip(jobs, results) if nm == name]
        doc = dict(preset=name, dur=DUR, change_at=CHANGE, bpm=120, channels=2, master=0.8, segments=SEGMENTS)
        for fx in (True, False):
            runs = [r for r in mine if r['fx'] == fx]
            doc['fx' if fx else 'dry'] = dict(runs=runs, spread=analyze.spread([r['metrics'] for r in runs]))
        (outdir / ('%s.json' % name.replace(' ', '_'))).write_text(json.dumps(doc, indent=1))
        r0 = mine[0]
        print('%-14s %2dv  peak %.3f  problems %s  notes %s' % (name, r0['voices'], r0['peak'], r0['problems'][:2], r0['notes']))
        for fx in (True, False):
            sp = doc['fx' if fx else 'dry']['spread']['3-24']
            print('   %s level %.2f +- %.2f dB  env std %.2f  centroid %.1f st  bands %s' % (
                'fx ' if fx else 'dry', sp['level']['mean'], sp['level']['std'], sp['env']['std']['mean'], sp['centroid']['mean']['mean'],
                [round(v, 1) for v in sp['bands']['mean']]))


if __name__ == '__main__':
    main()
