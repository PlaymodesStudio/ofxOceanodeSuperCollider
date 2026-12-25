#!/usr/bin/env python3
"""Proof 2 of DESIGN.md 5.1: seeded NRT renders of every bank preset, one build against another, sample for sample.

    python3 nullrender.py BASE NEW [--base-kind old|new] [--new-kind old|new] [--banks DIR] [--banks-new DIR] [--step N]

BASE / NEW: folders holding PolycombBetaBox4.scsyndef and pcbSeed.scsyndef (../seed.scd).
A build's kind says how it takes the pitch: "old" (the named pitch controls: builds before the pitch map) or "new"
(\\pgeo \\pset \\pseq \\ptab: what the node computes, here pitch_native from the same preset through migrate() and
pitchArrays()). --banks-new: render NEW from these bank files instead (step 3: old bank file against new bank file,
both read through the node's loading in pitch_native).
Prints, per preset, the peak and the largest sample difference; exit 0 when every difference is 0.
"""
import argparse, json, os, pathlib, struct, subprocess, sys
from multiprocessing import Pool
import numpy as np
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import census, pitchlib

SC = os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider')
SR = 44100
WORK = pathlib.Path(os.environ.get('NULL_WORK', '/private/tmp/claude-501/s/082639364471/scratchpad/pitchimpl/nt/work'))


def pad(b): return b + b'\0' * ((4 - len(b) % 4) % 4)
def ostr(x): return pad(x.encode() + b'\0')


def msg(addr, *args):
    """OSC message; a list argument is an OSC array ([ ... ])"""
    tags, data = ',', b''
    def one(a):
        nonlocal tags, data
        if isinstance(a, (list, tuple)):
            tags += '['
            for x in a: one(x)
            tags += ']'
        elif isinstance(a, bool) or isinstance(a, int): tags += 'i'; data += struct.pack('>i', int(a))
        elif isinstance(a, float): tags += 'f'; data += struct.pack('>f', a)
        else: tags += 's'; data += ostr(str(a))
    for a in args: one(a)
    return ostr(addr) + ostr(tags) + data


def bundle(t, msgs):
    b = b'#bundle\0' + struct.pack('>Q', int(round(t * 2 ** 32)))
    for m in msgs: b += struct.pack('>i', len(m)) + m
    return b


def render(defdir, out, controls, dur=5.0, note=57.0, events=(), nch=4, name='PolycombBetaBox4'):
    ev = [(0.0, msg('/s_new', 'pcbSeed', 999, 0, 0))]
    args = [name, 1000, 0, 0, 'out', 0, 'gate', 0.0, 'pitch', float(note)]
    for k, v in controls.items():
        args += [k, [float(x) for x in v] if isinstance(v, (list, tuple)) else float(v)]
    ev.append((0.05, msg('/s_new', *args)))
    ev.append((0.2, msg('/n_set', 1000, 'gate', 1.0)))
    ev.append((dur - 2.0, msg('/n_set', 1000, 'gate', 0.0)))
    ev += list(events)
    ev.append((dur, msg('/g_freeAll', 0))); ev.append((dur + 0.01, msg('/c_set', 0, 0)))
    ev.sort(key=lambda e: e[0])
    with open(out + '.osc', 'wb') as f:
        for t, m in ev:
            b = bundle(t, [m]); f.write(struct.pack('>i', len(b)) + b)
    E = SC + '/Extensions/'
    cmd = [SC + '/Scsynth/bin/scsynth', '-N', out + '.osc', '_', out, str(SR), 'WAV', 'float', '-o', str(nch), '-U',
           SC + '/Scsynth/bin/plugins:' + E + 'OceanodeAnalog:' + E + 'OceanodePrimitives:' + E + 'Oceanode', '-m', '262144']
    env = dict(os.environ); env['SC_SYNTHDEF_PATH'] = defdir
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900, env=env)
    bad = [l for l in (r.stdout + r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'not found' in l]
    b = open(out, 'rb').read(); i = b.index(b'data')
    a = np.frombuffer(b[i + 8:], '<f4').reshape(-1, nch).copy()
    os.remove(out); os.remove(out + '.osc')
    return a, bad


MOTION = {}   # --motion: a fast tempo (the clocks tick) and a second note


def _one(job):
    k, base, new, ca, cb, label, motion = job
    MOTION.update(motion)
    kw = {}
    if 'bpm' in MOTION:
        ca = dict(ca, bpm=MOTION['bpm']); cb = dict(cb, bpm=MOTION['bpm'])
        kw = dict(dur=MOTION['dur'], events=[(MOTION['at'], msg('/n_set', 1000, 'pitch', MOTION['note2']))])
    ch = int(MOTION.get('channels', 4)); kw.update(nch=ch, name='PolycombBetaBox%d' % ch)
    a, ea = render(base, str(WORK / ('a%d.wav' % k)), ca, **kw)
    b, eb = render(new, str(WORK / ('b%d.wav' % k)), cb, **kw)
    m = min(len(a), len(b))
    return label, float(np.abs(a).max()), float(np.abs(a[:m] - b[:m]).max()) if len(a) == len(b) else float('inf'), ea + eb


def controls_for(P, kind, arr=None):
    c = {k: v for k, v in P.items() if k != 'bpm'}
    return c if kind == 'old' else pitchlib.new_controls(c, cached=arr)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('base'); ap.add_argument('new')
    ap.add_argument('--base-kind', default='old'); ap.add_argument('--new-kind', default='new')
    ap.add_argument('--banks'); ap.add_argument('--banks-new')
    ap.add_argument('--motion', action='store_true', help='600 bpm (16 beats = 1.6 s), 8 s, a second note (64) at 4.1 s')
    ap.add_argument('--channels', type=int, default=4, help='the build PolycombBetaBox<channels> in both folders')
    ap.add_argument('--step', type=int, default=1); ap.add_argument('--offset', type=int, default=0)
    a = ap.parse_args()
    WORK.mkdir(parents=True, exist_ok=True)
    if a.motion: MOTION.update(bpm=600.0, dur=8.0, at=4.1, note2=64.0)
    if a.channels != 4: MOTION.update(channels=a.channels)
    if a.banks: census.BANKS = pathlib.Path(a.banks)
    ps = census.presets()[a.offset::a.step]
    P_new = ps
    if a.banks_new:
        import mapbanks
        P_new = mapbanks.presets(a.banks_new)[a.offset::a.step]
        assert [(p['bank'], p['slot']) for p in P_new] == [(p['bank'], p['slot']) for p in ps], 'the two bank folders differ in slots'
    arrA = pitchlib.arrays([{k: v for k, v in p['P'].items() if k != 'bpm'} for p in ps]) if a.base_kind == 'new' else [None] * len(ps)
    arrB = [p.get('arrays') for p in P_new] if a.banks_new else (pitchlib.arrays([{k: v for k, v in p['P'].items() if k != 'bpm'} for p in ps]) if a.new_kind == 'new' else [None] * len(ps))
    jobs = []
    for k, (p, q) in enumerate(zip(ps, P_new)):
        ca = controls_for(p['P'], a.base_kind, arrA[k])
        cb = q['controls'] if a.banks_new else controls_for(q['P'], a.new_kind, arrB[k])
        jobs.append((k, a.base, a.new, ca, cb, '%s/%d %s' % (p['bank'], p['slot'], p['name'][:28]), dict(MOTION)))
    worst, differ, silent, errors = 0.0, [], 0, 0
    with Pool(max(1, (os.cpu_count() or 4) - 2)) as pool:
        for label, pk, d, bad in pool.imap(_one, jobs):
            worst = max(worst, d); silent += pk < 1e-6; errors += bool(bad)
            if d > 0: differ.append((label, d, pk))
            print('%-40s peak %.4f  max |new-old| %g %s' % (label, pk, d, bad[:1] if bad else ''), flush=True)
    print('presets %d | silent renders %d | scsynth errors %d | differing %d | worst difference %g' % (len(jobs), silent, errors, len(differ), worst))
    for d in differ: print('  DIFFERS %s: %g (peak %.4f, %.1f dB below)' % (d[0], d[1], d[2], 20 * np.log10(max(d[2], 1e-12) / d[1])))
    return 0 if not differ else 1


if __name__ == '__main__':
    sys.exit(main())
