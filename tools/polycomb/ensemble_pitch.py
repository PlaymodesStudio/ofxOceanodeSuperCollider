#!/usr/bin/env python3
"""The pitches the PolyComb ensembles give their voices: a Python reading of the PITCH block of
synthdefs/Source/Special/polycombbetabox.scd (the laws decoded from the ensembles and checked against Reaktor
voice by voice), for the PolyCombBox importer: it needs each voice's pitch to choose a pitch map, to set per-voice
levels (key scaling, Damp2) and FM depths, and to say how far a map is from the ensemble.

    notes(P, n) -> dict(osc=[n pitches], comb=[n], comb_tm=[n] (the resonator set's Tonal Mode output: Damp2 reads
                        it), random=[what is drawn at random and how it was fixed here], moving=[what the ensemble
                        changes over time that a static reading cannot hold])

P: played values in the PolycombBetaBox vocabulary (ensemble_played.py). The reading is STATIC: the held note 60
right after the ensemble was loaded, the modulators at rest. What the ensemble draws at random is fixed like this:
  - Mapping "Rndm" (a random 0..R per voice on every note): `u`, a value 0..1 per voice (default 0.5: the middle;
    even_draw() gives a fixed spread over the range)
  - detune: not added (a random -1..1 per voice x det: the caller routes it)
  - the sequencers' random octave / key / transpose: before their first draw the values the SynthDef holds
    (Octave Draw, Key Draw: what Reaktor's offline renders always give); once a clock redraws them, the most
    likely value (octave) or 0 (key, transpose).
"""
import math
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SCD = ROOT / 'synthdefs/Source/Special/polycombbetabox.scd'
_TABS = None


def tabs():
    """The SynthDef's scale tables, in the order of its Scale dropdowns: [(name, [semitones])]."""
    global _TABS
    if _TABS is None:
        text = SCD.read_text()
        block = text[text.index('tabs = ['):]
        block = '\n'.join(line.split('//')[0] for line in block[:block.index('];')].split('\n'))
        _TABS = []
        for m in re.finditer(r'\["([^"]+)",\s*(\[[^\]]*\]|\(0 \.\. 11\))\]', block):
            _TABS.append((m.group(1), list(range(12)) if m.group(2).startswith('(') else [float(v) for v in m.group(2)[1:-1].split(',')]))
    return _TABS


def table(row):
    name, values = tabs()[int(round(row))]
    return name, values


def sc_round(x, q=1.0):
    """SuperCollider's round: to the nearest multiple of q, halves up (q 0: as it is)."""
    return x if not q else math.floor(x / q + 0.5) * q


def legacy_index(P, pre, n):
    """The 1.7 / 6 / 7 index of every voice: [(1.7's own, the one Index Law picks)]."""
    osc = pre == 'osc'
    wave, step, bend = P.get(pre + 'mapwave', 0), P.get(pre + 'step', 0.0), P.get(pre + 'mapbend', 1.0)
    rept = max(1.0, P.get('oscmaprept', 1.0)) if osc else 1.0
    law = int(round(P.get('maplaw', 0)))
    from0 = 1 if (osc and law == 2) else 0
    out = []
    for v in range(1, n + 1):
        w = (1 + n / 2.0) - abs(v - n / 2.0) if int(round(wave)) == 1 else float(v)
        plain = step * n * (w / n) ** bend
        wc = n * (max(w - from0, 0.0) / n) ** bend
        q = step * sc_round(wc / rept) if osc else sc_round(step * wc / rept)
        out.append((plain, q if law >= 1 else plain))
    return out


def mapping(P, pre, n, u):
    """Today's Mapping: the index of every voice (u: the Rndm draw per voice, 0..1)."""
    reso = pre == 'comb'
    wave, st = int(round(P.get(pre + 'mapwave', 0))), max(P.get(pre + 'step', 0.0), 0.0)
    rnd, inv = P.get(pre + 'rand', 0.0), P.get(pre + 'inv', 0)
    length, q = max(P.get(pre + 'maplen', 1.0), 0.1), P.get(pre + 'mapq', 0.0)
    k, half, pd = n / (2.0 * length), n * 0.5, st * n
    out = []
    for v in range(1, n + 1):
        p = (((v - 1) / n) * length) % 1.0
        saw = 2 * p - 1
        sel = (saw, abs(saw), math.sin(2 * math.pi * p) * 0.5)[wave]
        w = sc_round(sel * k + half) if reso else sc_round((sel + 1) * k)
        x = u[v - 1] * rnd + w * st
        out.append(sc_round(sc_round((pd - x if inv else x) % 128), q))
    return out


def likely_octave(r):
    """|round(U(-r, r))|: its most likely value."""
    return float(math.floor(r / 2.0 + 0.5))


def even_draw(n, stride):
    """A "random" 0..1 per voice that is the same every time and covers the range evenly: voice i gets place
    (stride x i) mod n of n (stride and n without a common factor)."""
    while math.gcd(stride, n) != 1:
        stride += 1
    return [(((stride * i) % n) + 0.5) / n for i in range(n)]


def notes(P, n, u=None):
    """u: the Mapping's Rndm draw per voice, 0..1: one list for both sets or {'osc': [...], 'comb': [...]}."""
    u = u or [0.5] * n
    if not isinstance(u, dict):
        u = {'osc': u, 'comb': u}
    g = P.get
    random, moving = [], []
    tab = lambda row: table(row)[1]
    gtr = g('gtrans', 0.0)
    gp = g('transpose', 0.0) + g('gpitch', 0.0) + (g('fine', 0.5) - 0.5) * 2 + (g('bend', 0.5) - 0.5) * 24

    # the sequencers' draws
    def octaves(pre):
        base, r = 12 * g(pre + 'oct', 3.0), g(pre + 'octrand', 2.0)
        slots = int(round(g(pre + 'slots', 1)))
        drawn = g(pre + 'octstep', 0) or slots > 1 or (g('seqnotedraw', 0) >= (1 if pre == 'osc' else 2))
        if drawn and r > 0:
            random.append('%s random octave 0..%g, drawn again by its clock%s: the most likely (%g) here'
                          % (pre, r, ' / on every note' if g('seqnotedraw', 0) else '', likely_octave(r)))
            return base + 12 * likely_octave(r)
        if drawn:
            return base
        return base + 12 * g(pre + 'octdraw', 1)
    key_osc = 0.0
    if g('osckeyrand', 0.0) > 0 and (g('osckeystep', 0) or int(round(g('oscslots', 1))) > 1):
        random.append('osc random key +-%g degrees on its clock: 0 here' % g('osckeyrand'))
    tr_osc = 0.0
    if g('osctrrand', 0.0) > 0 and (g('osctrstep', 0) or int(round(g('oscslots', 1))) > 1 or g('seqnotedraw', 0)):
        random.append('osc random transpose +-%g st on its clock (both sets): 0 here' % g('osctrrand'))
    comb5 = int(round(g('combmode', 0))) == 5
    if int(round(g('combslots', 1))) > 1 or comb5:
        key_comb = 0.0
        if g('combkeyrand', 0.0) > 0:
            random.append('comb random key +-%g degrees on its clock: 0 here' % g('combkeyrand'))
    else:
        key_comb = g('combkeydraw', 2)
    for pre in ('osc', 'comb'):
        s = int(round(g(pre + 'slots', 1)))
        if s > 1 and int(round(g(pre + 'mode', 0))) in (0, 5, 6):
            moving.append('%s sequencer steps through %d tables every %g beats: the first here' % (pre, s, g(pre + 'tick', 16)))
    octs = {pre: octaves(pre) for pre in ('osc', 'comb')}

    def tone(pre, m, add, late, sub, post):
        """Sequence: index + add = a degree of the set's first table; + octaves + post semitones."""
        row = g(pre + 'scale', 0)
        t = tab(row)
        size = len(t)
        out = []
        for i, mi in enumerate(m):
            x = mi + add
            o = math.floor(x / size)
            oc = octs[pre] - (12 * sub if i == 0 else 0)
            out.append(12 * o + t[int(math.floor(x - size * o))] + oc + post)
        return out

    def harmonic(m, trans):
        return [(octs['comb'] + 60 + trans + 12 * math.log2(max(mi, 1.0))) if mi > 0 else (octs['comb'] + 60 + trans) for mi in m]

    def law17(pre, mode, idx, plain_harm, trans):
        add, row, base = 60 + trans + gtr, tab(g(pre + 'scale', 8)), g(pre + 'base', 60.0)
        out = []
        for plain, index in idx:
            x = index + add
            if mode == 2:
                xe = x + 0.0001
                o = math.floor(xe / 12)
                out.append(12 * o + row[min(11, max(0, int(math.floor(xe - 12 * o))))])
            elif mode == 3:
                lo = math.floor(x)
                xr = 2 * math.floor((lo + 1) * 0.5) if abs((x - lo) - 0.5) < 0.0002 else math.floor(x + 0.5)
                c = int(min(11, max(0, xr - 12 * math.floor(xr / 12))))
                out.append(x + row[c] - c)
            else:
                h = plain if plain_harm else index
                out.append(base if h == 0 else min(127.0, max(-127.0, base + 12 * math.log2(max(abs(h), 1e-9)) * (1 if h > 0 else -1))))
        return out

    tm = {}
    for pre in ('osc', 'comb'):
        mode = int(round(g(pre + 'mode', 0)))
        trans = g(pre + 'trans', 0.0)
        if mode in (2, 3, 4):
            tm[pre] = law17(pre, mode, legacy_index(P, pre, n), pre == 'comb', trans)
            continue
        if mode == 1:
            tm[pre] = harmonic(mapping(P, pre, n, u[pre]), trans)
            continue
        legacy = mode in (5, 6)
        m = [i[1] for i in legacy_index(P, pre, n)] if legacy else mapping(P, pre, n, u[pre])
        if not legacy and g(pre + 'rand', 0.0) > 0:
            random.append('%s Mapping Rndm %g: every voice a random index 0..%g on every note' % (pre, g(pre + 'rand'), g(pre + 'rand')))
        key = key_osc if pre == 'osc' else key_comb
        add = key + trans + gtr + g(pre + 'scalekey', 0.0) + (0.0001 if legacy else 0.0) + (tr_osc if pre == 'comb' else 0.0)
        post = g(pre + 'scaletrans', 0.0) + (tr_osc if pre == 'osc' else 0.0)
        tm[pre] = tone(pre, m, add, mode == 5, g(pre + 'seqsub', 0.0), post)

    def quant(x, q):
        return sc_round(x, q) if q > 0 else x
    osc = [quant(x, g('oscquant', 0.0)) + gp + g('oscpitch', 0.0) + 12 * g('oscoct8', 0.0) + g('oscfine', 0.0) for x in tm['osc']]
    comb = [quant(x, g('combquant', 0.0)) + gp + g('combpitch', 0.0) + 12 * g('comboct8', 0.0) + g('combfine', 0.0) for x in tm['comb']]
    if g('gatetrns', 0):
        moving.append('"gate trns": the played note moves the voices through the table (Global Trans) instead of transposing them')
    return dict(osc=osc, comb=comb, comb_tm=tm['comb'], random=random, moving=moving)


if __name__ == '__main__':
    sys.path.insert(0, str(pathlib.Path(__file__).parent))
    import ensemble_played as ep
    e = ep.Ensemble(sys.argv[1])
    for p in e.bank_presets(sys.argv[2] if len(sys.argv) > 2 else None):
        r = notes(p['params'], int(p['params'].get('voices', 24)))
        print('%-9s %3s %-22s %s  osc %s' % (p['bank'], p['slot'], p['name'][:22], p['era'], ' '.join('%.2f' % x for x in r['osc'][:12])))
