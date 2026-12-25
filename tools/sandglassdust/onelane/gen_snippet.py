# ---------- NOISE, sinus A, sinus B: one Piano Roll lane per track (tools/sandglassdust/onelane/REPORT.md) ----------
# Replaces in gen.py the block from "SINUS = {" down to the end of noise_track (SINUS, SINUS_GHOSTS, SINUS_GHOST_BEATS,
# SINUS_PITCH_LEAD, sinus_graph, NOISE_*, noise_cutoffs, noise_peak, noise_track). The calls in the track loop stay as they are:
#     elif NATIVE and idx==3:      ttl,lanes=noise_track(mc,X,canvas,tr)
#     elif NATIVE and idx in (4,5): ttl,lanes=sinus_graph(idx,tr,mc,canvas,X); strip(idx,tr['vol']*SQ2)
# gen.py names used: track, binding, lane, beat, uid, router_out, strip, STRIPNAMES, T0, T1, SPB, VF, SQ2.
#
# Each track is played by ONE ordinary note lane (pitch, gate, velocity per note, notes as long as they were played), bound to
# three parameters of the track's own canvas. The graph does what the extra lanes did before:
#   Gate In  (Sample and Hold, Gate held at 1: follows its Input)  <- the lane's gate, as an audio signal
#   Note On  (LogicOps OR, threshold 0.99)                          1 from the LAST sample of the control block in which the gate
#            rose to the first sample of the block in which it fell. By then everything the lane wrote with the gate (pitch,
#            velocity) has arrived, also when it was written on the very same instant (Render Audio): it starts the
#            envelope(s) and resets the oscillator phase.
#   Pitch In (Sample and Hold, Gate held at 1)                      <- the lane's pitch, as an audio signal (no smoothing: Sig would
#                                                                      glide 1/30 s). The lane holds a voice's pitch until that voice's
#                                                                      next note, so the release keeps its pitch.
#   the envelope's Peak                                             <- the lane's velocity (EventADSR takes Peak when it starts)
# The envelope's Gate takes Gate In itself, so a note sounds as long as it was written (on average; each end moves to the next
# control-block boundary, at most 64 samples).

SINUS = {
    # times in ms = 10 ** (fader dB / 20), the fader value snapped DOWN to its step (measured, tools/sandglassdust/sinus/REPORT.md).
    # The level is the note's velocity (velocity / 127 = Reaktor's gate level x Level 1).
    4: dict(amp=dict(Attack=1.122018, Decay=7.943282, Sustain=1.0, Release=56.234133),      # A 1.73 -> 1 dB, D 18 dB, S 1, R 35.43 -> 35 dB
            phase=-0.033205),                                                            # Reaktor's mean phase; 0.000786 = zero phase at the onset
    5: dict(amp=dict(Attack=0.630957, Decay=100000.0, Sustain=0.0, Release=865.964323),     # A -3.94 -> -4 dB, D 100 dB, S 0, R 59.84 -> 58.75 dB
            phase=-0.034875,
            penv=dict(Attack=0.1, Decay=100000.0, Sustain=1.0, Release=3651.741273),        # pitch envelope: A -20 dB, D 100 dB, S 1, R 71.65 -> 71.25 dB
            bend=3.0),                                                                   # after note-off the pitch falls towards -3 semitones
}
SINUS_VOICES = 2                  # a note's release rings on under the next one, as Reaktor's voices do (the timeline gives the
                                  # notes the voice free the longest: they alternate)
# sinus B: REAPER plays a 1.4-sample note where each item wraps its loop, 2.909 s after the item's note; Reaktor gives it one
# sample of attack: a quiet note 2.3 semitones under it, in the main note's tail (29 dB under the notes, 2 dB of the tail's level
# over the next 2 s). They are kept as ordinary notes of the lane, visible and deletable: 2 semitones down, velocity 4.6, 1/32 beat.
# (Measured against an exact render: within 0.03 dB over those 2 s; dropping them takes 2.1 dB off there.)
SINUS_KEEP_GHOSTS = True
SINUS_GHOSTS = [m + 2.90859375 for m in (60, 72, 78, 84, 90, 120, 126, 132, 138, 144, 156)]   # project seconds (the items that start on a whole sample)
SINUS_GHOST_PITCH = -2            # semitones from the item's note (Reaktor: -2.32 at its start, falling to -3)
SINUS_GHOST_VELOCITY = 0.035939   # 0..1 = 1000 / (0.630957 ms x 44100): one sample of the attack
SINUS_GHOST_BEATS = 1.0 / 32      # 23 ms: longer than an app frame, so Render Audio sees it too

# The three tracks' latency offset (timeline track menu, shown on the track): Note On starts a note 0..63 samples after the
# block boundary its gate lands on; -0.726 ms (half a block at 44.1 kHz) centres that on the written note. Measured against
# Reaktor's exact timing: per note -33 instead of -26 dB (NOISE), -25 instead of -17 dB (sinus A / B). Read in the source:
# the live scheduler applies it, Render Audio (frame-stepped) does not. 0.0 to leave it out.
ONE_LANE_LATENCY_MS = -0.726

NOISE_RES = 0.73                    # Res fader 0.748031 x 0.98 = 0.7331, snapped by the fader's 0.01 step: the filters get 0.7300 (measured)
NOISE_ATT = 10 ** (7.0 / 20)        # A fader 0.0875 x 80 = 7  -> 2.2387 ms, linear
NOISE_REL = 10 ** (0.0 / 20)        # R fader 0             -> 1 ms time constant, exponential


def one_lane_front(mc, xy, nch, pitch0, row2):
    """Gate In -> Note On, and Pitch In. Returns (gate_in, note_on, pitch_in) node keys.
    xy(i): position of column i of the first row; row2(i): of the second row."""
    n = str(nch)
    gin = mc.add('SC SampleAndHold*', 1, {"N_Chan": n, "Input": [0.0] * nch, "Gate": [1] * nch, "Edge": "0", "expanded": True}, xy(0))
    non = mc.add('SC LogicOps*', 1, {"N_Chan": n, "Operation": 5, "Threshold": [0.99] * nch, "expanded": True}, xy(1))   # OR: In1 > 0.99
    pit = mc.add('SC SampleAndHold*', 2, {"N_Chan": n, "Input": [float(pitch0)] * nch, "Gate": [1] * nch, "Edge": "0", "expanded": True}, row2(0))
    mc.cable(gin, 'Output', non, 'In1')            # In2 stays unconnected (silence)
    return gin, non, pit


def one_lane(ttl, canvas, name, notes, gate_node, pitch_node, vel_node, voices):
    """One ordinary Piano Roll lane: notes = [(start s, end s, pitch, velocity 0..1)] in project seconds.
    Pitch -> pitch_node/Input, Gate -> gate_node/Input, Velocity -> vel_node/Peak; `voices` voices allocated by the timeline."""
    bp = binding('%s::%s/Input' % (canvas, pitch_node), VF, '%d' % int(notes[0][2]))
    bg = binding('%s::%s/Input' % (canvas, gate_node), VF, '0')
    bv = binding('%s::%s/Peak' % (canvas, vel_node), VF, '%.6f' % notes[0][3])
    bp['clampToRange'] = False         # Sample and Hold's Input is -1..1 on its slider; the timeline widens a pitch target to the roll's
                                       # keys anyway (read in the source), this keeps a pitch from ever being clamped to 1
    ttl['bindings'] += [bp, bg, bv]
    ttl['noteGroups'].append({"id": uid('notes'), "name": name, "pitch": bp['id'], "gate": bg['id'], "velocity": bv['id'], "duration": "",
                              "durationDecided": False, "filter": "", "filterDecided": False, "stutter": "", "stutterDecided": False,
                              "expanded": False, "rowHeight": 48.0, "voices": voices})
    pn = [{"durationBeats": (b - a) / SPB, "expression": {}, "mutation": 0.0, "mutationGroup": 0, "pitch": int(p), "probability": 1.0,
           "slide": False, "startBeat": beat(a), "velocity": float(v)} for a, b, p, v in notes]
    lo = min(n['pitch'] for n in pn); hi = max(n['pitch'] for n in pn)
    return lane('PianoRoll', name, bindingIds=[bp['id'], bg['id'], bv['id']], pianoPitchBindingId=bp['id'], pianoGateBindingId=bg['id'],
                pianoVelocityBindingId=bv['id'], pianoNotes=pn, pianoLowPitch=max(0, lo - 6), pianoHighPitch=min(127, hi + 6), pianoSnapToGrid=False)


def song_notes(tr):
    """the track's notes inside the passage, velocity as 0..1 (velocity / 127 exactly)"""
    return sorted((max(a, T0), min(b, T1), int(p), v / 127.0) for a, b, p, v in tr['notes'] if b > T0 and a < T1 and b - a > 1e-3)


# ---------- harmonic_sinus_4_BEND.ens (sinus A / B) as regular SynthDefs ----------
# A sine restarted at phase 0 on every note -> Reaktor's ADSR -> parabolic saturator, L = R; track 5 adds the ensemble's pitch
# envelope (the pitch falls 3 st after note-off). One note lane, two voices.
def sinus_graph(idx, tr, mc, canvas, X):
    S = SINUS[idx]; NV = "2"; two = lambda v: [float(v), float(v)]
    Y = lambda i: (X(i)[0], X(i)[1] + 430.0)
    notes = song_notes(tr)
    if idx == 5 and SINUS_KEEP_GHOSTS:
        main = {round(a, 3): p for a, b, p, v in notes}
        notes += [(g, g + SINUS_GHOST_BEATS * SPB, main[round(g - 2.90859375, 3)] + SINUS_GHOST_PITCH, SINUS_GHOST_VELOCITY)
                  for g in SINUS_GHOSTS if T0 <= g < T1 and round(g - 2.90859375, 3) in main]
        notes.sort()
    gin, non, pit = one_lane_front(mc, X, 2, notes[0][2], Y)
    env = mc.add('SC EventADSR*', 1, {"N_Chan": NV, "Trigger": [0, 0], "Gate": [0, 0], "Attack": two(S['amp']['Attack']),
                                      "Decay": two(S['amp']['Decay']), "Sustain": two(S['amp']['Sustain']),
                                      "Release": two(S['amp']['Release']), "Peak": two(notes[0][3]), "expanded": True}, X(2))
    osc = mc.add('SC SinReset*', 1, {"N_Chan": NV, "Pitch": two(notes[0][2]), "Phase": two(S['phase']), "Fm_in": [0.0, 0.0],
                                     "Reset": [0, 0], "Levels": [0.0, 0.0], "expanded": True}, X(3))
    sat = mc.add('SC ParabolicSaturator*', 1, {"N_Chan": NV, "expanded": True}, X(4))
    mono = mc.add('SC ChannelMapper*', 1, {"N_Chan": NV, "Mapping": [1, 1], "Gaincomp": [0, 0], "expanded": True}, X(5))   # voice 1 + voice 2 on channel 1
    dup = mc.add('SC ChannelDuplicator*', 1, {"N_Chan": NV, "Idx": [0, 0], "expanded": True}, X(6))                        # the sum on L and R
    mc.add('Router ScBus', 1, router_out(), X(7))
    mc.cable(non, 'Out', env, 'Trigger'); mc.cable(gin, 'Output', env, 'Gate')     # starts on Note On, releases where the note ends
    mc.cable(non, 'Out', osc, 'Reset')                                              # phase 0 on the envelope's first sample
    mc.cable(env, 'Out', osc, 'Levels')
    mc.cable(osc, 'Out', sat, 'In'); mc.cable(sat, 'Out', mono, 'In'); mc.cable(mono, 'Out', dup, 'In')
    mc.cable(dup, 'Out', 'Router_ScBus_1', 'Value')
    notes_txt = 'Pitch In = the lane\'s pitch as audio (held through the release until the voice\'s next note).'
    if 'bend' in S:
        penv = mc.add('SC EventADSR*', 2, {"N_Chan": NV, "Trigger": [0, 0], "Gate": [0, 0], "Attack": two(S['penv']['Attack']),
                                           "Decay": two(S['penv']['Decay']), "Sustain": two(S['penv']['Sustain']),
                                           "Release": two(S['penv']['Release']), "Peak": [1.0, 1.0], "expanded": True}, Y(1))
        fall = mc.add('SC Mapper*', 1, {"N_Chan": NV, "Mininput": two(0), "Maxinput": two(1), "Minoutput": two(-S['bend']),
                                        "Maxoutput": two(0), "Iquantize": [0, 0], "expanded": True}, Y(2))               # envelope 0..1 -> -3..0 semitones
        add = mc.add('SC Arithmetic*', 1, {"N_Chan": NV, "Operation": 0, "expanded": True}, Y(3))                           # Addition
        mc.cable(non, 'Out', penv, 'Trigger'); mc.cable(gin, 'Output', penv, 'Gate')
        mc.cable(penv, 'Out', fall, 'In'); mc.cable(pit, 'Output', add, 'In1'); mc.cable(fall, 'Out', add, 'In2')
        mc.cable(add, 'Out', osc, 'Pitch')        # audio cable: pitch = note + 3 (pitch envelope - 1)
        notes_txt = ('Pitch = Pitch In (the lane\'s pitch as audio) plus the pitch envelope: 0 while the note is held, falling towards '
                     '-3 semitones after it ends.')
    else:
        mc.cable(pit, 'Output', osc, 'Pitch')
    mc.comments = [(('One note lane plays this track (pitch, gate, velocity). Gate In = the lane\'s gate as audio. Note On = 1 from the last '
                     'sample of the control block where the gate rose: starts the envelope and restarts the sine at phase 0, when pitch '
                     'and velocity have surely arrived. The envelope releases where the note ends (Gate In). Velocity = envelope Peak. '
                     + notes_txt), X(0)[0], X(0)[1] + 860.0, 1800.0, 150.0)]
    ttl = track(STRIPNAMES[idx], idx, channelSource=osc, channelCanvas=canvas)
    if ONE_LANE_LATENCY_MS: ttl['latencyOffsetMs'] = ONE_LANE_LATENCY_MS
    return ttl, [one_lane(ttl, canvas, tr['name'], notes, gin, pit, env, SINUS_VOICES)]


# ---------- wnoise_cascade.ens (NOISE) as regular SynthDefs ----------
# One mono voice: binary noise x ADSR -> Core 2 pole SVF high pass -> the same as low pass, L = R. The note's pitch sets the two
# cutoffs and the level by the ensemble's own law (below), its velocity the envelope's peak. The noise is Reaktor's register at
# the song position (RegisterNoise): with REAPER's exact note timing the chain is the extras' exact model (-128.6 dB).
#   pitch <= 64: HP 0,                    LP pitch x 127/64, level 0.5 x velocity
#   pitch  > 64: HP (pitch - 64) x 127/64, LP 120,           level 0.25 x velocity
def noise_track(mc, X, canvas, tr, idx=3):
    one = {"N_Chan": "1", "expanded": True}
    Y = lambda i: (X(i)[0], X(i)[1] + 430.0)
    notes = song_notes(tr)
    gin, non, pit = one_lane_front(mc, X, 1, notes[0][2], Y)
    lev = mc.add('SC Mapper*', 1, dict(one, Mininput=[64.0], Maxinput=[64.001], Minoutput=[0.5], Maxoutput=[0.25], Iquantize=[0]), Y(1))    # 0.5, halved above note 64
    mhp = mc.add('SC Mapper*', 2, dict(one, Mininput=[64.0], Maxinput=[128.0], Minoutput=[0.0], Maxoutput=[127.0], Iquantize=[0]), Y(2))   # HP: 0 up to 64, then (p-64) x 127/64
    mlp = mc.add('SC Mapper*', 3, dict(one, Mininput=[0.0], Maxinput=[64.0], Minoutput=[0.0], Maxoutput=[127.0], Iquantize=[0]), Y(3))     # LP: p x 127/64 (127 from 64 up)
    top = mc.add('SC Mapper*', 4, dict(one, Mininput=[64.0], Maxinput=[64.001], Minoutput=[127.0], Maxoutput=[120.0], Iquantize=[0]), Y(4)) # ... at most 120 above note 64
    lpc = mc.add('SC Arithmetic*', 1, dict(one, Operation=6), Y(5))                                                                         # Min
    env = mc.add('SC EventADSR*', 1, dict(one, Trigger=[0], Gate=[0], Attack=[NOISE_ATT], Decay=[100.0], Sustain=[1.0], Release=[NOISE_REL],
                                          Peak=[notes[0][3]]), X(2))
    amp = mc.add('SC Arithmetic*', 2, dict(one, Operation=2), X(3))                                                                         # Multiply
    # Reaktor's noise register at the song position (tools/sandglassdust/extras): REAPER's bursts, the same on every playback.
    # Sync To Transport is the inspector switch that makes it follow the timeline (play, seek, loop). +-1, Levels from the cable.
    noi = mc.add('SC RegisterNoise*', 1, dict(one, Levels=[0.0], Position=0.0, Sync_To_Transport="1"), X(4))
    hp = mc.add('SC CompensatedSVF*', 1, dict(one, Cutp=[0.0], Res=[NOISE_RES], Type=[0]), X(5))        # Type 0 = HP; Cutp from the cable
    lp = mc.add('SC CompensatedSVF*', 2, dict(one, Cutp=[61.5156], Res=[NOISE_RES], Type=[2]), X(6))    # Type 2 = LP; Cutp from the cable
    dup = mc.add('SC ChannelDuplicator*', 1, {"N_Chan": "2", "Idx": [0, 0], "expanded": True}, X(7))    # the ensemble is mono: L = R exactly
    mc.add('Router ScBus', 1, router_out(), X(8))
    for m in (lev, mhp, mlp, top): mc.cable(pit, 'Output', m, 'In')
    mc.cable(mlp, 'Out', lpc, 'In1'); mc.cable(top, 'Out', lpc, 'In2')
    mc.cable(non, 'Out', env, 'Trigger'); mc.cable(gin, 'Output', env, 'Gate')
    mc.cable(env, 'Out', amp, 'In1'); mc.cable(lev, 'Out', amp, 'In2'); mc.cable(amp, 'Out', noi, 'Levels')
    mc.cable(mhp, 'Out', hp, 'Cutp'); mc.cable(lpc, 'Out', lp, 'Cutp')
    mc.cable(noi, 'Out', hp, 'In'); mc.cable(hp, 'Out', lp, 'In'); mc.cable(lp, 'Out', dup, 'In'); mc.cable(dup, 'Out', 'Router_ScBus_1', 'Value')
    mc.comments = [('One note lane plays this track (pitch, gate, velocity). Gate In = the lane\'s gate as audio; Note On = 1 from the last '
                    'sample of the control block where the gate rose: the envelope starts there, when pitch and velocity have surely '
                    'arrived, and releases where the note ends. Velocity = envelope Peak. Pitch In (the lane\'s pitch as audio) sets, by the '
                    'ensemble\'s law: level 0.5 (0.25 above note 64), HP cutoff 0 up to note 64 then (pitch-64) x 127/64, '
                    'LP cutoff pitch x 127/64 but at most 120 above note 64.', X(0)[0], X(0)[1] + 860.0, 1800.0, 150.0)]
    ttl = track(STRIPNAMES[idx], idx, channelSource=env, channelCanvas=canvas)
    if ONE_LANE_LATENCY_MS: ttl['latencyOffsetMs'] = ONE_LANE_LATENCY_MS
    lanes = [one_lane(ttl, canvas, tr['name'], notes, gin, pit, env, 1)]
    strip(idx, tr['vol'] * SQ2)        # as the VST version: the graph's output is the plugin's output level, 1:1
    return ttl, lanes
