"""features.py: what each OCTOBER 2020 preset (and Bank 3 / Bank 4 / BEAMS) of POLYCOMB_2025 actually uses.

Reads presets25.json (extract25.py). A modulation route is "used" when its Receive points at a source and the gain
fader paired with it (same macro, next to it on the panel) is not 0. Prints a markdown table and writes
features25.json. Columns:
  src     oscillator Shape (Switch sid 11; ids: 1 Saw 2 SawFM 3 Pulse 4 Triangle 5 Sine 6 Noise 7 Impulse 8 geiger
          9 click 10 sample 12 off 13 BLsaw)
  comb    Resonators: On switch 2410 (1 on / 2 off) and type 2540 (carbon / complex / simple), Feed 2539, d/w 2409
  map     the two pitch maps' H/P switch (2381 osc, 2623 reso): P = Harmony chords, H = harmonic series of the root
  harm    Harmony mode of the slots (Switch 69: Micro / Overtones / User / Scales / Chords), Len (slots stepped by the
          clock), the chord / scale of slot 1 (+ more slots when Len > 1), Root / Oct of slot 1
  hx      Harmony extras that are not neutral: rT (Transpose rndm), MIDI-T (MIDI note transposes), P8 (Poly8 probability > 0),
          PQ (Post Q quantizer on), Ci (Circles step != 0), T% (trans% on), sm (smoothers), Inv, Step
  lfo     POLY LFO 1/2/3 modes (2118 / 2512 / 2690: d deterministic, r random, b brownian, m monobrownian)
  new mods  routes from LFO3 / PolyLFO3 / Tremolo / ADSR / delta with non-zero gain, and other post-PolyComb-10 blocks
          in use: FMlfo (FM gain), Fenv (post filter env), sub (subOSC amp), SinSh (Sine Shaper on), pdet (polydetune),
          GPmod (Global Pitch receives), offs (pitch map offs), ring (RingMod gain)
  fx      Compressor (Switch 41 value 1 = ?), delay dw, Metaverb Mix, Tube On, SineShaper On (1), Brick on, EQ On
"""
import json, os, collections

HERE = os.path.dirname(os.path.abspath(__file__))
SHAPES = {1: 'Saw', 2: 'SawFM', 3: 'Pulse', 4: 'Tri', 5: 'Sine', 6: 'Noise', 7: 'Impulse', 8: 'geiger', 9: 'click', 10: 'sample', 12: 'off', 13: 'BLsaw'}
COMB = {1: 'carbon', 2: 'complex', 3: 'simple'}
MODES = {1: 'Micro', 2: 'Overtones', 3: 'User', 4: 'Scales', 5: 'Chords'}
LFOM = {1: 'd', 2: 'r', 3: 'b', 4: 'm'}
# Receive sid -> (gain sid, destination)
ROUTES = {987: (986, 'pre cut'), 1346: (1345, 'pre cut'), 158: (58, 'post cut'), 1344: (1343, 'post cut'),
          1355: (1354, 'FM'), 1728: (1727, 'sample'), 1732: (1731, 'sample'), 2434: (2435, 'osc amp'), 2436: (2437, 'osc amp'),
          134: (55, 'osc pitch'), 1325: (1326, 'post trem'), 1738: (1736, 'reso pitch'), 1979: (1985, 'ring'),
          2441: (2442, 'comb mix'), 1998: (1999, 'amp'), 1986: (1987, 'global pitch'), 2430: (2431, 'global pitch'),
          2432: (2433, 'global pitch'), 2632: (2633, 'sub trem'), 2707: (2708, 'sub pitch'), 2739: (2740, 'sub amp'),
          2714: (2715, 'tremolo F'), 2718: (2719, 'tremolo A'), 2533: (2536, 'delta'), 2534: (2535, 'delta')}
NEW_SOURCES = ('LFO3', 'PolyLFO3', 'Tremolo', 'ADSR', 'delta')


def lab(entries, v):
    for e in entries or []:
        if e[2] == v: return e[0]
    return str(v)


def main():
    P = json.load(open(os.path.join(HERE, 'presets25.json')))
    C = json.load(open(os.path.join(HERE, 'controls25.json')))
    hent = {r['sid']: r.get('entries') for r in C['Harmony']}
    banks = ('OCTOBER 2020', 'Bank 3', 'Bank 4', 'BEAMS')
    by = collections.defaultdict(dict)
    for p in P:
        if p['file'] == 'p25' and p['bank'] in banks:
            by[(p['bank'], p['slot'], p['name'])][p['instrument']] = p['values']
    rows = []
    for (bank, slot, name), inst in sorted(by.items(), key=lambda kv: (banks.index(kv[0][0]), kv[0][1])):
        s = inst.get('Synth', {}); h = inst.get('Harmony', {})
        g = lambda k, d=None: s.get(str(k), d)
        hv = lambda k, d=None: h.get(str(k), d)
        r = dict(bank=bank, slot=slot, name=name, stored=len(s))
        r['src'] = SHAPES.get(g(11), g(11))
        r['comb'] = '%s%s fb%.2f dw%.2f' % ('' if g(2410, 1) == 1 else 'OFF ', COMB.get(g(2540), '?'), g(2539, 0) or 0, g(2409, 0) or 0)
        r['map'] = '/'.join({1: 'H', 2: 'P'}.get(g(k), '∅') for k in (2381, 2623))
        if h:
            L = int(hv(4, 1)); mode = MODES.get(hv(69), '?')
            chords = []
            for k in range(L):
                base = [(66, 67, 68, 61, 62), (102, 103, 104, 106, 107), (114, 115, 116, 118, 119), (126, 127, 128, 130, 131)][k]
                if mode == 'Chords': c = lab(hent.get(base[0]), hv(base[0]))
                elif mode == 'Scales': c = lab(hent.get(base[1]), hv(base[1]))
                elif mode == 'User': c = 'user%d' % int(hv(base[2], 0))
                elif mode == 'Overtones': c = 'ot%s' % lab(hent.get(99 if k == 0 else 109 + 12 * (k - 1)), hv(99 if k == 0 else 109 + 12 * (k - 1)))
                else: c = 'micro'
                chords.append('%s r%d o%d' % (c, int(hv(base[3], 0)), int(hv(base[4], 0))))
            r['harm'] = '%s L%d: %s' % (mode, L, '; '.join(chords))
            x = []
            if (hv(16) or 0) > 0: x.append('rT%d/Q%d' % (hv(16), hv(18)))
            if hv(2) == 1: x.append('MIDI-T')
            if hv(1) == 1: x.append('MIDI-Inv')
            p8 = (hv(141) or {}).get('n', 0) if isinstance(hv(141), dict) else 0
            if p8 > 0: x.append('P8 p%.2f rng%d%s%s' % (p8, hv(143, 0), '' if hv(144) == 1 else ' noclk', ' up' if hv(148) == 1 else ''))
            if hv(159) == 1: x.append('PQ ' + lab(hent.get(158), hv(158)))
            if hv(160) not in (None, 0, 0.0): x.append('Ci%+d' % hv(160))
            if hv(171) == 1: x.append('T%')
            if any((hv(k) or 0) > 0 for k in (150, 151, 153)): x.append('sm')
            if (hv(60) or 0) > 0: x.append('Inv%d' % hv(60))
            if (hv(19) or 0) != 0: x.append('Pitch%+d' % hv(19))
            if hv(59) not in (None, 0, 0.0): x.append('slide')
            r['hx'] = ' '.join(x)
        else:
            r['harm'] = '(no Harmony state: instrument snapshot)'; r['hx'] = ''
        r['lfo'] = ''.join(LFOM.get(g(k), '∅') for k in (2118, 2512, 2690))
        used = []
        for rc, (gain, dest) in ROUTES.items():
            src = g(rc); gv = g(gain)
            if isinstance(src, str) and src in NEW_SOURCES and gv not in (None, 0, 0.0):
                used.append('%s>%s' % (src, dest))
        if g(2717) not in (None, 0, 0.0) and isinstance(g(2718), str): used.append('Trem A from %s' % g(2718))
        extra = []
        if (g(1354) or 0) != 0: extra.append('FMlfo')
        if (g(2021) or 0) != 0: extra.append('Fenv%g' % g(2021))
        if (g(2011) or 0) > 0: extra.append('sub%.2f' % g(2011))
        if g(2659) == 1: extra.append('SinSh')
        if (g(2012) or 0) > 0: extra.append('pdet%.2f' % g(2012))
        if any((g(k) or 0) != 0 for k in (1987, 2431, 2433)): extra.append('GPmod')
        if (g(2565) or 0) or (g(2624) or 0): extra.append('offs%d/%d' % (g(2565) or 0, g(2624) or 0))
        if (g(1985) or 0) > 0: extra.append('ring')
        if g(2092) not in (None, 1) or g(2101) not in (None, 1): extra.append('ftype%s/%s' % (g(2092), g(2101)))
        r['mods'] = ' '.join(used + extra)
        fx = []
        if inst.get('Compressor'): fx.append('comp%s' % inst['Compressor'].get('41'))
        if inst.get('delay2'): fx.append('dly%.1f' % (inst['delay2'].get('3') or 0))
        if inst.get('reverb (Metaverb)'): fx.append('rev%.2f' % (inst['reverb (Metaverb)'].get('28') or 0))
        if (inst.get('Tube 3X') or {}).get('10') == 1: fx.append('tube')
        if (inst.get('SineShaper') or {}).get('13') == 1: fx.append('sinesh')
        if (inst.get('Brick 0-51') or {}).get('12') == 1: fx.append('brick')
        if (inst.get('3-Band EQ') or {}).get('46') == 1: fx.append('eq')
        r['fx'] = ' '.join(fx)
        rows.append(r)
    json.dump(rows, open(os.path.join(HERE, 'features25.json'), 'w'), indent=1)
    print('| # | preset | src | comb | map | Harmony | Harmony extras | LFO modes | post-10 modulation / blocks | fx |')
    print('|---|---|---|---|---|---|---|---|---|---|')
    for r in rows:
        print('| %s %s | %s | %s | %s | %s | %s | %s | %s | %s | %s |' % (r['bank'].replace('OCTOBER 2020', 'Oct'), r['slot'] + 1, r['name'], r['src'],
                                                                 r['comb'], r['map'], r['harm'], r['hx'], r['lfo'], r['mods'], r['fx']))


if __name__ == '__main__':
    main()
