# sinus A / sinus B (REAPER tracks 4 and 5): harmonic_sinus_4_BEND as a graph of existing SynthDefs

Everything here is in `/private/tmp/claude-501/s/082639364471/scratchpad/sgd/sinus/`. Nothing was written in the addon, the
app's data folder or git. Statements are measured unless marked *(read in source, not run)* or *(inferred)*.

## Result in one paragraph

Both tracks are reproduced by existing SynthDefs only, with no new or modified SynthDef and no new UGen:
`EventADSR` (envelope) -> `SinReset` (sine, phase reset by the gate) -> `ParabolicSaturator` -> `ChannelMapper` + `ChannelDuplicator`
(the two voices summed on L and R); track 5 adds a second `EventADSR` -> `Mapper` -> `Arithmetic` (+ `Sig`) for the pitch fall.
Fed with the same events, sample for sample, the graph nulls the REAPER stem at **-83.9 dB over the whole 156 s (track 4)** and
**-57.0 dB (track 5, 2 voices; -60.7 dB with 4)**, no gain or time fit. Driven as the app drives it (values on control-block
boundaries), it is as close to the stem as a second Reaktor render is: per note, after time alignment, **-39.4 dB (track 4) and
-45.0 dB (track 5)**, where Reaktor alone against the same stem gives -42.5 and -44.8 dB. Level, harmonics, pitch, envelope times
and the pitch fall are equal within the measurement (table in section 3). What is left is timing that Reaktor itself does not
repeat between two renders.

| | Track 4 "sinus A" | Track 5 "sinus B" |
|---|---|---|
| Exact drive vs REAPER stem, whole passage, no fit | **-83.9 dB** | **-57.0 dB** (66..216 s; 4 voices: -60.7 dB) |
| Level difference, exact drive | +0.001 dB | +0.0003 dB |
| App-style drive vs stem, per note time-aligned | -39.4 dB | -45.0 dB |
| Reaktor alone vs stem, same measure (the floor) | -42.5 dB | -44.8 dB |
| App-style drive vs stem, no alignment at all | -12.5 dB | -15.9 dB |
| Reaktor alone vs stem, no alignment at all | -14.4 dB | -10.7 dB |
| Level difference, app-style drive | +0.032 dB | +0.006 dB |
| Harmonics 3 / 5 / 7 re fundamental (graph = REAPER = Reaktor) | -35.2 / -52.1 / -61.6 dB | -32.5 / -49.4 / -59.0 dB |
| Pitch error of the sustained note | +0.0001 cents (Reaktor -0.004) | -0.011 cents (Reaktor -0.010) |
| Release time constant, graph / REAPER / Reaktor | 56.22 / 56.22 / 56.22 ms | 866.8 / 866.8 / 866.8 ms |

## 1. What the ensemble does

Decoded with ReaktorPatchExtractor (`ens.json`, readable graph in `graph.txt`) and confirmed on Reaktor renders (`e1.py`, `e3.py`,
`e4.py`) and on the stems.

Signal flow of one voice (the instrument is polyphonic; outputs L and R are the sum of the voices):

    Note Pitch + Transpose -> [Harmonic macro, only if its button is on] -> + Pitch env (ADSR x amount - amount)
        -> A/E (to events at the control rate) -> Beating macro (f +- beat/2, back to pitch) -> P of two Sine Sync oscillators (L, R)
    Gate -> Amp env (ADSR x Level) -> A of both oscillators          Gate on -> Snc of both oscillators (phase 0)
    oscillator -> Saturator -> x MONO LFO1 output -> Out L / Out R    (a Scope macro only displays)

- **Oscillator**: Reaktor "Sine Sync", a pure sine (residual of a sine fit: -90 dB), restarted at phase 0 by every note-on.
  Frequency is exactly the MIDI pitch (measured -0.004 cents). No glide.
- **Amp envelope**: Reaktor ADSR, peak = gate level = velocity / 127, times in ms = 10^(dB/20). Linear attack (the level rises by
  peak x 1000 / (t x SR) per sample), decay and release as one-pole decays with coefficient 1 - 1000 / (t x SR) per sample,
  computed in 32-bit floats (measured: the 100 s decay of track 5 runs at 95.0 s, its 3652 ms pitch release at 3658 ms; the
  `EventADSRKernel` UGen does the same arithmetic and gives the same numbers).
- **Saturator**: per voice, y = x (1 - |x| / 8) (limit +-2 at |x| >= 4). At velocity 96 the peak is 0.75591 - 0.75591^2 / 8 = 0.68448
  (stem: 0.68451). It is the only source of harmonics, so they depend on the level: 3rd -35.2 dB at velocity 96, -32.5 dB at 127.
- **Pitch envelope ("BEND")**: a second ADSR on the gate (its gate rounded to 1), output amount x (env - 1): 0 while the note is
  held (sustain 1), falling towards -amount semitones after the note-off. There is no pitch-bend or CC in the MIDI of either
  track (the items hold notes and one all-notes-off, CC 123, at their end); "BEND" is this envelope.
- **Stereo**: the Beating macro detunes L against R by a fader in Hz. In both states the fader (0.0079 Hz) snaps to 0, and
  L = R sample for sample in the stems and in the rig renders. REAPER's pins put L on channels 1+2 and R on 3+4: the four stem
  channels are identical.
- **MONO LFO1**: its amount (id 40) is 0 in both states; the selector then passes the constant 1. Measured: the held level of a
  note is flat (sd 0.00013).
- **Harmonic macro** (keys above 59 play harmonics of a base frequency): its button (id 22) is 0 in both states, the Relay passes
  the plain note pitch.
- **Polyphony**: a new note does not cut the previous one; the earlier note's release rings on under it with its own phase
  (measured: two overlapping notes both sound; a tail continues unchanged through the next onset). The voice count is not in the
  decoded file *(not measured)*.
- **Faders snap down to their step**: three independent cases. Attack 1.73 dB with step 1 plays as 1 dB (measured attack 49.5
  samples = 1.122 ms; 2 dB would be 55.5), release 59.84 dB with step 1.25 plays as 58.75 dB (measured 866 ms; 60 dB would be
  1000 ms), beat 0.0079 Hz with step 0.0133 plays as 0 (L = R).
- **Control rate 400 Hz (110.25 samples)**: the note's pitch passes the A/E module, so it reaches the oscillator at the next
  control tick, 1 to 110 samples after the note-on. Until then the oscillator, already restarted, runs at pitch 0 - amount
  (8.18 Hz on track 4, 6.875 Hz on track 5). Every note does this (150 of 150 in `e4.py`). The effect is a phase offset of the
  whole note between 0 and -0.41 rad at pitch 25 that depends on where the note falls on Reaktor's clock: the REAPER stem and the
  offline rig have different offsets for the same notes. The pitch fall is also stepped by this clock and reaches the oscillator
  21 samples after each tick.

Control values of the two live states (`pcstate.state_records`; value = lo + (hi - lo) x normalised, then snapped down):

| Control (snapshot id) | Range, step | Track 4 | Track 5 |
|---|---|---|---|
| Amp A (13) | -20..100 dB, 1 | 1.73 -> 1 dB = 1.122 ms | -3.94 -> -4 dB = 0.631 ms |
| Amp D (14) | -20..100 dB, 1 | 18 dB = 7.94 ms (no effect: S = 1) | 100 dB = 100 s |
| Amp S (15) | 0..1 | 1.0 | 0.0 |
| Amp R (16) | 0..100 dB, 1.25 | 35.43 -> 35 dB = 56.23 ms | 59.84 -> 58.75 dB = 865.96 ms |
| Level (17) | 0..1 | 1.0 | 1.0 |
| Harmonic on (22) | button | 0 | 0 |
| Pitch env A / D / S / R (23..26) | as above | -20 dB, 100 dB, 1, 71.65 -> 71.25 dB | the same: 0.1 ms, 100 s, 1, 3651.7 ms |
| Pitch env amount (36) | -36..36, 0.5 | 0 | 3.0 semitones |
| Harmonic base / mult / root (31, 32, 33) | | unused (button off) | unused |
| Beat Hz (34), beat x tempo (35) | -1..1 step 0.0133; 0..8 | 0.0079 -> 0; 0 | the same |
| Transpose (37) | 0..12 | 0 | 0 |
| LFO shape (38, 39), amount (40), others (41..49) | | amount 0 | amount 0 |

What the notes are (the rig's note list, checked against the RPP items):

- **Track 4**: 55 notes in 60..216 s, all pitch 25 (34.65 Hz), velocity 96, 0.1906 s long, 0.56 to 0.94 s apart, in two blocks
  (72.75..94.7 s and 120.75..143.3 s). Each is a 190 ms sub-bass hit with a 1.1 ms attack and a 56 ms release.
- **Track 5**: 14 notes, velocity 127, 0.375 s long, 6 s apart: pitch 25 (60, 72, 78, 84, 90, 120, 126, 132, 138 s), 35 (144 s),
  23 (150.008, 156, 162.008 s), 26 (168 s). A note holds at full level, then fades with an 866 ms time constant while its pitch
  falls towards -3 semitones (3.66 s time constant): about 0.72 semitone lower after 1 s.
- **Ghost notes of track 5**: each item is 1.4 samples longer than its MIDI loop, so the loop's note starts again at the item's
  last sample and is cut at once. Reaktor's envelopes get one sample of attack and then release: a note 28.9 dB under the main
  ones (level 0.0359), at pitch - 2.32 semitones falling to - 3, 2.9086 s after each main note. They are in the stem for the 11
  items that start on a whole sample (60, 72, 78, 84, 90, 120, 126, 132, 138, 144, 156 s) and not for the items at 150.008 and
  162.008 s. `tracks.py` lists them as zero-length notes; the graph plays them (below).

## 2. The graphs

Node type = "SC <name>*", N_Chan 2 everywhere: channel = voice. All builds are installed in OceanAudio (EventADSR has builds
for 1, 2 and 18 channels). Every parameter is a 2-value vector unless noted.

### Track 4 "sinus A"

    EventADSR*_1 --Out--> SinReset*_1.Levels (audio cable)
    SinReset*_1 --Out--> ParabolicSaturator*_1 --Out--> ChannelMapper*_1 --Out--> ChannelDuplicator*_1 --Out--> Router ScBus (track output)
    timeline gate lane --> EventADSR*_1.Trigger, EventADSR*_1.Gate, SinReset*_1.Reset

| Node | Parameter | Value | From |
|---|---|---|---|
| EventADSR | Attack | 1.122018 ms | 10^(floor(1.73) / 20) |
| | Decay | 7.943282 ms | 10^(18 / 20); no effect with Sustain 1 |
| | Sustain | 1.0 | id 15 |
| | Release | 56.234133 ms | 10^(35 / 20), 35.43 snapped to the 1.25 step |
| | Peak | 0.755906 | velocity 96 / 127 x Level 1.0 |
| | Trigger, Gate | the gate lane (0 / 1) | |
| SinReset | Pitch | 25 | the note (constant on this track) |
| | Reset | the gate lane | Gate -> Snc |
| | Levels | cable from EventADSR Out | envelope -> oscillator A |
| | Phase | -0.033205 cycles | Reaktor's mean phase, see below (0.000786 = zero phase at the onset) |
| | Fm_in | 0 | |
| ParabolicSaturator | none | | Reaktor Saturator, per voice |
| ChannelMapper | Mapping [1, 1], Gaincomp [0, 0] | | voice 1 + voice 2 on channel 1 (Audio Voice Combiner) |
| ChannelDuplicator | Idx [0, 0] | | the sum on L and R |

Notes: one MultiGate lane with two rows, the notes going to the rows in turn (28 and 27 notes), bound to the three gate
parameters. Two voices because a note's release still sounds when the next note starts 0.56 s later (with one voice the reset
of the phase cuts that tail: the null against the stem drops from -83.9 to -70.8 dB). The strip stays as it is today
(`tr['vol'] * SQ2`): the graph's L and R are the plugin's L and R at the same level.

### Track 5 "sinus B"

The same chain, plus the pitch fall:

    EventADSR*_2 --Out--> Mapper*_1 --Out--> Arithmetic*_1.In2
    Sig*_1 --Out--> Arithmetic*_1.In1          Arithmetic*_1 --Out--> SinReset*_1.Pitch (audio cable)
    timeline gate lane --> EventADSR*_1.Trigger / .Gate, EventADSR*_2.Trigger / .Gate, SinReset*_1.Reset
    timeline curve lane (steps) --> Sig*_1.Value

Voice 1 plays the notes, voice 2 the ghost notes; the difference between them is only the two Peak values.

| Node | Parameter | Value | From |
|---|---|---|---|
| EventADSR 1 (amp) | Attack | 0.630957 ms | 10^(-4 / 20), -3.94 snapped down |
| | Decay | 100000 ms | 10^(100 / 20) |
| | Sustain | 0.0 | id 15 |
| | Release | 865.964323 ms | 10^(58.75 / 20), 59.84 snapped down |
| | Peak | [1.0, 0.035939] | velocity 127 / 127; ghost = one sample of attack = 1000 / (0.630957 x 44100) |
| EventADSR 2 (pitch) | Attack | 0.1 ms | 10^(-20 / 20) |
| | Decay | 100000 ms | 10^(100 / 20) |
| | Sustain | 1.0 | id 25 |
| | Release | 3651.741273 ms | 10^(71.25 / 20), 71.65 snapped down |
| | Peak | [1.0, 0.226757] | the gate rounded to 1; ghost = one sample of attack = 1000 / (0.1 x 44100) |
| Mapper | Mininput 0, Maxinput 1, Minoutput -3, Maxoutput 0, Iquantize 0 | | amount x (env - 1), amount = 3.0 |
| Sig | Value | the note's pitch, written 0.375 s before the note | Note Pitch |
| Arithmetic | Operation 0 (Addition) | | Note Pitch + Pitch env |
| SinReset | Pitch | cable from Arithmetic Out | |
| | Reset, Levels, Fm_in | as track 4 | |
| | Phase | -0.034875 cycles | Reaktor's mean phase with the oscillator at pitch -3 before the tick |
| ParabolicSaturator, ChannelMapper, ChannelDuplicator | as track 4 | | |

Notes: MultiGate lane with two rows: row 1 the 14 notes, row 2 the 11 ghost notes (any short length: one control block and
7.3 ms measure the same). Pitch: a step curve on `Sig` Value, changing 0.375 s before the note that has a new pitch (three
changes: 35 before 144 s, 23 before 150.008 s, 26 before 168 s); it sets both voices. Track fader 0.69288 in the strip, as today.

### Why these choices (each one measured)

- **Gate lane bound to the parameters directly, not through a Router.** `SinReset` must restart in the control block in which
  `EventADSR` starts. A generic SynthDef node registers every parameter as a timestamped target and the timeline sends a discrete
  lane's value to each of its bindings for the same instant *(read in source: scSynthdef.cpp "Timestamped path",
  ofxOceanodeTimelineEvaluation.cpp MultiGate branch; not run in the app)*. A Router's Value is not such a target.
- **Peak is a constant per voice, not the velocity of each note.** Written together with the gate, a new Peak is not taken: the
  control ramps over the block and the envelope reads it at the first sample (measured: 0.2 -> 0.7559 written with the gate gave
  0.2087). Both tracks have one velocity. For per-note velocities Peak would have to be written at least a block earlier.
- **The pitch of track 5 is written before the note.** `Sig` lags a value by 1/30 s. Written at the note-on, the four notes that
  change pitch glide into place (measured: worst note -2.6 dB residual). 0.05 s ahead is already enough (same numbers as 0.25 s).
  On track 4 the pitch never changes.
- **Phase.** In Reaktor the oscillation of every note is late by 0..84 samples (pitch 25), 42 on average, because of its control
  clock. Phase = (f_pre x 56.6 - f x 55.6) / 44100 cycles (f = 34.648 Hz, f_pre = 8.176 Hz on track 4 and 6.875 Hz on track 5)
  puts the graph at the mean. Against the stem with no alignment this gives -12.5 dB instead of -7.5 dB with zero phase
  (track 4) and -15.9 instead of -8.9 dB (track 5). The value is computed for pitch 25; for the one note at pitch 35 the mean
  would be -0.066 cycles *(computed, not measured apart)*.
- **Ghost as a second voice with its own Peak**, not as a very short gate: a gate cannot be shorter than a control block in the
  app, and with the Peak values the envelope reaches exactly Reaktor's one-sample level, also when the voice is used again.

## 3. Proof

Scripts: `final.sh` runs all of it and writes `results.txt` (about 3 minutes). Renders are 44.1 kHz float, scsynth -N with the
builds installed in the app (`defs_inst/`, copied from the app's Synthdefs folder) and the app's UGen extensions. The source
builds compiled from the repo (`compile.sh`, `run.scd` -> `defs_src/`) give the same numbers (-83.93 dB, -56.98 dB); all are
byte-identical to the installed ones except SinReset, whose installed build is older (no Voice Mode controls) and sounds the same.

References: `ref2/sgd_04_sinus.wav`, `ref2/sgd_05_sinus.wav` (REAPER, track 5 divided by its fader 0.69288), and Reaktor alone
through the offline rig with each track's saved state and notes: `rkref4.wav`, `rkref5.wav` (`refs.py`).

### 3a. Exact drive: is the graph's sound Reaktor's sound?

The graph is fed Gate and Pitch as audio signals (cabled into the same parameters) that carry what Reaktor received in REAPER's
render: each note-on and note-off at REAPER's sample (`fit4.py`, `fit5.py`, `fit5b.py`: found on the stem, within +-1 sample of the
project's times), the pitch at 0 - amount until Reaktor's control tick (the ticks found on the stems lie on one 110.25-sample grid for
both tracks, the first item of track 5 aside), for track 5 the pitch fall stepped at the ticks and 21 samples late. These are facts of the timing,
not of the sound; every sound parameter is the table of section 2. The comparison is sample by sample over the whole passage,
no gain and no time fit (`t4b.py`, `t5a.py`).

| | Residual re stem | Level difference | Peak graph / stem |
|---|---|---|---|
| Track 4, 2 voices, 60..216 s (55 notes) | **-83.93 dB** (every note -83.9; worst sample error 6.4e-5) | +0.001 dB | 0.68451 / 0.68451 |
| Track 4, 1 voice | -70.79 dB | +0.002 dB | 0.68448 / 0.68451 |
| Track 5, 2 voices, 66..216 s | **-56.98 dB** | +0.0003 dB | 0.87580 / 0.87629 |
| Track 5, 4 voices (two graphs in turn), 66..216 s | **-60.72 dB** | +0.0006 dB | 0.87629 / 0.87629 |

Track 5 by part of a note, 4 voices: attack -82..-84 dB, hold -83..-84 dB, first half second of the release -77 dB, the rest of
the release -64 dB, the ghost notes -45..-54 dB of what sounds in their window (the main note's tail included). With 2 voices
a voice's old tail (-56 dB) is cut when the voice starts again: that is the difference between -57.0 and -60.7 dB.

What each Reaktor timing detail is worth on track 5 (2 voices, 66..216 s): all of it reproduced -57.0 dB; pitch fall continuous
instead of stepped at the ticks -41.9 dB; no control tick at all (pitch right at the note-on, zero phase) -13.6 dB. On track 4 without the
tick: -18.5 dB with Phase at Reaktor's mean, -11.5 dB with zero phase. So the control clock is the whole difference between a
plain render of the graph and a given Reaktor render, and it is the same size as the difference between two Reaktor renders
(next table).

Track 5, 60..66 s is left out of these numbers: at the render start the stem is silent for 38 samples and the first note is then
already running, which no note position reproduces (best fit -26 dB). It is a property of that REAPER render *(inferred: the
same note in the rig render starts normally)*. With it the whole-passage figure is -34.5 dB.

### 3b. App-style drive: what the preset will do

Gates as control values on control-block boundaries (64 samples), the pitch right at the note-on, `Sig` written 0.25 s ahead,
ghost gate one block, Phase at Reaktor's mean (`kmode.py` -> `k4.wav`, `k5.wav`; comparison `cmpall.py`, `envm.py`, `bendm.py`).
"Per note time-aligned" = the graph's note shifted by the whole number of samples that fits best, residual over the note and
its release. The third column is the same measure between two Reaktor renders: nothing can score better than it.

| Track 4 | graph vs REAPER stem | graph vs Reaktor alone | Reaktor alone vs REAPER stem |
|---|---|---|---|
| Overall rms difference | +0.032 dB | +0.030 dB | +0.003 dB |
| Peak | 0.68451 / 0.68451 | 0.68451 / 0.68451 | 0.68451 / 0.68451 |
| Residual, no alignment | -12.5 dB | -13.6 dB | -14.4 dB |
| Per note time-aligned, mean (worst) | -39.4 dB (-32.5) | -39.8 dB (-33.2) | -42.5 dB (-39.3) |
| The same, steady part only, mean (worst) | -59.0 dB (-52.4) | -60.9 dB (-55.5) | -57.7 dB (-51.2) |
| Shift used, min / median / max | -17 / 34 / 95 samples | -24 / 38 / 88 | -54 / 30 / 31 |

| Track 5 (66..216 s) | graph vs REAPER stem | graph vs Reaktor alone | Reaktor alone vs REAPER stem |
|---|---|---|---|
| Overall rms difference | +0.006 dB | +0.012 dB | -0.005 dB |
| Peak | 0.87589 / 0.87629 | 0.87589 / 0.87641 | 0.87641 / 0.87629 |
| Residual, no alignment | -15.9 dB | -8.1 dB | -10.7 dB |
| Per note time-aligned, mean (worst) | -45.0 dB (-42.0) | -41.9 dB (-40.7) | -44.8 dB (-40.4) |
| The same, steady part only, mean (worst) | -52.0 dB (-46.0) | -53.1 dB (-46.9) | -61.3 dB (-42.0) |

Per note measurements, steady part (sine fit of the wave with the saturator undone; harmonics by least squares on the output):

| | Amplitude before the saturator | Cents | H1 | H2 | H3 | H4 | H5 | H7 |
|---|---|---|---|---|---|---|---|---|
| Track 4 graph | 0.75583 | +0.0001 (sd 0.003) | -3.16 dBFS | -102 | -35.2 | -108 | -52.1 | -61.6 |
| Track 4 REAPER | 0.75579 | -0.0042 (sd 0.001) | -3.16 | -94 | -35.2 | -106 | -52.1 | -61.6 |
| Track 4 Reaktor | 0.75579 | -0.0042 (sd 0.001) | -3.16 | -94 | -35.2 | -106 | -52.1 | -61.6 |
| Track 5 graph | 0.99800 | -0.011 (sd 0.012) | -0.99 | -91 | -32.5 | -97 | -49.4 | -59.0 |
| Track 5 REAPER | 0.99803 | -0.010 (sd 0.022) | -0.99 | -87 | -32.5 | -96 | -49.4 | -58.9 |
| Track 5 Reaktor | 0.99804 | -0.010 (sd 0.021) | -0.99 | -87 | -32.5 | -94 | -49.4 | -58.9 |

(H2..H7 in dB re H1. Even harmonics are the floor of the fit on these short notes.)

Envelope:

- **Attack.** Reaktor: linear, 49.5 samples on track 4 (level 0.01527 x (k + 1) at sample k after the note-on, measured on the
  first samples of a note), 28 samples on track 5. The graph has the same law and values; the proof is the onset window of the
  exact drive: -87.5 dB over the first 300 samples of every note of track 4 (hold -84.4 dB, release -81.8 dB), -82..-84 dB over
  the first 2000 samples of the notes of track 5.
- **Release time constant.** Track 4: 56.22 ms on graph, REAPER and Reaktor (sd 0.00 over the notes). Track 5: 866.8 ms on all
  three.
- **Pitch fall of track 5**, pitch at 0.1 / 0.25 / 0.5 / 1.0 / 1.5 / 2.0 s after the note-off, mean of 8 notes:
  graph 24.9236 / 24.8064 / 24.6151 / 24.2820 / 23.9894 / 23.7158; REAPER 24.9231 / 24.8083 / 24.6163 / 24.2835 / 23.9893 / 23.7161;
  Reaktor 24.9226 / 24.8091 / 24.6162 / 24.2840 / 23.9906 / 23.7145. Graph minus REAPER: +0.06, -0.19, -0.12, -0.15, +0.02, -0.02
  cents; Reaktor alone minus REAPER is the same size (-0.16 .. +0.13 cents), so this is the precision of the measure.
- **Hold of track 5** (decay 100 s towards sustain 0): level 0.9980 on all three.

Phase behaviour:

- Reaktor restarts the oscillator at phase 0 on every note-on, but the oscillation is then late by the control tick: the zero
  phase of the sustained sine, extrapolated back, falls 18 to 82 samples after the note-on in the REAPER stem of track 4 (four
  values that repeat with the loop: 18.1, 39.7, 59.4 / 60.1, 80.7), 8 to 72 in the rig render of the same notes.
- The graph restarts at the gate, at a fixed phase: with Phase -0.0332 its zero phase is 42 samples after its own gate for every
  note. In the app-style render the gate itself is 0..63 samples early (block boundary), so against REAPER's note-on the
  zero phase falls at -18..+36 samples.
- L and R are identical sample for sample in the graph, as in Reaktor.

### 3c. What still differs, and why

1. **Reaktor's control clock** (0..2.5 ms of pitch delay at every note-on, 0..0.41 rad of phase at pitch 25). It depends on the
   sample at which Reaktor started: the stem and the rig disagree by it (-14.4 / -10.7 dB with no alignment). The graph has the
   mean. Not reproduced, on purpose; with it reproduced the null is -83.9 / -57.0 dB (3a).
2. **Gate timing in the app**: a value takes effect at a control-block boundary (up to 1.45 ms at 44.1 kHz), and a gate-off acts
   at the end of its block because the control ramps down over it (measured: release starts 7..61 samples after REAPER's
   note-off in `k4.wav`). In my app-style render the notes are therefore 0..127 samples longer than REAPER's: the +0.032 dB of
   track 4. How the app's timeline rounds its instants was not run *(not measured)*.
3. **Pitch fall stepped at 400 Hz in Reaktor**, continuous in the graph and about 76 samples (1.7 ms) ahead of Reaktor's: under
   0.2 cents at any time.
4. **Ghost notes**: the graph's reaches its level in 28 samples instead of 1 and holds it for the gate's length before the
   release. No measurable difference between a ghost gate of one block and of 7.3 ms.
5. **Two voices**: on track 5 the tail of a note 6 s earlier (-56 dB) is cut when its voice starts again. Four voices remove it.
6. **Pitch 35 on track 5** (one note and its ghost): fitted less well in the exact drive (-48..-56 dB after its attack, where the notes at pitch 25 give -64..-84 dB); I did not find which timing detail is off *(open)*.
7. **Not run in the app.** All of this is offline, with the messages the app sends for cables (`_sel`, `/n_mapan`) and values.

### 3d. Would a new or modified SynthDef close a gap?

No. The exact-drive nulls show the three DSP pieces (envelope law in 32-bit floats, phase-reset sine, saturator) are already
Reaktor's, to -84 dB. Everything left is timing of the control values, which a SynthDef change would not move, except one
convenience: a `Sig` (or `SinReset` Pitch) without the 1/30 s lag would let the pitch be written at the note-on instead of
ahead of it. It changes no number here (writing the pitch 0.05 s or more ahead measures the same), so it is not worth a change.

## 4. Snippet for the generator (not applied)

File: `gen_snippet.py` (below). `snippet_dryrun.py` runs it with stand-ins for gen.py's helpers and prints the nodes, cables,
bindings and lanes: 6 nodes / 5 cables / 3 gate bindings for track 4 (rows of 28 and 27 notes), 10 nodes / 9 cables / 5 gate
bindings + the pitch curve for track 5 (rows of 14 notes and 11 ghosts; pitch steps at 143.625, 149.635, 167.63 s), no two
nodes at the same position.

```python
#   elif idx in (4,5):
#       ttl,lanes=sinus_graph(idx,tr,mc,canvas,X); strip(idx,tr['vol']*SQ2)       # the graph's output = the plugin's L/R: same strip as before
SINUS = {
    # times in ms = 10 ** (fader dB / 20), the fader value snapped DOWN to its step (measured)
    4: dict(amp=dict(Attack=1.122018, Decay=7.943282, Sustain=1.0, Release=56.234133),      # A 1.73 -> 1 dB, D 18 dB, S 1, R 35.43 -> 35 dB
            peak=[0.755906, 0.755906],                                                   # velocity 96 / 127 (every note of the track) x Level 1
            phase=-0.033205),                                                            # Reaktor's mean phase; 0.000786 = zero phase at the onset
    5: dict(amp=dict(Attack=0.630957, Decay=100000.0, Sustain=0.0, Release=865.964323),     # A -3.94 -> -4 dB, D 100 dB, S 0, R 59.84 -> 58.75 dB
            peak=[1.0, 0.035939],                                                        # voice 1 = notes (velocity 127); voice 2 = ghost notes
            phase=-0.034875,
            penv=dict(Attack=0.1, Decay=100000.0, Sustain=1.0, Release=3651.741273),        # pitch envelope: A -20 dB, D 100 dB, S 1, R 71.65 -> 71.25 dB
            ppeak=[1.0, 0.226757],                                                       # ghost: one sample of the 0.1 ms attack
            bend=3.0),                                                                   # Pitch env amount, semitones
}
SINUS_GHOSTS = [m + 2.90859375 for m in (60, 72, 78, 84, 90, 120, 126, 132, 138, 144, 156)]   # project seconds
SINUS_GHOST_BEATS = 0.01          # gate length of a ghost note
SINUS_PITCH_LEAD = 0.375          # s: the pitch is written this long before its note (Sig lags a value by 1/30 s)

def sinus_graph(idx, tr, mc, canvas, X):
    S = SINUS[idx]; NV = "2"; two = lambda v: [float(v), float(v)]
    env = mc.add('SC EventADSR*', 1, {"N_Chan": NV, "Trigger": [0, 0], "Gate": [0, 0], "Attack": two(S['amp']['Attack']),
                                      "Decay": two(S['amp']['Decay']), "Sustain": two(S['amp']['Sustain']),
                                      "Release": two(S['amp']['Release']), "Peak": S['peak'], "expanded": True}, X(0))
    osc = mc.add('SC SinReset*', 1, {"N_Chan": NV, "Pitch": [25.0, 25.0], "Phase": two(S['phase']), "Fm_in": [0.0, 0.0],
                                     "Reset": [0, 0], "Levels": [0.0, 0.0], "expanded": True}, X(2))
    sat = mc.add('SC ParabolicSaturator*', 1, {"N_Chan": NV, "expanded": True}, X(3))
    mono = mc.add('SC ChannelMapper*', 1, {"N_Chan": NV, "Mapping": [1, 1], "Gaincomp": [0, 0], "expanded": True}, X(4))
    dup = mc.add('SC ChannelDuplicator*', 1, {"N_Chan": NV, "Idx": [0, 0], "expanded": True}, X(5))
    mc.add('Router ScBus', 1, router_out(), X(6))
    mc.cable(env, 'Out', osc, 'Levels')
    mc.cable(osc, 'Out', sat, 'In'); mc.cable(sat, 'Out', mono, 'In'); mc.cable(mono, 'Out', dup, 'In')
    mc.cable(dup, 'Out', 'Router_ScBus_1', 'Value')
    gate_targets = [(env, 'Trigger'), (env, 'Gate'), (osc, 'Reset')]
    sig = None
    if 'bend' in S:
        Y = lambda i: (X(i)[0], X(i)[1] + 260.0)
        penv = mc.add('SC EventADSR*', 2, {"N_Chan": NV, "Trigger": [0, 0], "Gate": [0, 0], "Attack": two(S['penv']['Attack']),
                                           "Decay": two(S['penv']['Decay']), "Sustain": two(S['penv']['Sustain']),
                                           "Release": two(S['penv']['Release']), "Peak": S['ppeak'], "expanded": True}, Y(0))
        fall = mc.add('SC Mapper*', 1, {"N_Chan": NV, "Mininput": two(0), "Maxinput": two(1), "Minoutput": two(-S['bend']),
                                        "Maxoutput": two(0), "Iquantize": [0, 0], "expanded": True}, Y(1))
        sig = mc.add('SC Sig*', 1, {"N_Chan": NV, "Value": [25.0, 25.0], "expanded": True}, (X(0)[0], X(0)[1] + 520.0))
        add = mc.add('SC Arithmetic*', 1, {"N_Chan": NV, "Operation": 0, "expanded": True}, Y(2))
        mc.cable(penv, 'Out', fall, 'In'); mc.cable(sig, 'Out', add, 'In1'); mc.cable(fall, 'Out', add, 'In2')
        mc.cable(add, 'Out', osc, 'Pitch')
        gate_targets += [(penv, 'Trigger'), (penv, 'Gate')]

    ttl = track(STRIPNAMES[idx], idx, channelSource=osc, channelCanvas=canvas)
    binds = [binding('%s::%s/%s' % (canvas, node, par), VI, '0') for node, par in gate_targets]
    ttl['bindings'] += binds
    notes = sorted((a, b, p) for a, b, p, v in tr['notes'] if b - a > 1e-3 and b > T0 and a < T1)
    blk = lambda a, b: {"startBeat": beat(max(a, T0)), "durationBeats": (min(b, T1) - max(a, T0)) / SPB, "velocity": 1.0}
    if idx == 4:
        rows = [[blk(a, b) for k, (a, b, p) in enumerate(notes) if k % 2 == r] for r in (0, 1)]
    else:
        rows = [[blk(a, b) for a, b, p in notes],
                [{"startBeat": beat(g), "durationBeats": SINUS_GHOST_BEATS, "velocity": 1.0} for g in SINUS_GHOSTS if T0 <= g < T1]]
    lanes = [lane('MultiGate', 'notes', bindingIds=[b['id'] for b in binds], multiGateRows=rows, multiRowCount=2)]
    if sig is not None:
        ts = np.array([a for a, b, p in notes]); ps = np.array([float(p) for a, b, p in notes])
        ahead = lambda t: ps[np.clip(np.searchsorted(ts, np.asarray(t, float) + SINUS_PITCH_LEAD, side='right') - 1, 0, len(ps) - 1)]
        lanes.append(fn_curve(ttl, canvas, sig, 'Value', ahead, 0.0, 127.0))
    return ttl, lanes
```

Things the snippet relies on that I read in the sources and did not run in the app: a MultiGate lane writes row i to component
i of every binding in `bindingIds` (ofxOceanodeTimelineEvaluation.cpp); those bindings on generic SynthDef parameters go out
timestamped (scSynthdef.cpp); a curve bound to a vector parameter sets all its components. The note at 60.0 s starts on beat 0:
`Sig` and `SinReset` already hold pitch 25 in their node files.

## Files

| File | What |
|---|---|
| `REPORT.md`, `results.txt` | this report; the console output of `final.sh` |
| `gen_snippet.py`, `snippet_dryrun.py` | the snippet and its dry run |
| `sc.py` | the graph as scsynth -N messages (`graph`, `params` from the state, audio or control drive) |
| `t4b.py`, `t5a.py` | exact drive against the stems; `fit4.py` -> `fit4.json`, `fit5.py` + `fit5b.py` -> `fit5b.json`: REAPER's event samples |
| `kmode.py`, `cmpall.py`, `envm.py`, `bendm.py` | app-style drive and the comparisons |
| `rk.py`, `refs.py` | Reaktor alone through the rig; `e1.py`, `e3.py`, `e4.py` the probes of section 1; `rkmodel.py` a numpy model of the voice |
| `ens.json`, `graph.txt`, `graph.py` | the decoded ensemble |
| `k4.wav`, `k5.wav` | the graph, app-style, 2 channels, 0.5 s lead (before the track fader) |
| `t4b.wav`, `t5a.wav` | the graph, exact drive |
| `rkref4.wav`, `rkref5.wav` | Reaktor alone, notes at REAPER's samples |
| `defs_inst/`, `defs_src/`, `src_out/` | installed builds used, and the builds compiled from the repo sources |

The disk was full during this work (926 GB volume, 267 MB free at one point; a render of mine failed with "No space left on
device"). I deleted my own 110 MB drive buffers and intermediate renders (they are rebuilt by the scripts and removed after
each render now); my folder is 330 MB. About 1.8 GB were free when I finished.
