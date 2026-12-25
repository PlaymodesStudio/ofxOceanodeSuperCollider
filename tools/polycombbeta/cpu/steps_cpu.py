#!/usr/bin/env python3
"""The CPU table of the implemented steps (% of one core, scsynth's rusage minus an empty render, best of --reps):
  before   the build installed before this work (single synth, its OceanodeAnalog)
  C        step 1: the single synth with the comb circuits' active inputs + the new OceanodeAnalog
  A        step 2: PolycombBetaShared + one PolycombBetaVoice per voice + PolycombBetaOut (C included)
  PB       PolycombBox (the SANTI sounds only)
Generic scenario (compare.py: 20 s, drone, a second note): Selected/0, 2018/19, 2018/3. SANTI scenario (santi.py:
45 s, \\modon 3, the shared LFOs): the six SANTI_1 sounds.

    steps_cpu.py BEFORE_DEFS_DIR BEFORE_PLUGIN C_DEFS_DIR A_DEFS_DIR NEW_PLUGIN [--reps 2] [--skip-santi]
"""
import argparse, pathlib, sys
import h, compare as C, realA


def cpu_generic(c, events_fn, defs, analog, reps):
    best, best_e = 1e9, 1e9
    for _ in range(reps):
        _, e, _ = h.nrt([(C.DUR, [h.msg('/c_set', 0, 0)])], defs, 2, analog, tag='sce', keep=False)
        _, t, pr = h.nrt(events_fn(c), defs, 2, analog, tag='scc', keep=False)
        if pr: print('   scsynth:', pr[:2])
        best, best_e = min(best, t), min(best_e, e)
    return 100 * (best - best_e) / C.DUR


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('before_defs'); ap.add_argument('before_plugin'); ap.add_argument('c_defs'); ap.add_argument('a_defs'); ap.add_argument('new_plugin')
    ap.add_argument('--reps', type=int, default=2)
    ap.add_argument('--skip-santi', action='store_true')
    a = ap.parse_args()
    single = lambda c: C.single_events('PolycombBetaBox2', c)
    parts = lambda c: realA.translate(C.single_events('PolycombBetaBox2', c), 2, C.ID)
    builds = {
        'before': (single, [pathlib.Path(a.before_defs) / 'PolycombBetaBox2.scsyndef'], a.before_plugin),
        'C': (single, [pathlib.Path(a.c_defs) / 'PolycombBetaBox2.scsyndef'], a.new_plugin),
        'A': (parts, realA.defs(a.a_defs, 2), a.new_plugin),
    }
    print('generic scenario (20 s, drone, a second note at 10 s), %% of one core')
    print('%-28s %3s %5s ' % ('preset', 'v', 'comb') + ' '.join('%8s' % k for k in builds))
    for key in [('Selected', 0), ('2018', 19), ('2018', 3)]:
        p = [x for x in h.presets() if (x['bank'], x['slot']) == key][0]
        c = p['controls']
        r = [cpu_generic(c, *builds[k], a.reps) for k in builds]
        print('%-28s %3d %5d ' % ('%s/%d %s' % (key[0], key[1], p['name'][:16]), round(c.get('voices', 24)), int(c.get('combtype', 0))) + ' '.join('%8.2f' % x for x in r), flush=True)
    if a.skip_santi: return
    sys.argv = ['x']
    import santi, preset_null_test as P
    orig_render = P.render
    MODE = {'parts': None}

    def render(events, defs, folders, out, channels, work):
        if MODE['parts'] is None: return orig_render(events, defs, folders, out, channels, work)
        ev = realA.translate(events, 2, 6900)
        defs = [d for d in defs if d != 'PolycombBetaBox2'] + ['PolycombBetaShared', 'PolycombBetaVoice2', 'PolycombBetaOut2']
        return orig_render(ev, defs, [MODE['parts']] + list(folders), out, channels, work)
    P.render = render
    santi.B.P.render = render
    santi.VOICES = None
    print('\nSANTI scenario (45 s, \\modon 3, the shared LFOs), %% of one core')
    print('%-14s %3s ' % ('sound', 'v') + ' '.join('%8s' % k for k in ['PB', 'before', 'C', 'A']))
    for name, snap in santi.snaps():
        n = P.prepare([(name, snap)], 16, 60.0)[0]['voices']
        r = [santi.cpu_pb(name, snap, a.reps)]
        for label, (defdir, plug, parts) in [('before', (a.before_defs, a.before_plugin, None)), ('C', (a.c_defs, a.new_plugin, None)),
                                             ('A', (a.c_defs, a.new_plugin, a.a_defs))]:
            santi.set_build(defdir, plug); MODE['parts'] = parts
            santi.cpu_one.__defaults__[1].clear()        # (the empty render again for this build)
            r.append(santi.cpu_one(name, snap, a.reps))
        MODE['parts'] = None
        print('%-14s %3d ' % (name, n) + ' '.join('%8.2f' % x for x in r), flush=True)


if __name__ == '__main__':
    main()
