#!/usr/bin/env python3
"""The PROPOSED pitch model of DESIGN.md, written as the two halves it would have in the instrument:

    node_map(P, pre, n)   what the node computes from the pitch map (C++, at frame rate): every voice's GEOMETRY g_v
                          (the index shape before Step), the index chain, the law and its table, the static offsets
    synth_notes(...)      what the SynthDef computes (per control block): index = chain(g_v x Step + sign x u_v x Random),
                          then the law (scale degrees / key map / snap / harmonics), octaves and offsets

and notes(P, n, u, level) = both halves, or None when the preset needs something beyond `level` (LEVELS, cumulative:
the map extensions of DESIGN.md section 4). census.py compares it with tools/polycomb/ensemble_pitch.notes (the Python
reading of today's SynthDef PITCH block) for every voice of every bank preset.

Static reading, as ensemble_pitch: held note 60, modulators at rest, the sequencers' random draws at their frozen /
most likely values, detune and vibrato left out. What matters here is that the split is exact: the geometry can be
computed apart from Step (so Mono LFO -> Interval and the Random draw can stay in the synth), and every law of the
352 presets is one of a few law engines fed with node-made tables.
"""
import math
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'polycomb'))
import ensemble_pitch as ep    # noqa: E402

LEVELS = [
    'L1 scale degrees over any table, ramp index, whole Step',
    'L2 + Beta index shapes: Triangle / Sine, Num waves, Reverse, Group, Random',
    'L3 + harmonic series (today\'s law)',
    'L4 + 1.7 laws: key map (Manual / Scales), harmonics 1.7, index from 1',
    'L5 + 1.7 index shapes: circular, bend, fractional / negative Step, Pitch Quantize',
    'L6 + PolyComb 6 / 7: rounded index, Repeat, Scales&Chords 6, Sequence 7',
]

SEQ, HARM, KEYMAP, SNAP, HARM17 = 'seq', 'harm', 'keymap', 'snap', 'harm17'


def sc_round(x, q=1.0):
    return ep.sc_round(x, q)


# ══ NODE (C++ at frame rate): geometry, law, tables, static offsets ═══════════════════════════════════════════════
def node_map(P, pre, n):
    """-> dict(level, g, step, rnd, sign, chain, q, law, table, add, post, octs, sub, late, base) for one set."""
    g_ = P.get
    mode = int(round(g_(pre + 'mode', 0)))
    osc = pre == 'osc'
    m = dict(level=0, sign=1.0, rnd=0.0, q=0.0, chain='none', sub=0.0, late=False, base=60.0)
    step = g_(pre + 'step', 0.0)
    m['step'] = step
    if mode in (0, 1):
        # Beta's Mapping: a wave over the voices, rounded, then x Step (+ Random); Reverse: Step x N - index
        wave, L = int(round(g_(pre + 'mapwave', 0))), max(g_(pre + 'maplen', 1.0), 0.1)
        inv = bool(g_(pre + 'inv', 0))
        k, half = n / (2.0 * L), n * 0.5
        g = []
        for v in range(1, n + 1):
            p = (((v - 1) / n) * L) % 1.0
            saw = 2 * p - 1
            sel = (saw, abs(saw), math.sin(2 * math.pi * p) * 0.5)[wave]
            w = sc_round(sel * k + half) if not osc else sc_round((sel + 1) * k)
            g.append(n - w if inv else w)
        m.update(g=g, sign=-1.0 if inv else 1.0, rnd=g_(pre + 'rand', 0.0), chain='map', q=g_(pre + 'mapq', 0.0))
        m['step'] = max(step, 0.0)     # (the synth: max(Step + Mono LFO Interval, 0))
        lvl = 0
        if wave or inv or abs(L - 1) > 1e-6 or m['q'] or m['rnd'] > 0 or abs(step - round(step)) > 1e-6 or step < 0:
            lvl = 1
        if mode == 1:
            lvl = max(lvl, 2)
        m['level'] = lvl
    else:
        # the legacy index (1.7 / 6 / 7): place W (V, or 1.7's circular), bent; Index Law 6 / 7 rounds
        wave, bend = int(round(g_(pre + 'mapwave', 0))), g_(pre + 'mapbend', 1.0)
        law = int(round(g_('maplaw', 0)))
        rept = max(1.0, g_('oscmaprept', 1.0)) if osc else 1.0
        from0 = 1 if (osc and law == 2) else 0
        plain_harm = (not osc) and mode == 4          # the resonators' Harmonic 1.7 reads the unrounded index
        g = []
        for v in range(1, n + 1):
            w = (1 + n / 2.0) - abs(v - n / 2.0) if wave == 1 else float(v)
            if law == 0 or plain_harm:
                g.append(n * (w / n) ** bend)
            else:
                wc = n * (max(w - from0, 0.0) / n) ** bend
                g.append(sc_round(wc / rept) if osc else wc)
        m['g'] = g
        if law >= 1 and not osc and not plain_harm:
            m['chain'] = 'round'                      # resonators: round(Step x place)
        if law == 0 and mode in (2, 3, 4):
            plain = wave != 1 and abs(bend - 1) < 1e-6 and abs(step - round(step)) < 1e-6 and step >= 0 and not g_(pre + 'quant', 0.0)
            m['level'] = 3 if plain else 4
        else:
            m['level'] = 5
    # the law and its table
    gtr = g_('gtrans', 0.0)
    trans = g_(pre + 'trans', 0.0)
    if mode in (0, 5, 6):
        m['law'] = SEQ
        m['table'] = list(ep.table(g_(pre + 'scale', 0))[1])
        m['late'] = mode == 5
        m['sub'] = g_(pre + 'seqsub', 0.0)          # (every sequencer mode: the first voice Sub octaves lower)
    elif mode == 1:
        m['law'] = HARM
    elif mode == 2:
        m['law'], m['table'] = KEYMAP, list(ep.table(g_(pre + 'scale', 8))[1])
    elif mode == 3:
        m['law'], m['table'] = SNAP, list(ep.table(g_(pre + 'scale', 8))[1])
    else:
        m['law'], m['base'] = HARM17, g_(pre + 'base', 60.0)
    m['trans'], m['gtr'] = trans, gtr
    m['scalekey'], m['scaletrans'] = g_(pre + 'scalekey', 0.0), g_(pre + 'scaletrans', 0.0)
    return m


def static_draws(P):
    """The sequencers' random octave / key / transpose at their frozen or most likely values (ensemble_pitch's static
    reading; in the instrument these are drawn by the SynthDef: the motion part)."""
    g = P.get

    def octaves(pre):
        base, r = 12 * g(pre + 'oct', 3.0), g(pre + 'octrand', 2.0)
        slots = int(round(g(pre + 'slots', 1)))
        drawn = g(pre + 'octstep', 0) or slots > 1 or (g('seqnotedraw', 0) >= (1 if pre == 'osc' else 2))
        if drawn and r > 0:
            return base + 12 * ep.likely_octave(r)
        if drawn:
            return base
        return base + 12 * g(pre + 'octdraw', 1)
    comb5 = int(round(g('combmode', 0))) == 5
    key_comb = 0.0 if (int(round(g('combslots', 1))) > 1 or comb5) else g('combkeydraw', 2)
    return dict(octs={'osc': octaves('osc'), 'comb': octaves('comb')}, key={'osc': 0.0, 'comb': key_comb}, tr_osc=0.0)


# ══ SYNTH (SynthDef, per control block): index chain, law, octaves and offsets ═══════════════════════════════════
def synth_notes(m, n, u, octs, key, tr_osc, pre, comb_octs):
    out = []
    for i in range(n):
        x = m['g'][i] * m['step'] + m['sign'] * u[i] * m['rnd']
        if m['chain'] == 'map':
            idx = sc_round(sc_round(x % 128), m['q'])
        elif m['chain'] == 'round':
            idx = sc_round(x)
        else:
            idx = x
        law = m['law']
        if law == SEQ:
            legacy = m['level'] >= 5
            add = key + m['trans'] + m['gtr'] + m['scalekey'] + (0.0001 if legacy else 0.0) + (tr_osc if pre == 'comb' else 0.0)
            t = m['table']; size = len(t)
            xx = idx + add
            o = math.floor(xx / size)
            oc = octs - (12 * m['sub'] if i == 0 else 0)
            post = m['scaletrans'] + (tr_osc if pre == 'osc' else 0.0)
            out.append(12 * o + t[int(math.floor(xx - size * o))] + oc + post)
        elif law == HARM:
            p0 = comb_octs + 60 + m['trans']
            out.append(p0 + 12 * math.log2(max(idx, 1.0)) if idx > 0 else p0)
        elif law in (KEYMAP, SNAP):
            X = idx + 60 + m['trans'] + m['gtr']
            row = m['table']
            if law == KEYMAP:
                xe = X + 0.0001
                o = math.floor(xe / 12)
                out.append(12 * o + row[min(11, max(0, int(math.floor(xe - 12 * o))))])
            else:
                lo = math.floor(X)
                xr = 2 * math.floor((lo + 1) * 0.5) if abs((X - lo) - 0.5) < 0.0002 else math.floor(X + 0.5)
                c = int(min(11, max(0, xr - 12 * math.floor(xr / 12))))
                out.append(X + row[c] - c)
        else:
            h, base = idx, m['base']
            out.append(base if h == 0 else min(127.0, max(-127.0, base + 12 * math.log2(max(abs(h), 1e-9)) * (1 if h > 0 else -1))))
    return out


def notes(P, n, u, level):
    """Both halves: {'osc': [...], 'comb': [...]} with the per-set tuning added, or None beyond `level`."""
    g = P.get
    d = static_draws(P)
    gp = g('transpose', 0.0) + g('gpitch', 0.0) + (g('fine', 0.5) - 0.5) * 2 + (g('bend', 0.5) - 0.5) * 24
    res = {}
    for pre in ('osc', 'comb'):
        m = node_map(P, pre, n)
        if m['level'] > level:
            return None
        if m['law'] == SEQ and level == 0:
            # L1 serves today's Sequence only (the legacy sequencers come with L5)
            pass
        tm = synth_notes(m, n, u, d['octs'][pre], d['key'][pre], d['tr_osc'], pre, d['octs']['comb'])
        q = g(pre + 'quant', 0.0)
        if q > 0 and level < 4:
            return None
        res[pre] = [(sc_round(x, q) if q > 0 else x) + gp + g(pre + 'pitch', 0.0) + 12 * g(pre + 'oct8', 0.0) + g(pre + 'fine', 0.0) for x in tm]
    return res
