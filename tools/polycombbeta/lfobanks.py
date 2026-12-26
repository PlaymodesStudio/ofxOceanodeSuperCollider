#!/usr/bin/env python3
"""polycombBetaBox bank files with the ensemble's LFOs as the node's shared modulation (LFO_Version 2).

    python3 lfobanks.py SRC_FOLDER OUT_FOLDER       rewrite every bank file of SRC_FOLDER into OUT_FOLDER
    python3 lfobanks.py --library SRC OUT           the same for a snapshot library folder (snapshot_*.json)

Until 2026-12-25 the SynthDef had the Reaktor PolyComb's own modulators inside: POLY LFO 1 / 2 (one value per voice) and
MONO LFO 1 / 2 (one value for all voices, one destination each), reaching fixed places through amount controls
(Osc LFO 1 Share, Pre Mod LFO 1 ... Mono LFO 1 Destination / Amount). Now those are ordinary LFOs of the node's shared
modulation (scModulation, ModLfoXE) and ordinary matrix routes. migrate(slot) turns an older slot's LFO settings into
them, exactly as the node does when it loads such a slot (scPolycombBetaBox.h migrateLfos(): the same rules, line for
line): the LFOs a slot uses take the first free LFO slots, each LFO's settings become the LFO's controls, each amount
becomes a route (a "share" of an LFO: a Down route, amount x (LFO - 1)), Mod Voices "One per voice" (the ensemble's
phase law counts the voices that sound), and the marker LFO_Version 2. An LFO that reaches nothing is not made. The
older keys are removed. A slot that already has marker 2 is copied.

    migrate(slot) -> slot, report
    TARGETS, SOURCES    the node's matrix layout (scPolycombBetaBox.h Target, scModulation sources)
"""
import json, math, os, pathlib, sys

HERE = pathlib.Path(__file__).resolve().parent
DATA = HERE.parent.parent / 'src/nodes/boxSynths/polycombBetaBox/scPolycombBetaBoxData.h'
MARKER, VERSION = 'LFO_Version', 2
PREFIX = 'polycombBetaMod'

# scPolycombBetaBox.h enum Target, in order, with each target's range (amount 1 = this many of its units)
TARGETS = [('Pitch', 48), ('Cut', 1), ('Pre Cut', 100), ('Resonance', 1), ('Comb Mix', 1), ('Comb Pitch', 48), ('Detune', 1),
           ('Vib A', 1), ('Level', 1), ('Amp', 1), ('FM', 1), ('Pan', 1), ('Trem Depth', 1), ('Trem Rate', 20),
           ('Post Cut', 100), ('Osc Pitch', 64), ('FM Depth', 5000), ('Osc Level', 1), ('Pre Level', 1), ('Comb Wet', 1),
           ('Comb Color', 127), ('Saturator', 1), ('PWM', 2), ('Ring Mod', 1), ('Transpose', 24), ('Interval', 12),
           ('Sub Level', 1), ('LFO 1 AM Phase', 1), ('LFO 2 AM Phase', 1)]
T = len(TARGETS)
TI = {name: i for i, (name, _) in enumerate(TARGETS)}
OLD_T = 14                               # the targets before 2026-12-25
MAX_LFOS = 8
NUM_SOURCES = 8 + 4 + 2 + 8 + 1          # scModulation: LFO 1-8, Env 1-4, Velocity, Random, Ext 1-8, Voice
SRC_DELTA = NUM_SOURCES                  # the node's own source after them
SOURCES = NUM_SOURCES + 1
OLD_SOURCES = NUM_SOURCES
UP, AROUND, DOWN = 0, 1, 2
MONO_DEST = {1: ['Off', 'Post Cut', 'FM', 'Reso Mix', 'Transpose', 'Interval', 'Pitch', 'PWM', 'Pre Cut', 'Amp', 'Ring Mod',
                 'LFO 1 AM Phase', 'LFO 2 AM Phase', 'Sub Level'],
             2: ['Off', 'Post Cut', 'FM', 'Reso Mix', 'Transpose', 'Interval', 'Pitch', 'PWM', 'Pre Cut', 'Ring Mod',
                 'LFO 1 AM Phase', 'LFO 2 AM Phase', 'Sub Level']}


def _rows(name):
    import re
    text = DATA.read_text()
    m = re.search(name + r'\s*=\s*R"PCBETA\((.*?)\)PCBETA"', text, re.S)
    return json.loads(m.group(1)) if m else []


_tables = None
def tables():
    """(legacy LFO rows {sc: (key, def)}, sound controls {sc: (key, def)})"""
    global _tables
    if _tables is None:
        _tables = ({c['sc']: (c['key'], c['def']) for c in _rows('legacyLfo')},
                   {c['sc']: (c['key'], c['def']) for c in _rows('controls')})
    return _tables


def f32(x):
    import struct
    return struct.unpack('f', struct.pack('f', float(x)))[0]


def migrate(slot):
    """an older slot -> (the slot with the LFOs as shared modulation, report). Mirrors scPolycombBetaBox::migrateLfos."""
    if not isinstance(slot, dict) or slot.get(MARKER) == VERSION:
        return slot, None
    legacy, sound = tables()
    j = dict(slot)

    def old(sc):
        key, d = legacy[sc]
        v = j.get(key, d)
        return float(v) if isinstance(v, (int, float, bool)) else float(d)

    def snd(sc):
        key, d = sound[sc]
        v = j.get(key, d)
        return float(v) if isinstance(v, (int, float, bool)) else float(d)

    P = {sc: old(sc) for sc in legacy}
    nv = max(1, min(24, int(math.floor(snd('voices') + 0.5))))

    # the existing modulation state (a slot saved with the shared modulation in use): kept, the LFOs added after its own
    lfos = int(j.get(PREFIX + 'Lfos', 0) or 0)
    m = j.get(PREFIX + 'Matrix')
    matrix = [0.0] * (SOURCES * T)
    params = j.get(PREFIX + 'Params')
    params = [dict(e) for e in params] if isinstance(params, list) else []
    routes = next((e for e in params if e.get('key') == '@routes'), None)
    pol = [0] * (SOURCES * T)
    if isinstance(m, list) and m:
        rows, cols = (OLD_SOURCES, OLD_T) if len(m) == OLD_SOURCES * OLD_T else (SOURCES, T) if len(m) == SOURCES * T else (None, None)
        if rows:
            for s in range(rows):
                for t in range(cols): matrix[s * T + t] = float(m[s * cols + t])
            if routes:
                for k, v in (('bipolar', AROUND), ('down', DOWN)):
                    for c in routes.get(k, []):
                        if isinstance(c, int) and 0 <= c < rows * cols: pol[(c // cols) * T + c % cols] = v
    params = [e for e in params if e.get('key') not in ('@routes', '@span')]

    out = {k: v for k, v in j.items() if k not in {key for key, _ in legacy.values()}}
    report = {'lfos': [], 'routes': 0, 'folded': [], 'dropped': [], 'map': {}}

    def lfo_key(slot_index, name): return 'LFO%d_%s' % (slot_index + 1, name.replace(' ', '_'))

    # ── which built-in LFO reaches what: (target, amount in the target's units, polarity) ──
    combmix = snd('combmix')
    osclevel = snd('osclevel')
    level = snd('level')
    deltagain = snd('deltagain')
    delta_routes = [(TI['Post Cut'], snd_or(j, sound, legacy, 'postdelta')), (TI['Osc Pitch'], snd_or(j, sound, legacy, 'oscdelta')),
                    (TI['Comb Pitch'], snd_or(j, sound, legacy, 'combdelta'))]
    delta_routes = [(t, a) for t, a in delta_routes if abs(a) > 1e-9]
    delta_used = deltagain > 0 and bool(delta_routes)
    poly_routes = {1: [], 2: []}
    if P['osclfo1']: poly_routes[1].append((TI['Osc Level'], P['osclfo1'] * osclevel, DOWN))
    if P['premod1']: poly_routes[1].append((TI['Pre Cut'], P['premod1'], UP))
    if P['pretremlfo1']: poly_routes[1].append((TI['Pre Level'], P['pretremlfo1'], DOWN))
    if P['posttremlfo1']: poly_routes[1].append((TI['Amp'], P['posttremlfo1'], DOWN))
    if P['combmixlfo1']:
        to = int(round(P['comblfo1to']))
        if to == 0: poly_routes[1].append((TI['Comb Mix'], P['combmixlfo1'] * combmix, DOWN))
        elif to == 1: poly_routes[1].append((TI['Comb Wet'], P['combmixlfo1'], DOWN))
        else: poly_routes[1].append((TI['Comb Color'], -127 * P['combmixlfo1'], UP))
    if P['postmod1']: poly_routes[1].append((TI['Post Cut'], P['postmod1'], UP))
    if P['presatlfo1']: poly_routes[1].append((TI['Saturator'], P['presatlfo1'], DOWN))
    if P['fmlfo2']: poly_routes[2].append((TI['FM Depth'], P['fmlfo2'], UP))
    if P['premod2']: poly_routes[2].append((TI['Pre Cut'], P['premod2'], UP))
    if P['osclfo2']: poly_routes[2].append((TI['Osc Pitch'], P['osclfo2'], UP))
    if P['comblfo2']: poly_routes[2].append((TI['Comb Pitch'], P['comblfo2'], UP))
    if P['combmixmod']: poly_routes[2].append((TI['Comb Mix'], P['combmixmod'] * combmix, DOWN))
    if P['postmod2']: poly_routes[2].append((TI['Post Cut'], P['postmod2'], UP))

    def constant(k):
        """the LFO's value when Scale / Offset hold it at one level (and nothing makes it move per voice), else None"""
        sc, off = P['lfo%dscale' % k], P['lfo%doffset' % k]
        lo = min(max(off + min(0.0, sc), 0.0), 1.0); hi = min(max(off + max(0.0, sc), 0.0), 1.0)
        if hi - lo > 1e-6 or P['lfo%dam' % k] > 0 or (k == 1 and P['lfo1gated'] > 0.5): return None
        return lo

    made = {}          # built-in LFO -> slot index
    settings = {}

    def place(name):
        nonlocal lfos
        if lfos >= MAX_LFOS:
            report['dropped'].append(name); return None
        lfos += 1
        return lfos - 1

    def route(src, t, amount, p):
        rng = TARGETS[t][1]
        a = amount / rng
        if abs(a) < 1e-9: return
        matrix[src * T + t] += a
        pol[src * T + t] = p
        report['routes'] += 1

    # ── POLY LFO 1 / 2 ──
    for k in (1, 2):
        rs = poly_routes[k]
        c = constant(k)
        if c is not None:      # a level that never moves: only what it adds stays (a Down route at 1, an Up at 0: nothing)
            rs = [(t, a, p) for t, a, p in rs if (p == UP and c > 0) or (p == DOWN and c < 1)]
            if rs: report['folded'].append('LFO %d constant %.3g' % (k, c))
        needed = bool(rs) or (delta_used and c is None and snd('deltalfo%d' % k) > 0)
        if not needed: continue
        li = place('LFO %d' % k)
        if li is None: continue
        made[k] = li
        report['map']['LFO %d' % k] = li
        settings[li] = poly_settings(P, k, nv)
        for t, a, p in rs: route(li, t, a, p)
    # ── MONO LFO 1 / 2 ──
    for k in (1, 2):
        amt = P['mono%damt' % k]; d = int(round(P['mono%ddest' % k]))
        names = MONO_DEST[k]
        dest = names[d] if 0 <= d < len(names) else 'Off'
        if amt <= 0 or dest == 'Off': continue
        rs = []
        if dest == 'Post Cut': rs.append((TI['Post Cut'], 60 * amt, UP))
        elif dest == 'FM': rs.append((TI['FM Depth'], 5000 * amt, UP))
        elif dest == 'Reso Mix': rs.append((TI['Comb Mix'], amt, UP))
        elif dest == 'Transpose': rs.append((TI['Transpose'], 24 * amt, UP))
        elif dest == 'Interval': rs.append((TI['Interval'], 12 * amt, UP))
        elif dest == 'Pitch': rs.append((TI['Pitch'], 12 * amt, UP))
        elif dest == 'PWM': rs.append((TI['PWM'], 2 * amt, UP))
        elif dest == 'Pre Cut': rs.append((TI['Pre Cut'], 100 * amt, UP))
        elif dest == 'Ring Mod': rs.append((TI['Ring Mod'], amt, UP))
        elif dest == 'Sub Level': rs.append((TI['Sub Level'], amt, UP))
        elif dest == 'Amp':
            # Level + amount x LFO (inside Amp Curve; every preset that does it has Curve 1): Level := Level + amount and a Down
            # route on the Level target (a factor 1 + x) of amount / (Level + amount)
            top = level + amt
            if top > 0:
                out[sound['level'][0]] = f32(top)
                rs.append((TI['Level'], amt / top, DOWN))
        elif dest in ('LFO 1 AM Phase', 'LFO 2 AM Phase'):
            src = made.get(1 if dest == 'LFO 1 AM Phase' else 2)
            if src is not None and src < 2: rs.append((TI['LFO %d AM Phase' % (src + 1)], -amt, UP))
            else: report['dropped'].append('Mono %d -> %s' % (k, dest))
        if not rs: continue
        li = place('Mono LFO %d' % k)
        if li is None: continue
        report['map']['Mono %d' % k] = li
        settings[li] = mono_settings(P, k)
        for t, a, p in rs: route(li, t, a, p)
    # ── DELTA: a source of the node's, reading two of the LFOs ──
    out['Delta_LFO_A'] = (made[1] + 1) if 1 in made and delta_used else 0
    out['Delta_LFO_B'] = (made[2] + 1) if 2 in made and delta_used else 0
    if delta_used and (out['Delta_LFO_A'] or out['Delta_LFO_B']):
        for t, a in delta_routes: route(SRC_DELTA, t, a, UP)

    for li, st in settings.items():
        for name, v in st.items(): out[lfo_key(li, name)] = v
        report['lfos'].append(li)
    if made: out['Mod_Voices'] = 1
    out[PREFIX + 'Lfos'] = lfos
    out[PREFIX + 'Matrix'] = [f32(x) for x in matrix]
    rt = {'key': '@routes', 'pol': 1, 'bipolar': [i for i, p in enumerate(pol) if p == AROUND]}
    down = [i for i, p in enumerate(pol) if p == DOWN]
    if down: rt['down'] = down
    out[PREFIX + 'Params'] = params + [rt, {'key': '@span'}]
    for k, v in (('Envs', 0), ('Exts', 0), ('RandomShared', False)):
        out.setdefault(PREFIX + k, j.get(PREFIX + k, v))
    out[MARKER] = VERSION
    return out, report


def snd_or(j, sound, legacy, sc):
    """an older amount (a legacy key)"""
    key, d = legacy[sc]
    v = j.get(key, d)
    return float(v) if isinstance(v, (int, float, bool)) else float(d)


def wave_settings(wave, width, pulse_duty):
    """an ensemble wave -> (model, round, skew, width, phase shift, rate factor)"""
    if wave == 0: return 1, 0.0, -1.0, 0.5, 0.0, 1
    if wave == 1: return 1, 0.0, 1.0, 0.5, 0.0, 1
    if wave == 2:
        d = min(max(pulse_duty, 0.001), 1.0)
        return 1, 1.0, 0.0, d, 0.5 - d * 0.5, 1
    if wave == 3: return 1, 0.0, 0.0, 0.5, 0.0, 1
    if wave == 4: return 1, 0.5, 0.0, 0.5, 0.0, 1
    if wave == 5: return 3, 0.5, 0.0, 0.5, 0.0, 2      # Random: a level twice a cycle
    return 4, 0.5, 0.0, 0.5, 0.0, 1                   # Brown


def base_settings():
    """every LFO control a migrated LFO sets (the rest at their defaults)"""
    return {'Ramp': False, 'Sync': True, 'Transport': False, 'Hz': [1.0], 'S&H': [0.0], 'Gain': [1.0], 'Pow': [0.0], 'BiPow': [0.0],
            'Centered': True, 'Noise': False, 'Random Same': False, 'Random Smooth': 0.0, 'Seed': 0, 'Smooth': 0.0,
            'Wander': 0.0, 'Damp': False, 'Normalize': False, 'Symmetry': 0, 'Shuffle': 0.0, 'Random': 0.0, 'Offset': 0.0,
            'Quantize': 24, 'Combination': 0.0, 'Modulo': 24, 'Fold': 0, 'Jitter': 0.0, 'Invert': 0.0, 'Spread': 0.0,
            'Detune': [0.0], 'Detune Curve': 1.0, 'Exp': 1.0, 'Out Scale': 1.0, 'Out Offset': 0.0, 'Steps': 0, 'Steps Round': False, 'Sequence': 0, 'One Value': False,
            'Trigger Mode': 0, 'Restart Beats': 0.0, 'Ramp Power': 1.0, 'Phase': 0.0, 'Gated': False, 'AM': 0.0}


def steps_of(st):
    return 0 if st <= 0.5 else int(min(32, round(st) + 1))


def wrap01(x): return x - math.floor(x)


def poly_settings(P, k, nv):
    g = lambda n: P['lfo%d%s' % (k, n)]
    model, rnd, skew, pw, shift, f = wave_settings(int(round(g('wave'))), g('width'), 0.5 + 0.5 * g('width'))
    st = base_settings()
    st.update({'Model': model, 'Round': [rnd], 'Skew': [skew], 'Width': [pw], 'Beats': [f32(g('beats') / f)]})
    st['Exp'] = f32(max(0.01, min(100.0, g('exp'))))
    st['Steps'] = steps_of(g('steps')); st['Steps Round'] = st['Steps'] > 0
    st['Out Scale'] = f32(g('scale')); st['Out Offset'] = f32(g('offset'))
    st['Smooth'] = f32(min(4.0, g('smooth')))
    if model == 3: st['Random Smooth'] = f32(g('rndlp') / (2000 * math.pi)) if g('rndlp') > 0 else 0.0
    st['Trigger Mode'] = 3 if g('sync') > 0.5 else 0
    if g('rnd') > 0: st['Detune'] = [f32(g('rnd') * f)]; st['Detune Curve'] = 2.0
    # the voices' phases: k = the voice's number (LFO 1 from 1 unless "Voice Count From 0"; Invert: from the last), folded at
    # Symmetry, LFO 2 wrapped at Wrap; phase = (k + Phase Random x r) x Spread / Voices
    first = (1 - int(round(P['lfo1index']))) if k == 1 else 0
    inv = g('inv') > 0.5
    symm = max(1.0, g('symm'))
    wrap = int(round(max(1.0, g('wrap')))) if k == 2 else 80
    W = g('spread') * f
    folds = W > 0 and symm < nv - 1 + first
    phase = (g('phase') + shift) * f
    if folds:
        Wl = W - nv * math.floor(W / nv) if W > 24 else W
        st.update({'Fold': int(round(symm)), 'Offset': float(first), 'Invert': 1.0 if inv else 0.0,
                   'Modulo': wrap if wrap < nv else 24, 'Spread': f32(Wl)})
    else:
        jj = 0
        Wl = W
        while Wl > 24: Wl -= nv; jj += 1
        st.update({'Invert': 0.0 if inv else 1.0, 'Modulo': wrap if wrap < nv else 24, 'Spread': f32(Wl)})
        phase += (first - 0.5) * Wl / nv + jj * 0.5
    st['Phase'] = f32(wrap01(phase))
    st['Jitter'] = f32(min(1.0, g('phrand') * W / nv))
    # AM across the voices: (V - 1) / Voices x Length + Phase + 1/4 (LFO 2: V / Voices)
    if g('am') > 0:
        st.update({'AM': f32(g('am')), 'AM Wave': int(round(g('amwave'))), 'AM Length': f32(g('amlen')),
                   'AM Phase': f32(wrap01(g('amphase') + 0.25 + (g('amlen') / nv if k == 2 else 0.0))),
                   'AM Power': f32(g('ampow')), 'AM Invert': g('aminv') > 0.5})
    if k == 1 and P['lfo1gated'] > 0.5:
        st.update({'Gated': True, 'Gate Threshold': f32(P['lfo1gthresh']), 'Gate Decay': f32(P['lfo1gdec'] * 7),
                   'Gate Release': f32(P['lfo1grel'] * 7)})
    return st


def mono_settings(P, k):
    g = lambda n: P['mono%d%s' % (k, n)]
    width = g('width')
    model, rnd, skew, pw, shift, _ = wave_settings(int(round(g('wave'))), width, 0.5 + 0.5 * width)
    if model == 3: model, f = 3, 1      # (MONO Random: one level per cycle)
    st = base_settings()
    st.update({'Model': model, 'Round': [rnd], 'Skew': [skew], 'Width': [pw], 'Beats': [f32(g('beats'))]})
    st['Exp'] = f32(max(0.01, min(100.0, (1 + min(width, 0.0)) + 7 * max(width, 0.0))))
    st['Steps'] = steps_of(g('steps')); st['Steps Round'] = st['Steps'] > 0
    e = g('ease')
    if e > 0:
        hz = 3 - 2 * e if e <= 1 else 1 - 0.99 * (e - 1)
        st['Smooth'] = f32(min(4.0, 1.0 / max(hz, 1e-3)))
    st['Trigger Mode'] = 3 if g('gate') > 0.5 else 0
    st['Phase'] = f32(wrap01(shift))
    st['One Value'] = True     # one value for all voices: computed once (ModFan<N> copies it)
    # the ensemble's MONO Random / Brown: its fixed sequences (Sequence 1 / 2 Random of MONO LFO 1 / 2, 3 Brown)
    if model == 3: st['Sequence'] = k
    elif model == 4: st['Sequence'] = 3
    return st


def migrate_slots(slots):
    out, reports = [], {}
    for i, s in enumerate(slots):
        n, r = migrate(s)
        out.append(n)
        if r is not None: reports[i] = r
    return out, reports


def rewrite(src, dst):
    os.makedirs(dst, exist_ok=True)
    for name in sorted(os.listdir(src)):
        if not name.endswith('.json'): continue
        j = json.load(open(os.path.join(src, name)))
        rep = {}
        if isinstance(j, dict) and isinstance(j.get('slots'), list):
            j['slots'], rep = migrate_slots(j['slots'])
        with open(os.path.join(dst, name), 'w') as f:
            json.dump(j, f, indent=4); f.write('\n')
        print('%-14s %3d slots migrated: %d LFOs, %d routes, %d constant LFOs folded, %d dropped' % (
            name, len(rep), sum(len(r['lfos']) for r in rep.values()), sum(r['routes'] for r in rep.values()),
            sum(len(r['folded']) for r in rep.values()), sum(len(r['dropped']) for r in rep.values())))


def rewrite_library(src, dst):
    import shutil
    os.makedirs(dst, exist_ok=True)
    names = sorted(n for n in os.listdir(src) if n.startswith('snapshot_') and n.endswith('.json'))
    for n in names:
        s, _ = migrate(json.load(open(os.path.join(src, n))))
        with open(os.path.join(dst, n), 'w') as f:
            json.dump(s, f, indent=4); f.write('\n')
    for n in os.listdir(src):
        if n not in names and os.path.isfile(os.path.join(src, n)): shutil.copy2(os.path.join(src, n), os.path.join(dst, n))
    print('library: %d snapshots' % len(names))


if __name__ == '__main__':
    if len(sys.argv) == 4 and sys.argv[1] == '--library': rewrite_library(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 3: rewrite(sys.argv[1], sys.argv[2])
    else: print(__doc__)
