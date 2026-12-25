# The three tracks as scsynth node graphs: today's preset (lanes as gen.py writes them), the one-lane version
# (onelane/gen_snippet.py), and for the sinus tracks an exact drive (every event on its own sample, audio-rate),
# the reference both approximate.
import numpy as np
from rig import Rig, st, SR, BLK, T0, T1, SPB, SILENT, GTR, LEAD, lane_events, voicing

# ---------------- today's constants (gen.py, as in the generated preset 206)
SINUS = {
    4: dict(amp=dict(attack=1.122018, decay=7.943282, sustain=1.0, release=56.234133), peak=[0.755906, 0.755906], phase=-0.033205),
    5: dict(amp=dict(attack=0.630957, decay=100000.0, sustain=0.0, release=865.964323), peak=[1.0, 0.035939], phase=-0.034875,
            penv=dict(attack=0.1, decay=100000.0, sustain=1.0, release=3651.741273), ppeak=[1.0, 0.226757], bend=3.0),
}
SINUS_GHOSTS = [m + 2.90859375 for m in (60, 72, 78, 84, 90, 120, 126, 132, 138, 144, 156)]
SINUS_GHOST_BEATS = 0.01
SINUS_PITCH_LEAD = 0.375
NOISE_RES = 0.73; NOISE_ATT = 10 ** (7.0 / 20); NOISE_REL = 1.0
NOISE_CUT = {28: (0.0035, 55.5230), 30: (0.0040, 59.5216), 31: (0.0040, 61.5458), 120: (111.1714, 119.9973)}
def noise_cutoffs(p): return ((p - 64) / 64.0 * 127.0, 120.0) if p > 64 else (0.0, p / 64.0 * 127.0)
def noise_peak(p, v): return 0.5 * (0.5 if p > 64 else 1.0) * v / 127.0

def two(v): return [float(v), float(v)]

def in_song(notes, keep_zero=False):
    return sorted((max(a, T0), min(b, T1), p, v) for a, b, p, v in notes if b > T0 and a < T1 and (keep_zero or b - a > 1e-3))

# ---------------- sinus: the chain shared by every version
def sinus_chain(r, idx, gtr):
    S = SINUS[idx]
    r.node('env', 'EventADSR2', 2, dict(trigger=[0, 0], gate=[0, 0], attack=two(S['amp']['attack']), decay=two(S['amp']['decay']),
                                        sustain=two(S['amp']['sustain']), release=two(S['amp']['release']), peak=list(S['peak'])))
    r.node('osc', 'SinReset2', 2, dict(pitch=[25.0, 25.0], phase=two(S['phase']), fm_in=[0.0, 0.0], reset=[0, 0], levels=[0.0, 0.0],
                                       gtrbus=float(GTR if gtr else -1)))
    r.node('sat', 'ParabolicSaturator2', 2, {})
    r.node('mono', 'ChannelMapper2', 2, dict(mapping=[1.0, 1.0], gaincomp=[0.0, 0.0]))
    r.node('dup', 'ChannelDuplicator2', 2, dict(idx=[0.0, 0.0]))
    r.cable('env', 'osc', 'levels'); r.inp('osc', 'sat'); r.inp('sat', 'mono'); r.inp('mono', 'dup'); r.to_hw('dup', 0)

def pitch_fall(r, idx, ppeak):
    S = SINUS[idx]
    r.node('penv', 'EventADSR2', 2, dict(trigger=[0, 0], gate=[0, 0], attack=two(S['penv']['attack']), decay=two(S['penv']['decay']),
                                         sustain=two(S['penv']['sustain']), release=two(S['penv']['release']), peak=list(ppeak)))
    r.node('fall', 'Mapper2', 2, dict(mininput=two(0), maxinput=two(1), minoutput=two(-S['bend']), maxoutput=two(0), iquantize=[0, 0]))
    r.inp('penv', 'fall')

def sinus_today(idx, notes, gtr=False, tap_env=True):
    """gen.py sinus_graph: MultiGate rows -> env Trigger/Gate, osc Reset (+ penv); sinus B: Sig written 0.375 s ahead."""
    r = Rig(nout=4)
    S = SINUS[idx]
    ns = in_song(notes)
    if idx == 5:
        # build order: front nodes first so their outputs exist in the block the chain reads them
        r.node('sig', 'Sig2', 2, dict(value=[25.0, 25.0]))
        pitch_fall(r, idx, S['ppeak'])
        r.node('add', 'Arithmetic2', 2, dict(operation=0))
        r.inp('sig', 'add', 'in1'); r.inp('fall', 'add', 'in2')
    sinus_chain(r, idx, gtr)
    if idx == 5: r.cable('add', 'osc', 'pitch')
    gk = [('env', 'trigger'), ('env', 'gate'), ('osc', 'reset')] + ([('penv', 'trigger'), ('penv', 'gate')] if idx == 5 else [])
    blocks = []                         # (start, end, row)
    if idx == 4:
        for k, (a, b, p, v) in enumerate(ns): blocks.append((a, b, k % 2))
    else:
        for a, b, p, v in ns: blocks.append((a, b, 0))
        for g in SINUS_GHOSTS:
            if T0 <= g < T1: blocks.append((g, g + SINUS_GHOST_BEATS * SPB, 1))
    ch = sorted([(a, 1, row) for a, b, row in blocks] + [(b, 0, row) for a, b, row in blocks], key=lambda c: (c[0], c[1]))
    g = [0.0, 0.0]
    for t, on, row in ch:
        g[row] = float(on)
        for k, pn in gk: r.set(st(t), k, pn, list(g))
    if idx == 5:                        # the pitch curve: a step SINUS_PITCH_LEAD before each note that changes pitch
        prev = 25.0
        for a, b, p, v in ns:
            if float(p) != prev:
                r.set(st(a - SINUS_PITCH_LEAD), 'sig', 'value', two(p)); prev = float(p)
    if tap_env: r.tap('env', 2, 2)
    return r

LATCH = False
def onelane_front(r, nch, pitch0, vel_target):
    """The one-lane front end (gen_snippet.py): Gate In (Sample and Hold following its input) -> Note On (LogicOps OR, threshold
    0.99: 1 from the last sample of the block where the gate rose to the first sample of the block where it fell); Pitch In
    (Sample and Hold following the lane's pitch)."""
    r.node('gin', 'SampleAndHold%d' % nch, nch, dict(input=[0.0] * nch, gate=[1.0] * nch, edge=0.0), outs=('output', 'last_mono'))
    r.node('non', 'LogicOps%d' % nch, nch, dict(operation=[5.0] * nch, threshold=[0.99] * nch))
    r.inp('gin', 'non', 'in1', port='output'); r.silent('non', 'in2')
    if LATCH:     # variant: the pitch latched by Note On (measured, not delivered)
        r.node('pit', 'SampleAndHold%d' % nch, nch, dict(input=[float(pitch0)] * nch, gate=[0.0] * nch, edge=1.0), outs=('output', 'last_mono'))
        r.cable('non', 'pit', 'gate')
    else:         # delivered: Pitch In follows the lane's pitch, like Gate In
        r.node('pit', 'SampleAndHold%d' % nch, nch, dict(input=[float(pitch0)] * nch, gate=[1.0] * nch, edge=0.0), outs=('output', 'last_mono'))

LATENCY_MS = 0.0          # the timeline track's latency offset (track menu; live scheduler only): variant, not delivered
def drive_onelane(r, notes, voices, live, pitch_target, vel_target, gate_target=('gin', 'input'), vel_scale=1.0):
    lp, lv = (0.002, 0.001) if live else (0.0, 0.0)
    sh = LATENCY_MS / 1000.0
    ev, slot = lane_events([(a + sh, b + sh, p, v * vel_scale) for a, b, p, v in notes], voices, lp, lv)
    for t, role, vec in ev:
        tt = 0.0 if t < 0 else st(t)
        if role == 'pitch': r.set(tt, pitch_target[0], pitch_target[1], vec)
        elif role == 'vel': r.set(tt, vel_target[0], vel_target[1], vec)
        else: r.set(tt, gate_target[0], gate_target[1], vec)
    return slot

def sinus_onelane(idx, notes, live=False, gtr=False, ghosts='none', voices=2, tap_env=True, gpitch=-2, glen=1/32.0, gvel=0.035939):
    """ghosts: 'none' (dropped), 'note' (an ordinary short quiet note: pitch-2, velocity 0.035939 x 127, 1/32 beat),
    'exact' (REAPER's own note: same pitch, velocity 127, 63.9 samples long: one sample of attack, as in Reaktor; scheduled path only)"""
    r = Rig(nout=4)
    ns = [(a, b, p, v / 127.0) for a, b, p, v in in_song(notes)]
    if idx == 5 and ghosts != 'none':
        main = {round(a, 3): p for a, b, p, v in ns}
        for gt in SINUS_GHOSTS:
            if not (T0 <= gt < T1): continue
            p = main[round(gt - 2.90859375, 3)]
            if ghosts == 'note': ns.append((gt, gt + glen * SPB, p + gpitch, gvel))     # glen in beats
            else: ns.append((gt, gt + 63.9 / SR, p, 1.0))
        ns.sort()
    onelane_front(r, 2, ns[0][2], None)
    if idx == 5:
        pitch_fall(r, idx, [1.0, 1.0])
        r.node('add', 'Arithmetic2', 2, dict(operation=0))
        r.inp('pit', 'add', 'in1', port='output'); r.inp('fall', 'add', 'in2')
        r.cable('non', 'penv', 'trigger'); r.cable('gin', 'penv', 'gate', port='output')
    sinus_chain(r, idx, gtr)
    r.set(0.0, 'env', 'peak', two(ns[0][3]))
    r.cable('non', 'env', 'trigger'); r.cable('gin', 'env', 'gate', port='output'); r.cable('non', 'osc', 'reset')
    if idx == 5: r.cable('add', 'osc', 'pitch')
    else: r.cable('pit', 'osc', 'pitch', port='output')
    slot = drive_onelane(r, ns, voices, live, ('pit', 'input'), ('env', 'peak'))
    if tap_env: r.tap('env', 2, 2)
    r.notes = ns; r.slot = slot
    return r

def sinus_exact(idx, notes, ghosts=True):
    """Every note-on / note-off on its own sample, as audio signals (the graph's sound with Reaktor's events; no control blocks).
    Sinus B: the 11 ghost notes that sound in REAPER's stem, 1 sample long (Reaktor: one sample of attack)."""
    r = Rig(nout=4)
    S = SINUS[idx]
    ns = [(a, b, p, v / 127.0) for a, b, p, v in in_song(notes)]
    if idx == 5 and ghosts:
        main = {round(a, 3): p for a, b, p, v in ns}
        for gt in SINUS_GHOSTS:
            if T0 <= gt < T1: ns.append((gt, gt + 1.0 / SR, main[round(gt - 2.90859375, 3)], 1.0))
        ns.sort()
    slot, end, _ = voicing(ns, 2)
    N = int(round(st(T1 + 6.0) * SR))
    gate = np.zeros((N, 2), np.float32); pitch = np.zeros((N, 2), np.float32); peak = np.zeros((N, 2), np.float32)
    pitch[:] = ns[0][2]; peak[:] = ns[0][3]
    for i, (a, b, p, v) in enumerate(ns):
        s = slot[i]; i0 = int(round(st(a) * SR)); i1 = max(i0 + 1, int(round(st(end[i]) * SR)))
        gate[i0:i1, s] = 1.0; pitch[i0:, s] = p; peak[i0:, s] = v
    bufs = {}
    r.dir = r_dir()
    for nm, arr in (('g', gate), ('p', pitch), ('v', peak)):
        bufs[nm] = [r.buffer(arr[:, k]) for k in range(2)]
    # one PlayBuf per channel into consecutive buses (a 2-channel bus per signal)
    for nm in ('g', 'p', 'v'):
        r.nodes['x' + nm] = dict(id=None, def_=None, nch=2, out={'out': r.bus(2)})
        for k in range(2):
            nid = r.nextid; r.nextid += 1
            r.at(0.0, '/s_new', 'oneBuf1', nid, 1, 1, 'buf', bufs[nm][k], 'out', r.nodes['x' + nm]['out']['out'] + k)
    if idx == 5:
        pitch_fall(r, idx, [1.0, 1.0])
        r.node('add', 'Arithmetic2', 2, dict(operation=0))
        r.inp('xp', 'add', 'in1'); r.inp('fall', 'add', 'in2')
        r.cable('xg', 'penv', 'trigger'); r.cable('xg', 'penv', 'gate')
    sinus_chain(r, idx, False)
    r.cable('xg', 'env', 'trigger'); r.cable('xg', 'env', 'gate'); r.cable('xg', 'osc', 'reset'); r.cable('xv', 'env', 'peak')
    if idx == 5: r.cable('add', 'osc', 'pitch')
    else: r.cable('xp', 'osc', 'pitch')
    r.tap('env', 2, 2)
    r.notes = ns; r.slot = slot
    return r

_DIR = {'d': None}
def r_dir():
    import os
    from rig import WORK
    d = _DIR['d'] or os.path.join(WORK, 'tmp'); os.makedirs(d, exist_ok=True); return d

# ---------------- NOISE
def noise_chain(r, locked, trig_src):
    """EventADSR -> Noise (Clip) -> HP -> LP -> L = R. locked: a noise buffer restarted at each attack in place of the Noise node."""
    r.node('env', 'EventADSR1', 1, dict(trigger=[0], gate=[0], attack=[NOISE_ATT], decay=[100.0], sustain=[1.0], release=[NOISE_REL], peak=[0.5]))
    return r

def noise_tail(r, locked, trig_bus_key, trig_port, lev_key):
    if locked is None:
        r.node('noi', 'Noise1', 1, dict(type=4.0, density=[0.5], levels=[0.0]))
        r.cable(lev_key, 'noi', 'levels')
    elif isinstance(locked, str) and locked == 'register':
        # RegisterNoise (sandglassdust/extras): Reaktor's register at the song position. No transport offline: Sync off, started at
        # the render's first sample = song T0 - LEAD = sample -LEAD x SR of the stem (a play start on a block boundary)
        r.node('noi', 'RegisterNoise1', 1, dict(levels=[0.0]), init=dict(position=-LEAD * SR, tsync=0.0))
        r.cable(lev_key, 'noi', 'levels')
    else:
        r.dir = r_dir(); bn = r.buffer(locked)
        r.node('noi', 'oneLockedNoise', 1, dict(buf=float(bn)))
        r.inp(trig_bus_key, 'noi', 'trig', port=trig_port); r.inp(lev_key, 'noi', 'lev')
    r.node('hp', 'CompensatedSVF1', 1, dict(cutp=[0.004], res=[NOISE_RES], type=[0.0]))
    r.node('lp', 'CompensatedSVF1', 1, dict(cutp=[61.5458], res=[NOISE_RES], type=[2.0]))
    r.node('dup', 'ChannelDuplicator2', 2, dict(idx=[0.0, 0.0]))
    r.inp('noi', 'hp'); r.inp('hp', 'lp'); r.inp('lp', 'dup'); r.to_hw('dup', 0)

def noise_today(notes, locked=None):
    r = Rig(nout=4)
    ns = in_song(notes)
    BLKS = 64.0 / SR
    if locked is not None and not isinstance(locked, str):     # the Trigger lane's value as an audio bus, only to restart the locked noise where the envelope starts
        r.node('tbus', 'SampleAndHold1', 1, dict(input=[0.0], gate=[1.0], edge=0.0), outs=('output', 'last_mono'))
    noise_chain(r, locked, None)
    noise_tail(r, locked, 'tbus', 'output', 'env')
    for a, b, p, v in ns:
        e = b - BLKS
        for k, pn in (('env', 'gate'), ('env', 'trigger')): r.set(st(a), k, pn, [1.0]); r.set(st(e), k, pn, [0.0])
        if locked is not None and not isinstance(locked, str): r.set(st(a), 'tbus', 'input', [1.0]); r.set(st(e), 'tbus', 'input', [0.0])
        hp, lp = NOISE_CUT.get(p, noise_cutoffs(p))
        tl = st(a - 0.040)
        r.set(tl, 'env', 'peak', [noise_peak(p, v)]); r.set(tl, 'hp', 'cutp', [hp]); r.set(tl, 'lp', 'cutp', [lp])
    r.tap('env', 2, 1); r.tap('hp', 3, 1)
    r.notes = ns
    return r

def noise_onelane(notes, live=False, locked=None, law='exact'):
    """law 'exact': LP = min(pitch x 127/64, 127 or 120 above note 64); 'one': LP from one Mapper clamped at 120 (wrong for 61..64)."""
    r = Rig(nout=4)
    ns = [(a, b, p, v / 127.0) for a, b, p, v in in_song(notes)]
    onelane_front(r, 1, ns[0][2], None)
    r.node('mhp', 'Mapper1', 1, dict(mininput=[64.0], maxinput=[128.0], minoutput=[0.0], maxoutput=[127.0], iquantize=[0]))
    if law == 'exact':
        r.node('mlp', 'Mapper1', 1, dict(mininput=[0.0], maxinput=[64.0], minoutput=[0.0], maxoutput=[127.0], iquantize=[0]))
        r.node('mtop', 'Mapper1', 1, dict(mininput=[64.0], maxinput=[64.001], minoutput=[127.0], maxoutput=[120.0], iquantize=[0]))
        r.node('lpmin', 'Arithmetic1', 1, dict(operation=6.0))
    else:
        r.node('mlp', 'Mapper1', 1, dict(mininput=[0.0], maxinput=[64.0 * 120.0 / 127.0], minoutput=[0.0], maxoutput=[120.0], iquantize=[0]))
    r.node('mlev', 'Mapper1', 1, dict(mininput=[64.0], maxinput=[64.001], minoutput=[0.5], maxoutput=[0.25], iquantize=[0]))
    for m in ('mhp', 'mlp', 'mlev') + (('mtop',) if law == 'exact' else ()): r.inp('pit', m, 'in', port='output')
    if law == 'exact': r.inp('mlp', 'lpmin', 'in1'); r.inp('mtop', 'lpmin', 'in2')
    noise_chain(r, locked, None)
    r.set(0.0, 'env', 'peak', [ns[0][3]])
    r.cable('non', 'env', 'trigger'); r.cable('gin', 'env', 'gate', port='output')
    r.node('mul', 'Arithmetic1', 1, dict(operation=2.0))
    r.inp('env', 'mul', 'in1'); r.inp('mlev', 'mul', 'in2')
    noise_tail(r, locked, 'non', 'out', 'mul')
    r.cable('mhp', 'hp', 'cutp'); r.cable('lpmin' if law == 'exact' else 'mlp', 'lp', 'cutp')
    drive_onelane(r, ns, 1, live, ('pit', 'input'), ('env', 'peak'))
    r.tap('mul', 2, 1); r.tap('hp', 3, 1)
    r.notes = ns
    return r

def noise_exact(notes, locked=None):
    """Reaktor's own timing: gate, peak and both cutoffs change on the note-on sample (audio-rate signals), the fitted cutoffs."""
    r = Rig(nout=4)
    ns = in_song(notes)
    n = int(round(st(T1 + 2.0) * SR))
    g = np.zeros(n, np.float32); pk = np.zeros(n, np.float32); hp = np.zeros(n, np.float32); lp = np.zeros(n, np.float32)
    h0, l0 = NOISE_CUT[ns[0][2]]; pk[:] = noise_peak(ns[0][2], ns[0][3]); hp[:] = h0; lp[:] = l0
    for a, b, p, v in ns:
        i0 = int(round(st(a) * SR)); i1 = int(round(st(b) * SR))
        g[i0:i1] = 1.0; h, l = NOISE_CUT.get(p, noise_cutoffs(p)); hp[i0:] = h; lp[i0:] = l; pk[i0:] = noise_peak(p, v)
    r.dir = r_dir()
    for nm, arr in (('xg', g), ('xv', pk), ('xh', hp), ('xl', lp)):
        bn = r.buffer(arr); r.nodes[nm] = dict(id=None, def_=None, nch=1, out={'out': r.bus(1)})
        nid = r.nextid; r.nextid += 1; r.at(0.0, '/s_new', 'oneBuf1', nid, 1, 1, 'buf', bn, 'out', r.nodes[nm]['out']['out'])
    noise_chain(r, locked, None)
    r.cable('xg', 'env', 'trigger'); r.cable('xg', 'env', 'gate'); r.cable('xv', 'env', 'peak')
    noise_tail(r, locked, 'xg', 'out', 'env')
    r.cable('xh', 'hp', 'cutp'); r.cable('xl', 'lp', 'cutp')
    r.tap('env', 2, 1); r.tap('hp', 3, 1)
    r.notes = ns
    return r
