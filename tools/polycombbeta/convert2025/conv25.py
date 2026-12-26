"""POLYCOMB_2025 (newlfo6 / Morph2 structure) -> polycombBetaBox, one preset: the sound, the pitch map (single law,
Pitch_Map_Version 2), the Harmony steps, the LFOs as the shared modulation (LFO_Version 2) and the effects.

    convert(p) -> dict(controls={key: value} (bank.write_bank's), mod={LFO / modulation keys}, notes=[...], gaps=[...])

The user's rules (2026-12-26): not an exact recreation. The 2025 effect instruments go onto the Box's own stages, the
Harmony instrument onto the Box's Harmony steps, the pitch onto the existing map tools (no "deterministic" warp, no
Post Q, no Poly8 as such): the 2025 law's notes at rest are baked into the map (Custom steps / offsets), what moves is
mapped onto the nearest Box feature, and pitch25.py / study.py measure what is left.
Every law below names its source; "approx." marks a mapping chosen by ear / by analogy, not measured.
"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
PB = os.path.dirname(HERE)
for p in (PB, os.path.join(PB, 'convert'), os.path.join(PB, 'pitchdesign')):
    if p not in sys.path: sys.path.insert(0, p)
import bank, lfobanks                         # noqa: E402
import pitch25                                # noqa: E402
from conv_audio import comb2_gain             # noqa: E402  (PolyComb 10's Comb2 Feed law: the same Comb2 core)
import conv_fx17                              # noqa: E402  (the 1.7 Compressor law: the same Compressor cell)

NV = 24
TI = lfobanks.TI
UP, AROUND, DOWN = lfobanks.UP, lfobanks.AROUND, lfobanks.DOWN


def seconds(knob):
    """the ensemble's ADSR / time knobs (0..80): 1 ms x 10^(x / 20)"""
    return round(0.001 * 10 ** (knob / 20.0), 6)


def clip(x, lo, hi): return max(lo, min(hi, x))
def f32(x): return lfobanks.f32(x)


# ── modulation sources: the 2025 Sends -> the Box's LFO slots ───────────────────────────────────────────────────────
POLY = {  # per POLY LFO: Inv, %, Sym, Rndm, Len, Scale, off, BPM*, BPM/, sync, ease, ph+, skew, round, pwm, mode, pow, VibA
    'PolyLFO1': dict(inv=1835, wrap=1836, sym=1837, rndm=1838, len=1840, scale=1843, off=1844, mul=1846, div=1847, sync=1849,
                     ease=1853, ph=2036, skew=2113, round=2115, pwm=2116, mode=2118, pow=2570, vib=2426),
    'PolyLFO2': dict(inv=2490, wrap=2491, sym=2492, rndm=2493, len=2495, scale=2498, off=2499, mul=2500, div=2501, sync=2502,
                     ease=2503, ph=2507, skew=2509, round=2510, pwm=2511, mode=2512, pow=2571, vib=2513),
    'PolyLFO3': dict(inv=2669, wrap=2670, sym=2671, rndm=2672, len=2674, scale=2676, off=2677, mul=2678, div=2679, sync=2680,
                     ease=2681, ph=2685, skew=2687, round=2688, pwm=2689, mode=2690, pow=2693, vib=2691)}
MONO = {  # per mono LFO: pow (its Width), wave, gate, Q, Easing, BPM*, BPM/, VibA
    'LFO1': dict(pow=2453, wave=2454, gate=2456, q=2458, ease=2459, mul=2461, div=2462, vib=2541, k=1),
    'LFO2': dict(pow=2577, wave=2578, gate=2579, q=2581, ease=2582, mul=2583, div=2584, vib=2585, k=2),
    'LFO3': dict(pow=2587, wave=2588, gate=2589, q=2591, ease=2592, mul=2593, div=2594, vib=2595, k=3)}
# Receive sid -> (gain sid, Box target, polarity, scale of the gain) ; "Tremolo" is a source too (a sine LFO, below)
ROUTES = {987: (986, 'Pre Cut', UP), 1346: (1345, 'Pre Cut', UP), 158: (58, 'Post Cut', UP), 1344: (1343, 'Post Cut', UP),
          1355: (1354, 'FM Depth', UP), 2434: (2435, 'Osc Level', DOWN), 2436: (2437, 'Osc Level', DOWN),
          134: (55, 'Osc Pitch', UP), 1738: (1736, 'Comb Pitch', UP), 1979: (1985, 'Ring Mod', UP),
          2441: (2442, 'Comb Mix', DOWN), 1998: (1999, 'Amp', DOWN), 1986: (1987, 'Vib A', UP),
          2430: (2431, 'Transpose', UP), 2432: (2433, 'Pitch', UP), 2739: (2740, 'Sub Level', UP)}


def poly_beats(s, c):
    d = max(1.0, round(s.get(c['div'], 1) or 1)); m = max(1.0, float(int((s.get(c['mul'], 1) or 1) + 1e-6)))
    return d / m


def exp_of_pow(pw):
    """the 2025 pow macro (x (d + 1) / (d |x| + 1), d = 2p / (1 - p), p = 0.999 pow) as the Box's x ^ Exp with the same
    value at x = 0.5 (approx.)"""
    p = pw * 0.999
    d = 2 * p / (1 - p)
    y = 0.5 * (d + 1) / (0.5 * d + 1)
    return clip(math.log(max(y, 1e-6)) / math.log(0.5), 0.01, 100.0)


def spread(length):
    """PolyComb 10's "Length" law (-1..1 -> cycles of phase across the voices): the same len ctrl macro"""
    return round(length + 1.0, 6) if length <= 0 else float(int(1.0 + 15.0 * length + 0.5))


def poly_lfo(s, name, nv, gaps):
    c = POLY[name]
    g = lambda k, d=0.0: (s.get(c[k], d) if s.get(c[k], d) is not None else d)
    st = lfobanks.base_settings()
    mode = int(g('mode', 1))
    if mode == 1:      # deterministic: skew / round / pwm = ModLfoX's skew (mirrored) / round (half) / width (narrowing)
        pwm = float(g('pwm', 0))
        st.update({'Model': 1, 'Round': [f32(clip(float(g('round', 1)) / 2.0, 0, 1))], 'Skew': [f32(-float(g('skew', 0)))],
                   'Width': [f32(0.5 - pwm if pwm > 0 else 0.5)]})
        if pwm < 0: gaps.append('%s: pwm %.3g (a window that keeps the wave off its ends) has no counterpart: full width' % (name, pwm))
    elif mode == 2:
        st.update({'Model': 3, 'Round': [0.5], 'Skew': [0.0], 'Width': [0.5]})
    else:              # brownian / monobrownian: the Box's Brown; mono: one random series for every voice
        st.update({'Model': 4, 'Round': [0.5], 'Skew': [0.0], 'Width': [0.5]})
        if mode == 4: st['Random Same'] = True
        gaps.append('%s: %s walk drawn from the Box\'s hash, not Reaktor\'s seeds' % (name, 'brownian' if mode == 3 else 'monobrownian'))
    st['Beats'] = [f32(poly_beats(s, c))]
    pw = g('pow', {'n': 0.5}); pw = 2 * (pw.get('n', 0.5) if isinstance(pw, dict) else 0.5) - 1
    st['Exp'] = f32(exp_of_pow(pw))
    st['Out Scale'] = f32(float(g('scale', 1))); st['Out Offset'] = f32(float(g('off', 0)))
    st['Smooth'] = f32(min(4.0, float(g('ease', 0.0001)) / 1000.0))
    st['Trigger Mode'] = 3 if g('sync', -1) == 1 else 0
    if float(g('vib', 0)) > 0: gaps.append('%s: rate vibrato VibA %.3g not kept' % (name, float(g('vib', 0))))
    # the voices' phases: PolyComb 10's v-1 macro (voices counted from 0: "v-1"), Sym folds (0: off), % wraps, Inv
    W = spread(float(g('len', 0.0079)))
    sym = float(g('sym', 0)); sym = 80.0 if sym < 0.5 else sym
    wrap = int(round(max(1.0, float(g('wrap', 80)))))
    inv = float(g('inv', 1)) > 0.5
    first = 0
    folds = W > 0 and sym < nv - 1 + first
    phase = float(g('ph', 0))
    if folds:
        Wl = W - nv * math.floor(W / nv) if W > 24 else W
        st.update({'Fold': int(round(sym)), 'Offset': float(first), 'Invert': 1.0 if inv else 0.0, 'Modulo': wrap if wrap < nv else 24, 'Spread': f32(Wl)})
    else:
        jj = 0; Wl = W
        while Wl > 24: Wl -= nv; jj += 1
        st.update({'Invert': 0.0 if inv else 1.0, 'Modulo': wrap if wrap < nv else 24, 'Spread': f32(Wl)})
        phase += (first - 0.5) * Wl / nv + jj * 0.5
    st['Phase'] = f32(phase - math.floor(phase))
    st['Jitter'] = f32(min(1.0, float(g('rndm', 0)) * W / nv))
    return st


def mono_lfo(s, name, gaps):
    c = MONO[name]
    g = lambda k, d=0.0: (s.get(c[k], d) if s.get(c[k], d) is not None else d)
    wave = lfobanks_wave(int(g('wave', 5)))
    d = max(1.0, round(float(g('div', 1)))); m = max(1.0, float(int(float(g('mul', 1)) + 1e-6)))
    P = {'mono%dwave' % c['k']: wave, 'mono%dbeats' % c['k']: d / m, 'mono%dwidth' % c['k']: float(g('pow', 0)),
         'mono%dsteps' % c['k']: float(g('q', 0)), 'mono%dease' % c['k']: float(g('ease', 0)), 'mono%dgate' % c['k']: 1.0 if g('gate', 0) else 0.0}
    st = lfobanks.mono_settings(P, c['k'])
    if c['k'] == 3 and st.get('Sequence') in (1, 2, 3) and st['Model'] == 3: st['Sequence'] = 0   # (MONO Random sequences: LFO 1 / 2 only)
    if float(g('vib', 0)) > 0: gaps.append('%s: rate vibrato VibA %.3g not kept' % (name, float(g('vib', 0))))
    return st


def lfobanks_wave(entry):
    return {1: 0, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5, 10: 6, 11: 6}.get(entry, 4)


def tremolo_lfo(F):
    st = lfobanks.base_settings()
    st.update({'Model': 1, 'Round': [0.5], 'Skew': [0.0], 'Width': [0.5], 'Sync': False, 'Hz': [f32(max(F, 0.01))],
               'Beats': [1.0], 'Trigger Mode': 3, 'One Value': True, 'Phase': 0.75})
    return st


# ── filters ─────────────────────────────────────────────────────────────────────────────────────────────────────────
def filter_type(kind, slope):
    """2025 filter (LP / BP / HP / N x 6 / 12 / 24 dB) -> the Box's PolycombBox filters (approx.: the 2025 core is not
    PolycombBox's; same family and slope)"""
    if kind == 1: return {1: 7, 2: 11, 3: 12}.get(slope, 11)        # Box LP / LP12 / LP24
    if kind == 3: return {1: 8, 2: 13, 3: 14}.get(slope, 13)        # Box HP / HP12 / HP24
    if kind == 2: return {1: 9, 2: 15, 3: 16}.get(slope, 15)        # Box BP / BP2 / BP4
    return 10                                                        # Box Notch


def convert(p):
    s = p['insts']['Synth']
    g = lambda k, d=0.0: (s.get(k, d) if s.get(k) is not None else d)
    F = lambda k, d=0.0: float(g(k, d))
    notes, gaps = [], []
    nv = max(1, min(24, int(math.floor(24 * F(2597, 1) + 0.5))))
    c = {}
    # ── source ──
    shape = int(g(11, 1))
    if shape == 13: c['oscwave'] = 0; notes.append('BLsaw (band-limited saw) -> the Box\'s Saw')
    elif shape == 12: c['oscwave'] = 0; c['osclevel'] = 0.0
    elif 1 <= shape <= 8: c['oscwave'] = shape - 1   # (PolyComb 10's ids: 7 plays the Geiger, 8 the Impulse: conv_audio)
    elif shape == 14: c['oscwave'] = 0; gaps.append('oscillator "Morph" (PolyComb_Morph2\'s own shape, entry 14; its morph controls are not in the 2025 file) -> Saw')
    else: c['oscwave'] = 0; gaps.append('oscillator shape %d has no counterpart (Saw)' % shape)
    c['osclevel'] = c.get('osclevel', clip(F(2566, 1), 0, 4))
    c['oscpw'] = clip(F(348), -1, 1)
    c['osckey'] = clip(F(1353), 0, 1)   # (the Oscillator Bank's "Damp": level 1 - Damp x pitch / 127 = the Box's Osc Key)
    c['fmratio'] = clip(F(344, -12), -72, 72)
    c['fmamp'] = clip(F(347), 0, 5000)
    # ── pre filter ──
    c['pretype'] = filter_type(int(g(2092, 1)), int(g(2094, 2)) if int(g(2092, 1)) == 1 else int(g(2095, 2)))
    c['precut'] = clip(F(8, 107), 0, 135)
    c['preres'] = clip(F(9), 0, 0.98)
    # ── post filter ──
    c['posttype'] = filter_type(int(g(2101, 1)), int(g(2102, 2)) if int(g(2101, 1)) == 1 else int(g(2103, 2)))
    c['cut'] = round(clip((F(21, 120) - 20.0) / 100.0, 0, 1), 6)
    c['postres'] = clip(F(12), 0, 1)
    c['postenv'] = clip(F(2021), -100, 100)
    c['postenva'] = clip(seconds(F(2017)), 0.001, 10); c['postenvd'] = clip(seconds(F(2018, 60)), 0.001, 10)
    c['postenvs'] = clip(F(2019), 0, 1); c['postenvr'] = clip(seconds(F(2020, 59)), 0.001, 10)
    c['postrnd'] = 0
    # ── tremolos (PolyTremolo = PolyComb 10's Post-trem; no pre tremolo in 2025) ──
    c['pretrem'] = 0.0
    c['posttrem'] = clip(F(901), 0, 1); c['posttremrate'] = clip(F(902), 0, 20)
    if F(1701) > 0: notes.append('PolyTremolo rnd %.3g: the ensemble law\'s own random rate (not set apart)' % F(1701))
    # ── ring mod ──
    c['ringamt'] = clip(F(1978), 0, 1); c['ringratio'] = clip(F(1977, 1), 0, 32); c['ringshape'] = clip(F(1976), -1, 1)
    c['ringdet'] = clip(F(1981), 0, 1)
    # ── resonators ──
    ctype = int(g(2540, 1)); on = int(g(2410, 1)) == 1
    feed = F(2539, 0.83)
    c['combtype'] = {1: 0, 2: 2, 3: 1}[ctype]
    c['combgain'] = comb2_gain(feed)
    c['combfb'] = clip(feed, -1, 1.2)
    c['combmix'] = clip(F(2409), 0, 1) if on else 0.0
    c['mixlaw'] = 1
    c['combkey'] = 0.0            # (PolyComb 10's "Damp2" is gone in 2025)
    # the comb's loop low-pass: 2025's Comb2 has its damping input fixed at 96 (study2025 section 1); the Box's Comb2
    # loop low-pass is 0.8 x pitch + 36 + 60 (127 - Color) / 127: Color chosen so it is 96 at the voices' median pitch
    try:
        rn = sorted(pitch25.notes(p, 0, 60.0)['reso'])
        med = rn[len(rn) // 2]
    except Exception:
        med = 60.0
    if ctype == 1: c['color'] = round(clip(127.0 - 127.0 * (96.0 - 36.0 - 0.8 * med) / 60.0, 0, 127), 3)
    else: c['color'] = 31.0       # (Color comb: its loop low-pass at note 127 - Color = 96; Simplecomb's own damping unknown)
    if ctype == 1: notes.append('Comb2 loop low-pass: Color %.1f puts it at note 96 for the median resonator pitch %.1f (2025: 96 for every voice; approx.)' % (c['color'], med))
    if ctype == 2: notes.append('comb "complex" (feedback-delay loop) -> Loop 1.7 (approx.)')
    if ctype == 3: notes.append('comb "simple" (Simplecomb) -> Color (approx.)')
    if not on: notes.append('resonators off: Comb Mix 0')
    # ── shaper: the Synth's Sine Shaper (after the comb) or the effect SineShaper -> the Box's Sine shaper (the Fold) ──
    fx = p['insts']
    ss_on = int(g(2659, 2)) == 1 and F(2657) < -1e-3
    fxs = fx.get('SineShaper') or {}
    fxs_on = fxs.get(13) == 1
    level_db = 0.0
    if ss_on or fxs_on:
        c['shaper'] = 1
        drives = []
        if ss_on:
            drives.append(2 * math.pi * 10 ** (F(2657) / 20.0)); level_db += F(2655)
            if abs(F(2658)) > 0.01: gaps.append('Sine Shaper drive modulation (Mult %.3g by %s) not kept' % (F(2658), g(2656, 'PolyLFO2')))
        if fxs_on:
            drives.append(2 * math.pi * 10 ** (float(fxs.get(19, -6.75)) / 20.0)); level_db += float(fxs.get(20, 0))
        c['drive'] = round(clip(max(drives), 0.0, 30.0), 4)
        c['shapermix'] = 1.0
        notes.append('sine shaper%s -> Shaper "Sine shaper", Drive %.3g (2 pi x the input gain; folds each voice, not the mix: approx.)'
                     % (' (Synth + effect: the stronger drive)' if ss_on and fxs_on else ' (Synth)' if ss_on else ' (effect)', c['drive']))
    else:
        c['shaper'] = 2           # (2025 has no saturator at the end of the voice: Off)
    # ── sub oscillator: root + note + 12 x "8" (+ fine), its level x the voices' peak (the Box's law is the same) ──
    sub = F(2011)
    if sub > 0:
        H = p['H']; root = H['slots'][0]['root'] if H else 0.0
        T_beta = F(1310) + (H['x']['pitch'] if H else 0.0)      # (the Box's \gp holds Transpose)
        total = root + F(2009) + 12 * F(2008, 2) + F(2706) - 12 - T_beta
        oc = clip(math.floor(total / 12.0), 0, 4)
        c['suboct'] = oc; c['subsemi'] = clip(total - 12 * oc, 0, 12)
        c['sublevel'] = clip(sub, 0, 4); c['subrelease'] = clip(seconds(F(2010)), 0.001, 10)
        if F(2627) > 0: gaps.append('subOSC tremolo (A %.2g at %.3g Hz) not kept' % (F(2627), F(2628)))
        if F(2711) != 0: notes.append('subOSC sine shaper (dist %.3g dB) not kept' % F(2711))
    # ── voices, panning, amp ──
    c['voices'] = nv
    c['stereo'] = clip(F(2741, 1), 0, 1)
    c['attack'] = clip(seconds(F(226)), 0.001, 10); c['decay'] = clip(seconds(F(227)), 0.001, 10)
    c['sustain'] = clip(F(228, 1), 0, 1); c['release'] = clip(seconds(F(229, 64)), 0.001, 20)
    c['level'] = clip(F(240, 1), 0, 4)
    # ── global pitch: Pitch (+ Harmony Pitch) -> Transpose; VibA / Vibf; polydetune -> Detune ──
    H = p['H']
    c['transpose'] = clip(F(1310) + (H['x']['pitch'] + H['x']['fine'] if H else 0.0), -48, 48)
    c['viba'] = clip(F(1311), 0, 1)
    c['vibf'] = round(clip((F(1702, 0.0625) - 0.0625) / 15.9375, 0, 1), 6)
    c['fine'] = round(clip((F(1315) + 1) / 2, 0, 1), 6)
    c['bend'] = round(clip(0.5 + F(2650) / 24.0, 0, 1), 6)
    c['detune'] = clip(F(2012), 0, 1)
    if F(1703) > 0: notes.append('Global vibrato rndm %.2g (random rate) not set apart' % F(1703))
    # per set: Pitch (-36..36) + 12 x "8" -> Pitch + Octave, fine, det, vibrato
    for pre, (pitch, o8, fine, det, viba, vibf) in (('osc', (128, 1342, 637, 1333, 1828, 1829)), ('comb', (1737, 1780, 1746, 1775, 1825, 1826))):
        tot = F(pitch) + 12 * F(o8)
        oc = round(tot / 12.0); rest = tot - 12 * oc
        if abs(rest) > 12: oc += int(rest / 12); rest = tot - 12 * oc
        c[pre + 'oct8'] = clip(oc, -8, 8); c[pre + 'pitch'] = clip(rest, -12, 12); c[pre + 'fine'] = clip(F(fine), -1, 1)
        c[pre + 'det'] = clip(F(det), 0, 1)
        c[pre + 'vib'] = clip(F(viba), 0, 2); c[pre + 'vibrate'] = clip(F(vibf), 0, 20)
    # ── delta: the node's source on two of the LFOs (PolyLFO1 / PolyLFO2) ──
    c['deltalfo1'] = clip(F(2536, 1), 0, 1); c['deltalfo2'] = clip(F(2535, 1), 0, 1)
    c['deltatime'] = clip(F(2530, 20) / 1000.0, 0, 1); c['deltagain'] = clip(F(2531, 0.94), 0, 10)
    c['deltapow'] = 1.0; c['deltalp'] = 0.0
    # ── modulation (before the controls: a Tremolo route can lift Sub Level) ──
    mod, mnotes, mgaps = modulation(p, c, nv)
    controls = {bank.key_of(k): v for k, v in c.items()}
    # ── effects ──
    fxc, fx_db = effects(p, notes, gaps)
    controls.update(fxc)
    level_db += fx_db
    top = clip(F(2653, 0.43), 0.0, 1.0) * float((fx.get('Vol') or {}).get(38, 1.0) or 1.0)
    out_db = 20 * math.log10(max(top, 1e-4)) + level_db
    controls[bank.key_of('outgain')] = round(clip(out_db, -60, 48), 3)
    # ── pitch map + Harmony steps ──
    pm, pnotes, pgaps = pitch_map(p, nv)
    controls.update(pm); notes += pnotes; gaps += pgaps
    notes += mnotes; gaps += mgaps
    return dict(controls=controls, mod=mod, notes=notes, gaps=gaps, nv=nv)


# ── the effect instruments -> the Box's stages ──────────────────────────────────────────────────────────────────────
def effects(p, notes, gaps):
    fx = p['insts']
    out = {}
    db = 0.0
    comp = fx.get('Compressor') or {}
    if comp.get(41) == 1:
        # the 1.7 Compressor cell (the same Core cell, study2025 section 2): conv_fx17's law, its controls by 1.7 module id
        v = {31683: 1, 31649: comp.get(5, -38), 31651: comp.get(7, 0.375), 31662: comp.get(10, 31), 31652: comp.get(8, 0),
             31648: comp.get(4, -5), 31650: comp.get(6, 42)}
        conv_fx17.compressor(lambda k, d=None: v.get(k, d), out, notes)
        notes.append('Compressor -> Comp (the 1.7 cell\'s law, conv_fx17; on = its switch at 1: inferred)')
    brick = fx.get('Brick 0-51') or {}
    if brick.get(12) == 1:
        gdb = float(brick.get(10, 0))
        if out.get('Comp_On'):
            gaps.append('Brick limiter (%+.1f dB in) dropped: the Box has one compressor stage, used by the Compressor' % gdb)
        else:
            out.update({'Comp_On': True, 'Comp_Threshold': clip(-gdb, -60, 0), 'Comp_Ratio': 20.0, 'Comp_Knee': 0.0,
                        'Comp_Attack': 0.1, 'Comp_Release': 50.0, 'Comp_Makeup': clip(gdb if gdb > 0 else 0.0, -24, 24),
                        'Comp_Auto_Makeup': False, 'Comp_RMS': 0.0, 'Comp_Mix': 1.0})
            if gdb < 0: db += gdb
            notes.append('Brick 0-51 limiter (%+.1f dB) -> Comp as a limiter (ratio 20, knee 0)' % gdb)
    eq = fx.get('3-Band EQ') or {}
    if eq.get(46) == 1:
        n = lambda k, d=0.5: (eq.get(k) or {}).get('n', d) if isinstance(eq.get(k), dict) else d
        hz = lambda x: round(20.0 * 1000.0 ** x, 1)
        out.update({'EQ_On': True, 'EQ_Low': round((n(38) - 0.5) * 36, 2), 'EQ_Low_Freq': hz(n(39, 0.2)),
                    'EQ_Mid': round((n(40) - 0.5) * 36, 2), 'EQ_Mid_Freq': hz(n(41, 0.55)), 'EQ_Mid_Q': round(clip(0.1 * 100 ** n(42, 0.5), 0.1, 20), 3),
                    'EQ_High': round((n(43) - 0.5) * 36, 2), 'EQ_High_Freq': hz(n(44, 0.8))})
        notes.append('3-Band EQ -> EQ low shelf / mid peak / high shelf (the faders\' ranges are not in the file: +-18 dB, 20 Hz .. 20 kHz taken; approx.)')
    dl = fx.get('delay2') or {}
    if dl.get(9) == 1 and float(dl.get(3, 0) or 0) > 0:
        dw = float(dl.get(3)); beats = max(1.0, float(dl.get(8, 1))) / max(1.0, float(dl.get(7, 1)))
        mode = int(dl.get(4, 1))
        out.update({'Echo_On': True, 'Echo_Model': 0, 'Echo_Sync': True, 'Echo_Beats': round(clip(beats, 0.0625, 4.0), 4),
                    'Echo_Feed': clip(float(dl.get(2, 0.4)), 0, 0.98), 'Echo_Mix': round(dw / (1 + dw), 4),
                    'Echo_Cutoff': clip(float(dl.get(5, 72)), 12, 130), 'Echo_Resonance': clip(float(dl.get(6, 0.4)), 0, 0.9),
                    'Echo_Filter': {1: 1, 2: 2, 3: 0, 4: 2, 5: 2, 6: 0, 7: 3}.get(mode, 0), 'Echo_Ping-pong': 0.0})
        db += 20 * math.log10(1 + dw)
        notes.append('delay2 -> Echo (MixerPro): %.3g beats (BPM/ / BPM*, Tempo Info taken as beats per second), its filter, '
                     'feed; dry + %.2g x wet as Mix %.2g + %.1f dB' % (beats, dw, dw / (1 + dw), 20 * math.log10(1 + dw)))
        if beats > 4: gaps.append('delay2: %.3g beats is beyond the Echo\'s 4 s / 4 beats: 4 beats' % beats)
    rv = fx.get('reverb (Metaverb)') or {}
    if rv.get(30) == 1 and float(rv.get(28, 0) or 0) > 0:
        size = float(rv.get(29, 0.775)); hic = float(rv.get(27, 0.91)); loc = float(rv.get(26, 0.185))
        out.update({'Reverb_On': True, 'Reverb_Mix': round(clip(float(rv.get(28)), 0, 1), 4), 'Reverb_Size': round(10 + 50 * size, 2),
                    'Reverb_Decay': round(0.5 + 8.0 * size * size, 3), 'Reverb_Lowpass': round(200.0 * 100.0 ** hic, 1),
                    'Reverb_Lo_Damp': round(24.0 * loc, 2)})
        notes.append('Metaverb -> Reverb (SpaceMaster): Mix as is, Size 0..1 -> Size 10..60 and Decay 0.5..8.5 s, Hi Cut -> Lowpass '
                     '200 Hz .. 20 kHz, Lo Cut -> Lo Damp 0..24 dB (approx.)')
    tube = fx.get('Tube 3X') or {}
    if tube.get(10) == 1: gaps.append('Tube 3X on: no tube stage in the Box')
    return out, db


# ── the pitch map ───────────────────────────────────────────────────────────────────────────────────────────────────
def bits(notes):
    m = 0
    for n in notes: m |= 1 << int(round(n))
    return m


def set_defaults(pre):
    """a set of the single law with nothing drawn, nothing on the clock (the 2025 index draws nothing)"""
    d = {'Notes': 0, 'Scale': 63, 'Shift': 0.0, 'Inversion': 0.0, 'Octave': 0.0, 'Root': 0.0, 'Shape': 3, 'Step': 1.0, 'Waves': 1.0,
         'Reverse': False, 'Group': 0.0, 'Lowest': 0.0, 'Round': 0.0, 'Whole_Keys': False, 'Key_Follow': 1.0, 'Random': 0.0,
         'Random_Clock': False, 'Oct_Random': 0.0, 'Oct_Start': 0.0, 'Oct_Clock': False, 'Oct_Each': False, 'On_Note': False,
         'Key_Random': 0.0, 'Key_Clock': False, 'Glide': 0.0001, 'Detune_Clock': False, 'Detune_Wide': 0.0, 'Follows': False,
         'Oct_Chance': 1.0, 'Oct_Dir': 0, 'Voice_Glide': 0.0, 'Vib_Random': 0.0}
    if pre == 'Comb_Map_': d.update({'Key_Start': 0.0, 'Tr_Semitones': False})
    else: d.update({'Tr_Random': 0.0, 'Tr_Q': 0.0, 'Tr_Clock': False, 'Tr_Dir': 0})
    return {pre + k: v for k, v in d.items()}


def pitch_map(p, nv):
    """the 2025 law at rest baked into the map: each voice's Pitch Index (+ Global Inv + offs) as a Custom step (Step 1);
    scale steps over the Harmony's chord / scale (or the harmonic series), Root / Octave from the slot, step 1 = slot 1,
    steps 2 .. Len = slots 2 .. Len. What the Box cannot hold (see gaps) is measured in study.py."""
    s = p['insts']['Synth']; H = p['H']
    g = lambda k, d=0.0: float(s.get(k, d) if s.get(k) is not None else d)
    notes, gaps = [], []
    out = {}
    names = {}
    x = H['x']; sl = H['slots']; L = H['L']
    S0 = pitch25.size_of(H, 0)
    for pre, which in (('Osc_Map_', 'osc'), ('Comb_Map_', 'reso')):
        m = set_defaults(pre)
        c = pitch25.IDX[which]
        idx = pitch25.index(s, which, nv)
        inv = g(1313) + g(c['offs'])
        custom = [0.0] * NV; offsets = [0.0] * NV
        slot = sl[0]
        if s.get(c['hp'], 2) == 1:                         # H: the harmonic series of the Harmony root
            m[pre + 'Notes'] = 1
            for v in range(NV): custom[v] = idx[v] + inv + 1
            m[pre + 'Shift'] = slot['root'] - 60.0
            notes.append('%s: H law (harmonic series of the Harmony root) -> Harmonic series over 60 + Shift' % which)
        elif s.get(c['chpoly']) == 'root':
            m[pre + 'Scale'] = 62; m[pre + 'User'] = 1      # every chord tone = the root: one note, the index / size as octaves
            for v in range(NV): custom[v] = math.floor((idx[v] + inv) / S0)
            m[pre + 'Root'] = slot['root']; m[pre + 'Octave'] = 0.0      # (the root Send: Root + trans, without the slot's octave)
            names[pre] = 'Root only'
            notes.append('%s: its "chpoly" Receive reads the root: every voice an octave of the root (User {0}, octaves baked)' % which)
        elif slot['mode'] == 'Overtones':
            m[pre + 'Notes'] = 1
            S = slot['size']
            for v in range(NV):
                # the P law over the Harmony voices: 12 floor(i / S) + overtone of voice floor(i mod S) + 1 (a whole harmonic)
                i = idx[v] + inv; o = math.floor(i / S); j = math.floor(i - S * o)
                hidx = j + slot['inv'] + x['key']
                n = {'Even': 2 * hidx + 2, 'Odd': 2 * hidx + 1, 'All': hidx + 1}[slot['kind']]
                custom[v] = n
                offsets[v] = 12.0 * o
                if slot['q']:
                    mm = 1 + 12 * math.log2(max(n, 1e-9)); offsets[v] += pitch25.qround(mm) - mm
            m[pre + 'Shift'] = 1.0 + slot['root'] - 60.0     # (the series as wired: + 1 semitone)
            m[pre + 'Octave'] = slot['oct']
            if any(i + inv >= slot['size'] for i in idx[:nv]): notes.append('%s: index beyond the %d overtones: wrapped by octaves as 2025 does (offsets)' % (which, slot['size']))
            notes.append('%s: Overtones %s -> Harmonic series, n per voice as Custom steps%s' % (which, slot['kind'], ', Q as offsets' if slot['q'] else ''))
        else:
            m[pre + 'Bank'] = bits(slot['notes']); names[pre] = '2025 %s' % slot['name']
            for v in range(NV): custom[v] = idx[v]
            m[pre + 'Shift'] = inv + x['key']
            m[pre + 'Inversion'] = clip(slot['inv'], -12, 12)
            m[pre + 'Root'] = slot['root']; m[pre + 'Octave'] = slot['oct']
        # Poly8 -> random octave (Chance, Direction, range), redrawn on the clock; without a clock: drawn once (baked)
        if x['poly8'] > 0:
            if x['poly8_clock']:
                m.update({pre + 'Oct_Random': clip(x['poly8_range'], 0, 4), pre + 'Oct_Chance': clip(x['poly8'], 0, 1),
                          pre + 'Oct_Dir': 0 if x['poly8_abs'] else 2, pre + 'Oct_Clock': True, pre + 'Oct_Each': True, pre + 'Oct_Start': 0.0})
            else:
                p8 = pitch25.poly8_fixed(H)
                for v in range(NV):
                    if s.get(c['hp'], 2) == 1 or slot['mode'] == 'Overtones' or s.get(c['chpoly']) == 'root': continue
                    i = idx[v] + inv; o = math.floor(i / S0)
                    offsets[v] += p8[int(math.floor(i - S0 * o))]
        # Post Q at the held note C3 (as offsets per voice: the chord tone it plays, quantized to the scale's keys)
        if x['post_q'] and slot['mode'] in ('Chords', 'Scales', 'User') and s.get(c['chpoly']) != 'root':
            trans = x['pitch'] + x['fine']
            for v in range(NV):
                i = idx[v] + inv; o = math.floor(i / S0)
                a = pitch25.harmony_voice(H, 0, int(math.floor(i - S0 * o)) + 1, trans)
                k = int(pitch25.qround(a)) % 12
                offsets[v] += pitch25.FIT_JAPAN[k] - k
        m[pre + 'Glide'] = clip(max(x['smooth'], x['tr_smooth']) / 1000.0, 0.0001, 8.0)
        # 2025 lets a voice go as low as its law takes it (DESFASES-NOTCH: sub-audio saws): the older laws' floors
        m[pre + 'Lowest'] = -140.0 if pre == 'Osc_Map_' else -37.0
        if not x['midi_trans']:
            if m[pre + 'Notes'] == 0: m[pre + 'Key_Follow'] = 0.0   # (the played note cancelled after the scale: 2025 does not transpose)
            else: gaps.append('%s: 2025 does not transpose by the played note (MIDI trans off); the harmonic series still does' % which)
        out.update(m)
        out[pre + 'Custom'] = [float(round(v)) if abs(v - round(v)) < 1e-6 else round(float(v), 6) for v in custom]   # (no 6.9999999: the table index truncates)
        out[pre + 'Offsets'] = [round(float(v), 6) for v in offsets]
        out[pre + 'Follows'] = L > 1
    # Harmony steps (slots 2 .. Len), the clock
    out['Pitch_Steps'] = L
    out['Pitch_Step_Beats'] = clip(H['beats'], 0.04, 64); out['Pitch_Redraw_Beats'] = clip(H['beats'], 0.04, 64)
    for k in range(2, 9):
        pre = 'Pitch_Step_%d_' % k
        if k <= L:
            sk = sl[k - 1]
            if sk['mode'] not in ('Chords', 'Scales', 'User'):
                gaps.append('step %d: %s slot as a step table not kept (step 1\'s table)' % (k, sk['mode'])); sk = sl[0]
            root = sk['root'] + 12 * (sk['oct'] - sl[0]['oct'])
            inv_k = sk['inv']
            if abs(root) > 12:
                n = len(sk['notes']); octs = int(root / 12); root -= 12 * octs; inv_k += n * octs
            out.update({pre + 'Scale': 63, pre + 'Bank': bits(sk['notes']), pre + 'Root': clip(root, -12, 12),
                        pre + 'Inversion': clip(inv_k, -12, 12), pre + 'Osc_Root': 0.0, pre + 'User': 1})
            names[pre] = '2025 %s' % sk['name']
        else:
            out.update({pre + 'Scale': 0, pre + 'Bank': 0, pre + 'Root': 0.0, pre + 'Inversion': 0.0, pre + 'Osc_Root': 0.0, pre + 'User': 1})
    if L > 1: notes.append('Harmony: %d slots -> %d Harmony steps every %g beats (both maps follow; the Box\'s clock starts with the synth, 2025\'s follows the song position)' % (L, L, H['beats']))
    # random transpose (Harmony Transpose rndm): the oscillators' random transpose, which 2025 adds to every Harmony voice and
    # its root (semitones, after the chord): the resonators take it in semitones too (Tr_Semitones), |x| = up only (Tr_Dir 1)
    if x['tr_random'] > 0:
        out.update({'Osc_Map_Tr_Random': clip(x['tr_random'], 0, 12), 'Osc_Map_Tr_Q': clip(x['tr_q'], 0, 12), 'Osc_Map_Tr_Clock': bool(x['tr_step']),
                    'Osc_Map_Tr_Dir': 1 if x['tr_abs'] else 0, 'Comb_Map_Tr_Semitones': True})
        notes.append('random transpose %g (Q %g%s): the oscillators\' random transpose, the resonators by the same semitones (In Semitones)%s'
                     % (x['tr_random'], x['tr_q'], ', |x|' if x['tr_abs'] else '', ', up only' if x['tr_abs'] else ''))
        for pre, which in (('Osc_Map_', 'oscillators'), ('Comb_Map_', 'resonators')):
            if out.get(pre + 'Notes', 0) != 0:
                gaps.append('random transpose: the %s play the harmonic series (Box: the random transpose moves scale steps only)' % which)
    if x['poly8'] > 0 and x['poly8_clock']:
        gaps.append('Poly8 (p %.2f, %g oct%s): Random octave with Chance / Direction on the clock, drawn per voice; 2025 draws per chord tone (voices on the same tone jump together)'
                    % (x['poly8'], x['poly8_range'], ', up' if x['poly8_abs'] else ''))
    if x['poly8'] > 0 and not x['poly8_clock']:
        notes.append('Poly8 without its clock: drawn once at load in 2025 (seeded per voice) -> baked as offsets (Reaktor\'s LCG, inferred)')
    if x['circles']: gaps.append('Circles %+g per clock tick%s: no counterpart (the chord does not wander round the circle)' % (x['circles'], ' mod 12' if x['circles_mod12'] else ''))
    if x['post_q']: gaps.append('Post Q (%s): baked as offsets at the held note C3; other notes are not re-quantized' % x['post_q_scale'])
    if x['trans_pct']: gaps.append('trans%% weights: no counterpart')
    if not x['midi_trans']: notes.append('MIDI trans off in the Harmony: the played note does not move the pitch (Key Follow 0)')
    if x['midi_smooth'] > 0: notes.append('MIDI transpose smoothing %g ms not kept' % x['midi_smooth'])
    if x['slide']: notes.append('Harmony "slide" fader %g: inert in mode ">>"' % x['slide'])
    # Global Inv modulated (the Transpose target, modulation()): 2025 moves both Pitch Indexes by it -> the target on the
    # resonators too (Comb_Map_Transpose_Target)
    out['Comb_Map_Transpose_Target'] = False
    if g(2430 + 1) and s.get(2430) and g(2431):
        out['Comb_Map_Transpose_Target'] = True
        notes.append('Global Inv modulated by %s x %g: the Transpose target on both maps (Transpose Target Moves The Resonators)' % (s.get(2430), g(2431)))
        for pre, which in (('Osc_Map_', 'oscillators'), ('Comb_Map_', 'resonators')):
            if out.get(pre + 'Notes', 0) != 0:
                gaps.append('Global Inv modulated by %s x %g: the %s play the harmonic series (Box: the Transpose target moves scale steps and key maps only)' % (s.get(2430), g(2431), which))
    if names: out['Pitch_Table_Names'] = names
    out['Pitch_Map_Version'] = 2
    return out, notes, gaps


# ── modulation ──────────────────────────────────────────────────────────────────────────────────────────────────────
def modulation(p, c, nv):
    s = p['insts']['Synth']
    g = lambda k, d=0.0: (s.get(k, d) if s.get(k) is not None else d)
    notes, gaps = [], []
    T = lfobanks.T; SOURCES = lfobanks.SOURCES
    matrix = [0.0] * (SOURCES * T); pol = [0] * (SOURCES * T)
    slots, settings = {}, {}
    tremF = float(g(2713, 0)); tremA = float(g(2717, 0) or 0)
    trem_gaps = []
    if s.get(2714) in POLY or s.get(2714) in MONO:
        if float(g(2715, 0)): trem_gaps.append('Tremolo rate modulated by %s x %g Hz: its mean rate kept (%.3g Hz)' % (s.get(2714), float(g(2715)), tremF + 0.5 * float(g(2715))))
        tremF += 0.5 * float(g(2715, 0))
    if isinstance(s.get(2718), str) and float(g(2719, 0)):
        trem_gaps.append('Tremolo depth modulated by %s x %g: its mean depth kept' % (s.get(2718), float(g(2719))))
        tremA = clip(tremA + 0.5 * float(g(2719)), 0, 1)

    def source(name):
        if name in slots: return slots[name]
        if len(slots) >= lfobanks.MAX_LFOS: gaps.append('LFO %s dropped (8 LFOs)' % name); return None
        li = len(slots); slots[name] = li
        if name in POLY: settings[li] = poly_lfo(s, name, nv, gaps)
        elif name in MONO: settings[li] = mono_lfo(s, name, gaps)
        elif name == 'Tremolo': settings[li] = tremolo_lfo(tremF); gaps.extend(trem_gaps)
        return li

    def route(src, t, amount, pl):
        rng = lfobanks.TARGETS[TI[t]][1]
        a = amount / rng
        if abs(a) < 1e-9: return
        matrix[src * T + TI[t]] += a; pol[src * T + TI[t]] = pl

    delta_targets = []
    for rc, (gain, target, pl) in ROUTES.items():
        name = s.get(rc) if rc in s else None
        if name is None: name = __import__('load25').SAVED_RECEIVES.get(rc)
        amt = float(g(gain, 0) or 0)
        if not name or name == -1 or abs(amt) < 1e-9: continue
        if name in ('ADSR',):
            gaps.append('%s modulated by the ADSR send: not kept' % target); continue
        if name == 'delta':
            delta_targets.append((target, amt, pl)); continue
        scale = 1.0
        if target == 'Osc Level': amt *= c.get('osclevel', 1.0)
        if target == 'Comb Mix': amt *= c.get('combmix', 0.68)
        if name == 'Tremolo':
            # Tremolo = (1 - A) + A x sine: a Down route keeps 1 + g (trem - 1) = 1 - g A (1 - sine); an Up route adds g (1 - A)
            if tremA <= 0: continue
            if pl == UP:
                if target == 'Sub Level': c['sublevel'] = clip(c.get('sublevel', 0) + amt * (1 - tremA), 0, 4)
                amt *= tremA
            else: amt *= tremA
        li = source(name)
        if li is None: continue
        route(li, target, amt * scale, pl)
    used_delta = False
    if delta_targets and float(g(2531, 0)) > 0:
        a = source('PolyLFO1'); b = source('PolyLFO2')
        for t, amt, pl in delta_targets:
            route(lfobanks.SRC_DELTA, t, amt, UP); used_delta = True
    mod = {}
    for li, st in settings.items():
        for k, v in st.items(): mod['LFO%d_%s' % (li + 1, k.replace(' ', '_'))] = v
    mod['Delta_LFO_A'] = slots['PolyLFO1'] + 1 if used_delta else 0
    mod['Delta_LFO_B'] = slots['PolyLFO2'] + 1 if used_delta else 0
    if slots: mod['Mod_Voices'] = 1
    mod['polycombBetaModLfos'] = len(slots)
    mod['polycombBetaModMatrix'] = [f32(x) for x in matrix]
    rt = {'key': '@routes', 'pol': 1, 'bipolar': [i for i, q in enumerate(pol) if q == AROUND]}
    down = [i for i, q in enumerate(pol) if q == DOWN]
    if down: rt['down'] = down
    mod['polycombBetaModParams'] = [rt, {'key': '@span'}]
    mod['polycombBetaModEnvs'] = 0; mod['polycombBetaModExts'] = 0; mod['polycombBetaModRandomShared'] = False
    mod['LFO_Version'] = 2
    notes.append('modulation: %d LFOs (%s), %d routes%s' % (len(slots), ', '.join('%d %s' % (v + 1, k) for k, v in slots.items()),
                                                         sum(1 for x in matrix if abs(x) > 1e-9), ', Delta on PolyLFO1 / 2' if used_delta else ''))
    return mod, notes, gaps
