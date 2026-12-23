"""PolyComb 10 -> PolycombBetaBox, the pitch system: Global Pitch, the Oscillator and Resonator Pitch Sets (Tonal Mode,
Mapping, trans / Pitch / 8 / fine / LFO2 / det / rndm, Tr-Poly) and the two sequencers (Tone slots, clock, Octave, Key,
Transpose, gliss).

    convert(reader) -> {SynthDef control name: value}

Laws: ens/spec/pitch.md (checked on Reaktor), with two corrections found while porting:
  - the clock faders mult / div go through Reaktor's fader quantization like every other fader (they floor to whole
    numbers: a stored mult 5.57 ticks every 4 beats, not 5.9; rendered);
  - a voice's oscillator and resonator share one detune draw (in the SynthDef).
Not here: `voices` (conv_audio), the LFOs and the Mono LFO "send to" destinations pitch / trans / interval (conv_mod).
`problems(reader)` lists what a preset asks for that the SynthDef does not have.

What this plays is what today's ensemble plays when it recalls the snapshot. For the 300 presets saved before
PolyComb 8 (all of SELECTED and Bank 2, 2018 slots 0-31, 33-41, 43-45) that is NOT how they were made: they predate the
Mapping and the sequencers (which they do not store: the ensemble file's values are used: a random index 0..23 on
the User table), their Tonal Mode switch meant Manual / Scales / harmonic, and their step / circle / bend / tables
are gone from today's file. neutral.json can only give the pitch controls that have a neutral value (Tr-Poly, the
clock switches, Glide, fine, "8", rndm); the old pitch law itself needs a legacy mode (ens/spec/neutral_old.md
section 3.8, old/legacy_pitch.py, legacy_values.json), which is not built.
"""
import json
import math
import os

from quant import fader

HERE = os.path.dirname(os.path.abspath(__file__))
C = '/Instrument#5/Comb_oscillator#60'
GP = '/Instrument#5/Global Pitch#106748'
OPS, RPS = C + '/Oscillator Pitch Set#288', C + '/Resonator Pitch Set#166'
OMAP, RMAP = OPS + '/Mapping#98970', RPS + '/Mapping#106570'
OSEQ, RSEQ = C + '/Sequence OSC#82909', C + '/Sequence RESO#84037'
OCLK, RCLK = OSEQ + '/clock#83893/Global Clock#83907', RSEQ + '/clock#85019/Global Clock#85033'
OTONE, RTONE = OSEQ + '/Tone #82910', RSEQ + '/Tone #84038'

# The draws the ensemble makes once, when it is loaded, and never again unless a preset's clock redraws them. A live
# session has whatever came out; Reaktor's offline renders (tools/sandglassdust/rksnap.py) always give these, so the
# converted presets are compared like for like: random octave 12 on both sequencers, resonator key + 2 degrees.
FROZEN = {'oscoctdraw': 1, 'comboctdraw': 1, 'combkeydraw': 2}

# The rows of the SynthDef's scale tables (`tabs` in polycombbetabox.scd), in order
SCALES = [(0, 2, 3, 7, 8), (0, 2, 3, 7, 9), (0, 3, 5, 7, 10), (0, 2, 4, 7, 9), (0, 2, 4, 6, 8, 10), (0, 2, 4, 5, 7, 9, 11),
          (0, 2, 3, 5, 7, 8, 10), (0, 1, 4, 5, 7, 8, 10), tuple(range(12)), (0, 4, 7), (0, 1, 10), (0, 3, 7, 10), (0, 4, 7, 11),
          (0, 3, 6, 10), (0, 2, 3, 7, 8, 0, 0, 0)]

# One Tone slot: the type Switch, then per type the List (table row) and the faders (key, trans; User: Size first)
SLOTS = {
    'osc1': dict(switch=OTONE + '/1#82911/Switch#83150',
                 chords=(OTONE + '/1#82911/Chords#82912', 'List#82917', 'Fader#83017', 'Fader#83019'),
                 scales=(OTONE + '/1#82911/Scales#83021', 'List#83026', 'Fader#83112', 'Fader#83114'),
                 user=(OTONE + '/1#82911/User#83116', 'Fader#83124', 'Fader#83128', 'Fader#83130'), table='osc_slot1'),
    'reso1': dict(switch=RTONE + '/1#84039/Switch#84278',
                  chords=(RTONE + '/1#84039/Chords#84040', 'List#84045', 'Fader#84145', 'Fader#84147'),
                  scales=(RTONE + '/1#84039/Scales#84149', 'List#84154', 'Fader#84240', 'Fader#84242'),
                  user=(RTONE + '/1#84039/User#84244', 'Fader#84252', 'Fader#84256', 'Fader#84258'), table='reso_slot1'),
    'reso2': dict(switch=RTONE + '/2#84286/Switch#84525',
                  chords=(RTONE + '/2#84286/Chords#84287', 'List#84292', 'Fader#84392', 'Fader#84394'),
                  scales=(RTONE + '/2#84286/Scales#84396', 'List#84401', 'Fader#84487', 'Fader#84489'),
                  user=(RTONE + '/2#84286/User#84491', 'Fader#84499', 'Fader#84503', 'Fader#84505'), table='reso_slot2'),
}
# Oscillator harmonic base: Receives #118489 / #118490 normally take the RESONATOR's transpose and octaves (Sends 143 /
# 144); one preset ("harmonics") stores the oscillator's own (146 / 145)
HARM_OCT_RECEIVE, HARM_OCT_OWN = 'u143', 145

_TABLES = None


def tables():
    global _TABLES
    if _TABLES is None:
        _TABLES = json.load(open(os.path.join(HERE, 'pitch_tables.json')))
    return _TABLES


def entry(reader, path, default):
    v = reader.value(path, default)
    return default if v is None else int(round(v))


def on(reader, path):
    """A Button (stored 0.5 or 1 when on) or a Switch (1 on, -1 off)."""
    v = reader.value(path, 0)
    return 1 if (v or 0) > 0 else 0


def tonal_mode(reader, base, switch, lst, harmonic_id, sequence_id):
    """0 Sequence, 1 Harmonic. The Mode List decides when its stored entry id still exists; ids of deleted entries
    leave it to the Switch (1 = harmonic, anything else = sequence)."""
    entry_id = entry(reader, base + '/List#%d' % lst, sequence_id)
    if entry_id == harmonic_id:
        return 1
    if entry_id == sequence_id:
        return 0
    return 1 if entry(reader, base + '/Switch#%d' % switch, 2) == 1 else 0


def tick_beats(reader, clock, mult, div):
    """Beats per clock tick: round(3 * 2^mult / div) units of 1/96 note, mult and div as the faders quantize them."""
    m = fader(reader, clock + '/' + mult, 7.0)
    d = max(1.0, fader(reader, clock + '/' + div, 1.0))
    return round(max(1, math.floor(3.0 * 2.0 ** m / d + 0.5)) / 24.0, 6)


def slot(reader, name):
    """A Tone slot -> (notes or None for Microtuning, key, trans, description)."""
    s = SLOTS[name]
    kind = entry(reader, s['switch'], 3)
    f = lambda path: round(fader(reader, path, 0.0), 5) + 0.0
    if kind in (1, 2):
        base, lst, key, trans = s['chords' if kind == 1 else 'scales']
        row = tables()['chords' if kind == 1 else 'scales'].get(str(entry(reader, base + '/' + lst, 0)))
        if row is None:
            return None, 0, 0, 'unknown list entry'
        return tuple(row[1]), f(base + '/' + key), f(base + '/' + trans), row[0]
    if kind == 3:
        base, size, key, trans = s['user']
        n = int(round(fader(reader, base + '/' + size, 5.0)))
        return tuple(tables()['user'][s['table']][:n]), f(base + '/' + key), f(base + '/' + trans), 'User %d' % n
    return None, 0, 0, 'Microtuning'


# rows added to the SynthDef for the presets whose OSCILLATOR slots advance (PolyComb 7 .. 10 before "quad 24"), by name
EXTRA_ROWS = {(0, 3, 7): 'Chord Minor', (0, 2, 7): 'Chord Sus2', (0, 4, 7, 10): 'Chord 7', (0, 1, 3, 5, 7, 10, 12, 12): 'User 8 b',
              tuple(1.5 * k for k in range(8)): 'Micro 8'}


def scale_index(notes):
    if notes is None:
        return None
    if tuple(notes) in SCALES:
        return SCALES.index(tuple(notes))
    if tuple(notes) in EXTRA_ROWS:
        import conv_legacy17
        return conv_legacy17.rows().get(EXTRA_ROWS[tuple(notes)])
    return None


def tone_slot(reader, section, n):
    """Tone slot n (1..4) of 'osc' / 'reso' -> (notes or None, key, trans, description); the slot's controls are found
    by their place in the macro (every slot has the same modules: Switch, Chords, Scales, User, MicroTuning)."""
    base = '%s/%d#' % (OTONE if section == 'osc' else RTONE, n)
    paths = [q for q in reader.s['params'] if q.startswith(base)]
    ident = lambda q: int(q.rsplit('#', 1)[1])
    pick = lambda word, kind: sorted((q for q in paths if '/%s#' % word in q and q.rsplit('/', 1)[1].startswith(kind + '#')), key=ident)
    switch = [q for q in paths if q.count('/') == base.count('/') + 1 and '/Switch#' in q]
    if not switch:
        return None, 0, 0, 'no such slot'
    kind = entry(reader, switch[0], 3)
    f = lambda path: round(fader(reader, path, 0.0), 5) + 0.0
    if kind in (1, 2):
        word = 'Chords' if kind == 1 else 'Scales'
        lst, fs = pick(word, 'List'), pick(word, 'Fader')
        row = tables()['chords' if kind == 1 else 'scales'].get(str(entry(reader, lst[0], 0)))
        if row is None:
            return None, 0, 0, 'unknown list entry'
        return tuple(row[1]), f(fs[-2]), f(fs[-1]), row[0]          # (Scales has one more fader in front of key and trans)
    if kind == 3:
        fs = pick('User', 'Fader')
        size = int(round(fader(reader, fs[0], 5.0)))
        return tuple(tables()['user']['%s_slot%d' % (section, n)][:size]), f(fs[1]), f(fs[2]), 'User %d' % size
    steps = [q for q in paths if '/MicroTuning#' in q and '/Steps#' in q]
    root = [q for q in paths if '/MicroTuning#' in q and '/Root#' in q]
    if steps and (not root or fader(reader, root[0], 0.0) == 0):
        # out = Root + (index - Root) x 12 / Steps: with root 0 a table of Steps notes over the octave
        n = int(round(fader(reader, steps[0], 12.0)))
        if n == 12:
            return tuple(range(12)), 0.0, 0.0, 'Microtuning 12'    # the index itself
        if n == 8:
            return tuple(1.5 * k for k in range(8)), 0.0, 0.0, 'Microtuning 8'
    return None, 0, 0, 'Microtuning'


def share_slots(osc, reso, out, problems):
    """The tables of the clocks' steps 2 .. 4, which the SynthDef's two sequencers share (step 1 is each set's own).
    osc / reso: per step the set plays, (row of the SynthDef's Scale list, key, trans, description); [] or one entry:
    the set stays on its first table. Step 2 is the resonators' Comb Scale 2 (+ key; trans per set), steps 3 and 4
    are Seq Scale 3 / 4."""
    for step, (scale, key, trans) in ((2, ('combscale2', 'combscale2key', None)), (3, ('seqscale3', 'seqscale3key', 'seqscale3trans')),
                                      (4, ('seqscale4', 'seqscale4key', 'seqscale4trans'))):
        o = osc[step - 1] if len(osc) >= step else None
        r = reso[step - 1] if len(reso) >= step else None
        if o is None and r is None:
            continue
        first = r if r is not None else o
        if first[0] is None:
            problems.append('step %d table %s is not in the SynthDef' % (step, first[3]))
            continue
        out[scale], out[key] = first[0], first[1]
        if trans is None:
            if r is not None: out['combscale2trans'] = r[2]
            if o is not None: out['oscscale2trans'] = o[2]
        else:
            out[trans] = first[2]
        if o is not None and r is not None and (o[:2] != r[:2] or (trans is not None and o[2] != r[2])):
            problems.append('step %d: the oscillators\' table (%s, key %g, trans %g) differs from the resonators\' (%s, key %g, trans %g): the resonators\' is played by both'
                            % (step, o[3], o[1], o[2], r[3], r[1], r[2]))


def glide_seconds(knob):
    """Global Pitch "Glide" (a pitch P, 60 .. -60): the note passes a 1-pole low-pass at 8.1758 * 2^(P / 12) Hz."""
    return round(1.0 / (2.0 * math.pi * 8.1758 * 2.0 ** (knob / 12.0)), 6)


def _convert(reader, osc_slots=False):
    """osc_slots: the oscillator's clock steps through its Tone slots (PolyComb 7 .. 10 before the "quad 24" file; in
    today's ensemble its step is stuck at the first)."""
    f = lambda path, default=0.0: round(fader(reader, path, default), 5) + 0.0      # (no 1e-06 / -0.0 from the float steps)
    out, problems = {}, []
    # ── Global Pitch ──
    out['transpose'] = 0.0                                     # the Box's own; the ensemble's knob is gpitch
    out['gpitch'] = f(GP + '/Fader#106750')
    out['gtrans'] = f(GP + '/Fader#106758')
    out['viba'] = f(GP + '/Fader#106752')
    out['vibf'] = round((f(GP + '/Fader#106753', 0.0625) - 0.0625) / 15.9375, 6)
    out['fine'] = round((f(GP + '/Fader#106771') + 1.0) / 2.0, 6)
    out['bend'] = 0.5                                          # Fader#131343 / #131352: host automation, stored by no preset
    out['detune'] = 0.0
    out['glide'] = min(0.2, max(0.0005, glide_seconds(f(GP + '/Glide#106775', 60.0))))
    # ("gate trns", Button#106764, is off in every preset)

    osc_harm = tonal_mode(reader, OPS + '/Tonal Mode#7137', 7201, 7212, 1, 2)
    reso_harm = tonal_mode(reader, RPS + '/Tonal Mode#7237', 7297, 7307, 3, 5)
    osc_octave = f(OSEQ + '/Octave#84009/Fader#84012', 3.0)
    reso_octave = f(RSEQ + '/Octave#94501/Fader#94504', 3.0)

    # ── Oscillator Pitch Set ──
    out['oscmode'] = osc_harm
    out['osctrans'] = f(OPS + '/trans#315')
    out['oscpitch'] = f(OPS + '/Fader#4446')
    oct8 = f(OPS + '/Fader#118455')
    if osc_harm:
        oct8 += f(OPS + '/Tonal Mode#7137/#7204/Fader#122798')     # the harmonic macro's own "8"
        own = reader.s['params'].get(HARM_OCT_RECEIVE)
        if own is not None and own[2] == HARM_OCT_OWN:
            # its base takes the oscillator sequencer's octaves, not the resonator's: the difference of the two knobs
            # (the random octaves of the two sequencers are not told apart; in the one preset both are 0)
            oct8 += osc_octave - reso_octave
    out['oscoct8'] = oct8
    out['oscfine'] = f(OPS + '/Fader#51427')
    out['osclfo2'] = f(OPS + '/Fader#463')
    out['oscdet'] = f(OPS + '/Fader#114541')
    out['oscdetrnd'] = f(OPS + '/Fader#118417')
    out['oscdettick'] = on(reader, OPS + '/Switch#122884')
    out['oscvib'] = f(OPS + '/Tr-Poly#64234/Fader#64236')
    out['oscvibrate'] = f(OPS + '/Tr-Poly#64234/Fader#64245')
    # (D>P, Fader#35575 / #36842, multiplies a Receive without a Send: no effect)
    # ── Resonator Pitch Set ──
    out['combmode'] = reso_harm
    out['combtrans'] = f(RPS + '/trans#192')
    out['combpitch'] = f(RPS + '/Fader#4445')
    out['comboct8'] = f(RPS + '/Fader#118452')
    out['combfine'] = f(RPS + '/Fader#51428')
    out['comblfo2'] = f(RPS + '/Fader#467')
    out['combdet'] = f(RPS + '/Fader#114520')
    out['combdetrnd'] = f(RPS + '/Fader#118424')
    out['combdettick'] = on(reader, RPS + '/Switch#122891')
    out['combvib'] = f(RPS + '/Tr-Poly#64220/Fader#64222')
    out['combvibrate'] = f(RPS + '/Tr-Poly#64220/Fader#64231')
    # ── Mapping (both sets) ──
    for name, base, ids in (('osc', OMAP, (99034, 98974, 98992, 98988, 99043, 99009, 122892, 99091)),
                            ('comb', RMAP, (106617, 106574, 106591, 106588, 106626, 106607, 122897, 106669))):
        wave, step, rndm, inv, length, q, tick, rept = ids
        w = entry(reader, base + '/List#%d' % wave, 1)                # 1 Saw, 2 Triangle, 3 Sinus, 13 random
        st = f(base + '/Fader#%d' % step)
        if w == 13 and st > 0:
            problems.append('%s Mapping wave "random" with Step %g (played as Saw)' % (name, st))
        if f(base + '/Fader#%d' % rept, 1.0) > 1 and st > 0:
            problems.append('%s Mapping rept > 1 with Step %g (played as rept 1)' % (name, st))
        out[name + 'mapwave'] = {2: 1, 3: 2}.get(w, 0)
        out[name + 'step'] = st
        out[name + 'rand'] = f(base + '/Fader#%d' % rndm, 23.0)
        out[name + 'inv'] = on(reader, base + '/Button#%d' % inv)
        out[name + 'maplen'] = max(0.1, f(base + '/Fader#%d' % length, 1.0))
        out[name + 'mapq'] = f(base + '/Fader#%d' % q)
        out[name + 'randtick'] = on(reader, base + '/Switch#%d' % tick)
    # ── Sequence OSC: slot 1 only (its clock's step number never leaves 0) ──
    notes, key, trans, what = slot(reader, 'osc1')
    idx = scale_index(notes)
    if idx is None and not osc_harm:
        problems.append('osc scale %s %s is not in the SynthDef (Hirajoshi played)' % (what, list(notes or ())))
    out['oscscale'] = idx or 0
    out['oscscalekey'] = key if idx is not None else 0.0
    out['oscscaletrans'] = trans if idx is not None else 0.0
    out['oscoct'] = osc_octave
    out['oscoctrand'] = f(OSEQ + '/Octave#84009/8rnd#84013', 2.0)
    out['oscoctstep'] = on(reader, OSEQ + '/Octave#84009/step #84025')
    out['oscoctpoly'] = on(reader, OSEQ + '/Octave#84009/Button#94500')
    out['osckeyrand'] = f(OSEQ + '/Key#83970/rndm#83971')
    out['osckeystep'] = on(reader, OSEQ + '/Key#83970/step #83979')
    out['osctrrand'] = f(OSEQ + '/Transpose#83989/rndm#83990')
    out['osctrq'] = f(OSEQ + '/Transpose#83989/Fader#84006', 3.0)
    out['osctrstep'] = on(reader, OSEQ + '/Transpose#83989/step #83997')
    out['oscgliss'] = f(OSEQ + '/smooth#86311/Fader#86315', 0.126)
    out['osctick'] = tick_beats(reader, OCLK, 'mult#83912', 'div#83926')
    # ── Sequence RESO: slots 1 and 2 ──
    slots = int(round(f(RCLK + '/Len#85077', 1.0)))
    out['combslots'] = slots
    for n, suffix in ((1, ''), (2, '2')):
        notes, key, trans, what = slot(reader, 'reso%d' % n)
        idx = scale_index(notes)
        if idx is None and not reso_harm and slots >= n:
            problems.append('reso slot %d scale %s %s is not in the SynthDef' % (n, what, list(notes or ())))
        out['combscale' + suffix] = idx if idx is not None else (0, 12)[n - 1]
        out['combscale' + suffix + 'key'] = key if idx is not None else 0.0
        out['combscale' + suffix + 'trans'] = trans if idx is not None else 0.0
    # ── the steps beyond the first: the oscillator's (when its clock steps), the resonator's third and fourth ──
    osc_len = int(round(f(OCLK + '/Len#83951', 1.0))) if osc_slots else 1
    if osc_len > 1 or (slots > 2 and not reso_harm):
        rows = lambda section, n: [(lambda t: (scale_index(t[0]), t[1], t[2], '%s %s' % (t[3], list(t[0] or ()))))(tone_slot(reader, section, k))
                                   for k in range(1, n + 1)]
        out['oscslots'] = osc_len
        share_slots(rows('osc', osc_len) if not osc_harm else [], rows('reso', slots) if not reso_harm else [], out, problems)
    out['comboct'] = reso_octave
    out['comboctrand'] = f(RSEQ + '/Octave#94501/8rnd#94505', 2.0)
    out['comboctstep'] = on(reader, RSEQ + '/Octave#94501/step #94517')
    out['comboctpoly'] = on(reader, RSEQ + '/Octave#94501/Button#94544')
    out['combkeyrand'] = f(RSEQ + '/Key#85096/rndm#85097', 3.0)
    out['combgliss'] = f(RSEQ + '/smooth#86318/Fader#86322', 0.0631)
    out['combtick'] = tick_beats(reader, RCLK, 'mult#85038', 'div#85052')
    if on(reader, RSEQ + '/Key#85096/step #85105'):
        problems.append('reso Key step on (not in the SynthDef)')
    if f(RSEQ + '/Transpose#85115/rndm#85116') > 0:
        problems.append('reso Transpose rndm > 0 (not in the SynthDef)')
    out.update(FROZEN)
    return out, problems


def convert(reader, osc_slots=False):
    return _convert(reader, osc_slots)[0]


def problems(reader, osc_slots=False):
    return _convert(reader, osc_slots)[1]
