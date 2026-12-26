"""The POLYCOMB_2025 pitch law, per voice, from the study's formulas (study2025/REPORT.md section 2) and the Pitch Index
netlist (scratchpad study2025/pitch/oscmap.net.txt, the "deterministic" Core cells e867cdb94163 / 2bffad48a07d /
510c16b2bcf1 read with pitch_core.py).

    harmony(h)                  the Harmony state -> dict(slots, L, beats, extras)
    index(s, which, nv)         the Synth's Pitch Index of the oscillators' ('osc') or resonators' ('reso') map, 24 values
    notes(p, step=0, played=60, poly8=None, transpose=0)
                                each sounding voice's oscillator and resonator pitch (MIDI), without detune, vibratos and
                                LFOs: what pitch_native's notes() gives for the converted slot

Inferred, not rendered (the Reaktor rig cannot recall OCTOBER 2020 snapshots yet, study2025/render/README.md):
  - Quantize rounds to the nearest (x + 0.5 floored); Reaktor's Modulo / From Voice on a negative or fractional index
    are taken as floor (the same as the Box), which matters for GEIGER / GEIGER-TONAL / GEIGER_WIDER / CANIQUES
    (Global Inv -12: the oscillators' index is -12) and for TREMOLO PARTIALS (pow: fractional index);
  - the Overtones law adds 1 semitone (as wired: Log(n x Expon(1))), its Q rounds the series to semitones;
  - the Poly8 draws of a preset that does not redraw them on the clock come from Reaktor's Random [0..1] macro (LCG
    x1103515245 + 12345, & 0x7fffffff, seeded with the voice number, + 66, + 123), one draw at load.
"""
import json, math, os

HERE = os.path.dirname(os.path.abspath(__file__))
STUDY = os.path.join(os.path.dirname(HERE), 'study2025')
_T = None
_C = None


def tables():
    global _T, _C
    if _T is None:
        _T = json.load(open(os.path.join(STUDY, 'harmony_tables.json')))
        _C = {r['sid']: r for r in json.load(open(os.path.join(STUDY, 'controls25.json')))['Harmony']}
    return _T, _C


def chord_size(v): return 2 if v == 1 else 3 if v <= 14 else 4 if v <= 41 else 5 if v <= 82 else 6 if v <= 108 else 7
def scale_size(v): return 5 if v <= 18 else 6 if v <= 28 else 7 if v <= 60 else 8 if v <= 63 else 12


def entry_value(sid, entry_id):
    """a List's stored entry id -> (label, value)"""
    _, C = tables()
    for e in C[sid]['entries'] or []:
        if e[2] == entry_id: return e[0], int(round(e[1]))
    return None, None


MODES = {1: 'Micro', 2: 'Overtones', 3: 'User', 4: 'Scales', 5: 'Chords'}
# per slot: (Chords list, Scales list, User size, Inv, Root, Oct, mode switch, Overtones list, Overtones Q, Overtones size, Micro size)
SLOT_SIDS = [(66, 67, 68, 60, 61, 62, 69, 99, 101, 96, 95), (102, 103, 104, 105, 106, 107, 111, 109, 110, 108, 113),
             (114, 115, 116, 117, 118, 119, 123, 121, 122, 120, 125), (126, 127, 128, 129, 130, 131, 135, 133, 134, 132, 137)]
# the beat List: entry id -> beats per step (whole notes x 4: "1*4" = 4 bars)
BEATS = {6: 4.0, 1: 8.0, 14: 12.0, 15: 16.0, 16: 24.0, 17: 32.0, 18: 2.0, 19: 4.0 / 3, 20: 1.0, 21: 2.0 / 3, 22: 0.5,
         23: 1.0 / 3, 24: 0.25, 25: 1.0 / 6, 26: 0.125}
FIT_JAPAN = [0, 1, 1, 1, 5, 5, 5, 7, 8, 8, 12, 12]     # the Box library's "Fit Japan" (1.7's Scale Fitter: the same cell)


def harmony(h):
    """the Harmony state (sid -> value) -> its slots and extras"""
    T, _ = tables()
    g = lambda k, d=None: h.get(k, d)
    mode = MODES.get(g(69, 5), 'Chords')
    slots = []
    for k, (ch, sc, us, inv, root, octv, sw, otl, otq, ots, mis) in enumerate(SLOT_SIDS):
        m = MODES.get(g(sw, g(69, 5)), mode)
        s = dict(mode=m, inv=float(g(inv, 0) or 0), root=float(g(root, 0) or 0), oct=float(g(octv, 2) or 0))
        if m == 'Chords':
            lab, v = entry_value(66, g(ch, 19))
            n = chord_size(v); s.update(name=lab, notes=[float(x) for x in T['Chords']['values'][v][:n]])
        elif m == 'Scales':
            lab, v = entry_value(67, g(sc, 139))
            n = scale_size(v); s.update(name=lab, notes=[float(x) for x in T['Scales']['values'][v][:n]])
        elif m == 'User':
            n = int(round(g(us, 5) or 5))
            row = T['User' if k == 0 else 'User %d' % (k + 1)]['values'][0]
            s.update(name='User %d' % n, notes=[float(x) for x in row[:n]])
        elif m == 'Overtones':
            kind = {1: 'Even', 2: 'Odd', 3: 'All'}.get(g(otl, 1), 'Even')
            s.update(name='Overtones ' + kind, kind=kind, q=bool(g(otq, 0)), size=int(round(g(ots, 32) or 32)))
        else:
            s.update(name='Micro', size=int(round(g(mis, 5) or 5)))
        slots.append(s)
    p8 = g(141)
    x = dict(midi_trans=g(2, 1) == 1, midi_inv=g(1, -1) == 1,
             tr_random=float(g(16, 0) or 0), tr_q=float(g(18, 2) or 0), tr_step=bool(g(17, 0)), tr_abs=bool(g(21, 0)),
             pitch=float(g(19, 0) or 0), fine=float(g(20, 0) or 0), tr_smooth=float(g(150, 0) or 0),
             inv_random=float(g(22, 0) or 0), key=float(g(25, 0) or 0), index_step=float(g(28, 1) or 1),
             poly8=(p8 or {}).get('n', 0.0) if isinstance(p8, dict) else 0.0, poly8_range=float(g(143, 2) or 0),
             poly8_clock=g(144, -1) == 1, poly8_abs=bool(g(148, 1)),
             post_q=g(159, 2) == 1, post_q_scale=entry_value(158, g(158, 1))[0],
             circles=float(g(160, 0) or 0), circles_mod12=bool(g(161, 1)), trans_pct=g(171, -1) == 1,
             smooth=float(g(151, 0) or 0), midi_smooth=float(g(153, 0) or 0), slide=float(g(59, 0) or 0),
             order=g(5, 1))
    return dict(slots=slots, L=int(round(g(4, 1) or 1)), beats=BEATS.get(g(14, 15), 16.0), x=x)


# ── the Synth's Pitch Index ─────────────────────────────────────────────────────────────────────────────────────────
IDX = {'osc': dict(step=2332, length=2333, ph=2334, rept=2335, comb=2337, invert=2338, symm=2339, rndm=2340, q=2341, skew=2343,
                   round=2344, pwm=2345, pow=2574, hp=2381, offs=2565, chpoly=2346),
       'reso': dict(step=2604, length=2605, ph=2606, rept=2607, comb=2609, invert=2610, symm=2611, rndm=2612, q=2613, skew=2615,
                    round=2616, pwm=2617, pow=2614, hp=2623, offs=2624, chpoly=2620)}


def qround(x): return math.floor(x + 0.5)


def deterministic(ph, skew, rnd, pwm):
    """the Pitch Index's "deterministic" warp (round 0 .. 2: triangle .. raised cosine .. square)"""
    p = pwm
    lo, hi = p, 1 - p
    x = min(max(ph, lo), hi) if hi > lo else ph
    x = (x - p) / (1 - 2 * p) if abs(1 - 2 * p) > 1e-9 else x
    k = (skew + 1) / 2
    w = (x / k * 0.5 if x < k else 0.5 + (x - k) / (1 - k) * 0.5) if 0 < k < 1 else (x * 0.5 if k >= 1 else 0.5 + x * 0.5)
    tri = 2 * w if w < 0.5 else 1 - 2 * (w - 0.5)
    den = 1 + (1 - abs(skew))
    a = tri / den
    b = (1 - (math.cos(2 * math.pi * w) + 1) / 2) / den
    L = a + (b - a) * min(max(rnd, 0), 1)
    e = min(max(1 - (rnd - 1), 0), 1)
    y = 2 * L - 1
    return ((abs(y) ** e) * (1 if y >= 0 else -1) + 1) / 2


def pow_value(s, sid):
    v = s.get(sid)
    n = v.get('n', 0.5) if isinstance(v, dict) else 0.5
    return 2 * n - 1      # (the fader's range is not in the file: -1 .. 1 taken, the middle = no curve)


def index(s, which, nv):
    """the Pitch Index of voices 1 .. 24 (the ones up to nv sound): netlist of Oscillators / Resonators Pitch Map"""
    c = IDX[which]
    g = lambda k, d=0.0: float(s.get(c[k], d) if s.get(c[k], d) is not None else d)
    step, length, ph, rept = g('step', 0), max(g('length', 1), 1e-9), g('ph', 0), max(g('rept', 1), 1)
    comb, invert, symm, rndm, q = g('comb', 0), g('invert', 0) > 0, max(g('symm', 1), 1), g('rndm', 0), g('q', 0)
    skew, rnd, pwm = g('skew', 0), g('round', 0), g('pwm', 0)
    pw = pow_value(s, c['pow'])
    V = nv + 1.0
    out = []
    for v in range(1, 25):
        i_f = qround(v / rept)
        a = i_f / V * length + ph
        fr = a - math.floor(a)
        det = deterministic(fr, skew, rnd, pwm)
        i = qround(V * det)
        if invert: i = 1 + (V - i)
        cc = qround(abs(V * (i_f % 2) * comb - i))
        x = cc * (step / length)
        D = (step / length) * V / symm
        if D > 0:
            qq = math.floor(x / D); r = x - qq * D
            y = abs((qq % 2) * D - r) * symm
        else:
            y = x
        z = qround(abs(y))           # (Rndm 0 in every preset: the randomizer passes, Quantize 1 rounds)
        p = pw * 0.999
        dd = 2 * p / (1 - p)
        u = z / V
        w = V * (u * (dd + 1) / (dd * abs(u) + 1))
        if q > 0: w = math.floor(w / q + 0.5) * q
        out.append(w)
    return out


def table_note(notes, h):
    """T_ext(h): 12 floor(h / S) + T[h mod S] (floor for a negative index)"""
    S = len(notes)
    o = math.floor(h / S)
    return 12 * o + notes[int(math.floor(h - S * o))]


def lcg_draws(seed):
    s = seed & 0xffffffff
    s = (s * 1103515245 + 12345) & 0xffffffff
    return (s & 0x7fffffff) * 4.6566e-10


def poly8_fixed(H, nvh=24):
    """the Poly8 octaves of Harmony voices 1 .. 24 drawn once (no clock): 12 round(r1 rng), signed by r2 unless |x|"""
    x = H['x']
    out = []
    for j in range(1, nvh + 1):
        r0, r1, r2 = lcg_draws(j), lcg_draws(j + 66), lcg_draws(j + 123)
        o = 0.0
        if r0 < x['poly8']:
            o = 12.0 * qround(r1 * x['poly8_range'])
            if not x['poly8_abs'] and r2 < 0.5: o = -o
        out.append(o)
    return out


def harmony_voice(H, slot, j, trans):
    """P of Harmony voice j (1 ..), slot index `slot`: the slot's law + Root + 12 Oct + trans"""
    s = H['slots'][slot]
    hidx = (j - 1) * H['x']['index_step'] + s['inv'] + H['x']['key']
    if s['mode'] in ('Chords', 'Scales', 'User'):
        m = table_note(s['notes'], hidx)
    elif s['mode'] == 'Overtones':
        n = {'Even': 2 * hidx + 2, 'Odd': 2 * hidx + 1, 'All': hidx + 1}[s['kind']]
        m = 1 + 12 * math.log2(max(n, 1e-9))
        if s['q']: m = qround(m)
    else:
        m = hidx * 12 / max(s['size'], 1)
    return m + s['root'] + 12 * s['oct'] + trans


def size_of(H, slot):
    s = H['slots'][slot]
    return len(s['notes']) if s['mode'] in ('Chords', 'Scales', 'User') else s['size']


def notes(p, step=0, played=60.0, poly8=None, rtrans=0.0, inv_mod=0.0):
    """each sounding voice's oscillator and resonator pitch at Harmony step `step` (the slot index c), held note `played`,
    random transpose `rtrans` (semitones) and a Global Inv modulation `inv_mod` (index steps), without detune, vibratos
    and LFO movement. poly8: the Harmony voices' Poly8 octaves (24, or None)."""
    s = p['insts']['Synth']; H = p['H']
    g = lambda k, d=0.0: float(s.get(k, d) if s.get(k) is not None else d)
    nv = max(1, min(24, int(round(24 * g(2597, 1)))))
    x = H['x']
    trans = x['pitch'] + x['fine'] + (played - 60 if x['midi_trans'] else 0) + rtrans
    slot = step % H['L']
    S = size_of(H, slot)
    P_H = [harmony_voice(H, slot, j, trans) for j in range(1, 65)]   # (Harmony has 24 voices: beyond, as if it had more: inferred)
    if poly8 is not None: P_H = [a + b for a, b in zip(P_H, list(poly8) + [0.0] * 40)]
    if x['post_q']:
        assert x['post_q_scale'] == 'Japan', x['post_q_scale']
        P_H = [a + (FIT_JAPAN[int(qround(a)) % 12] - (int(qround(a)) % 12)) for a in P_H]
    root = H['slots'][slot]['root'] + trans
    gp = g(1310) + g(1315) + g(2650)       # Global Pitch: Pitch + fine + bend (vibrato, polydetune, LFOs at rest: 0)
    out = {}
    for which, (pitch, oct8, fine) in (('osc', (128, 1342, 637)), ('reso', (1737, 1780, 1746))):
        c = IDX[which]
        idx = index(s, which, nv)
        inv = g(1313) + inv_mod + g(c['offs'])
        res = []
        for v in range(nv):
            i = idx[v] + inv
            if s.get(c['hp'], 2) == 1:                 # H: the harmonic series of the Harmony root
                law = root + 12 * math.log2(max(i + 1, 1e-9))
            elif s.get(c['chpoly']) == 'root':        # "chpoly" Receive set to the root: every chord tone = the root
                law = 12 * math.floor(i / S) + root
            else:
                o = math.floor(i / S)
                law = 12 * o + P_H[int(math.floor(i - S * o))]
            res.append(law + gp + g(pitch) + 12 * g(oct8) + g(fine))
        out[which] = res
    return out
