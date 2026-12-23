# NOISE track (REAPER track 3, `wnoise_cascade.ens`) as a graph of existing SynthDefs

Everything here is in `/private/tmp/claude-501/s/082639364471/scratchpad/sgd/noise/` (called `noise/` below).
Nothing was written in the addon repo or in the app's data folder; the compiled SynthDefs used are copies
of the app's installed builds (`noise/defs/`). Statements are measurements unless marked **(inferred)**.

## Summary

- The ensemble is one mono voice: binary noise (±0.5) × ADSR → 2-pole SV high-pass → 2-pole SV low-pass, the
  same signal on L and R. It is reproduced by **5 installed SynthDefs, no new one and no modification**:
  `EventADSR` → `Noise` (type Clip, Levels on the envelope cable) → `CompensatedSVF` (HP) → `CompensatedSVF` (LP) →
  `ChannelDuplicator`.
- **Everything except the noise's own random sequence is exact.** Fed with Reaktor's noise sequence in place
  of the Noise node, the same EventADSR / CompensatedSVF chain × the track fader nulls against REAPER's stem
  `ref2/sgd_03_NOISE.wav` to **96.8 dB below the stem over the whole 156 s** (per note 93.4 .. 104.6 dB), L = R.
- With its own Noise node the graph is the same random process with another draw of the noise: expected
  level per note type and per band within **±0.13 dB** of Reaktor's (300 renders against 300 draws of
  Reaktor's process; one exception 51 dB or more under the note, below), same note-to-note spread, long steady notes
  within ±0.11 dB in all 9 bands, the stem's ten notes between the 4th and 84th percentile of the graph's
  own distribution.
- What cannot be matched with existing SynthDefs: the **actual samples** of each burst. Reaktor's Noise
  module is a 32-bit shift register started at render start, so REAPER renders the same ten bursts every
  time; the graph draws new ones each time (a burst's level moves by 0.5 dB sd, 1.3 .. 1.6 dB sd in the bands
  under 120 Hz, exactly as Reaktor's would with another start). Closing that needs a small new noise
  generator (section 5).

## 1. What the ensemble does

Decoded with the patch extractor (`noise/ens.json`); every item below was then measured on Reaktor renders.

**Signal flow** (one instrument, 41 modules, 4 Core cells, no snapshots):

```
Note Pitch ─ Separator (threshold 64) ─┬ low  (pitch <= 64): HP P = 0            LP P = pitch x 127/64     gate x 1
                                       └ high (pitch  > 64): HP P = (pitch-64) x 127/64   LP P = 120      gate x 0.5
Gate (velocity/127) x (1 or 0.5) ─ ADSR ─ A input of two Noise modules
Noise 1 ─ Core "2 Pole SV C" (HP out) ─ Core "2 Pole SV C" (LP out) ─ voice combiner ─ Out L
Noise 2 ─ Core "2 Pole SV C" (HP out) ─ Core "2 Pole SV C" (LP out) ─ voice combiner ─ Out R
```

The "cascade" is high-pass then low-pass, both with the same resonance. There is no other stage.

**Controls in the track's state** (`presets/3_fx2.vstpreset`, read with `pcstate.state_records`):

| id | control | range | state (normalised) | value | what the DSP gets |
|---|---|---|---|---|---|
| 2 | Res | 0 .. 0.98, step 0.01 | 0.748031 | 0.7331 | **0.7300** (the fader snaps to its step; measured, see 3.4) |
| 7 | A | 0 .. 80 | 0.0875 | 7 | attack 10^(7/20) = **2.2387 ms**, linear |
| 8 | D | 0 .. 80 | 0.5 | 40 | decay 100 ms (never heard: sustain is 1) |
| 9 | S | 0 .. 1 | 1.0 | 1 | sustain = peak |
| 10 | R | 0 .. 80 | 0.0 | 0 | release 10^(0/20) = **1 ms** time constant, exponential |

**Noise** (found by inverse-filtering Reaktor's output; `seq.py`, `lfsr.py`, `logs/sequence.txt`, `logs/lfsr.txt`):

- the Noise module puts out only two values, **+0.5 x A and -0.5 x A** (binary noise, not uniform);
- the signs are a 32-bit linear feedback shift register: `b[n] = b[n-19] xor b[n-27] xor b[n-32]`, true on
  6 921 463 of 6 921 463 recovered samples; fair and white (P(+) = 0.4994, lag 1..5 correlation < 0.0015,
  flat within 0.15 dB in every band);
- it runs freely from the plugin's start and does not look at the notes (a note moved by 0.5 s gets the
  samples that were at its new place); both Noise modules give the same sequence, so **L = R exactly**
  (max |L-R| = 0 in the rig render and between the stem's channels);
- in REAPER's stem the register's count is the stem's sample index (render start at 60 s = count 0): the
  stem's signs are the rig's sequence 22 050 samples (the rig's 0.5 s lead) further on, 6000 of 6000. That is
  why the stem nulls between two REAPER renders, and why a render from the rig does not null against it
  (+2.8 dB residual: the notes fall on other parts of the sequence).

**A note:**

- *pitch*: only sets the two cutoffs (table above); note 64 goes to the low branch (measured). Reaktor's
  pitch-to-frequency approximation moves the cutoffs by up to 0.05 semitone from the arithmetic; the fitted
  values for the song's four notes are in section 2;
- *velocity*: amplitude = velocity/127 (x 0.5 above note 64), linear (the model with that law nulls at velocities 12, 60, 100, 115 and 127);
- *envelope*: attack is a straight ramp of peak/98.727 per sample, first step on the note-on sample;
  release multiplies by 0.97732 = 1 - 1000/(1 ms x 44100) per sample from the note-off sample. This is the
  `EventADSRKernel` law exactly, also at three other A/D/S/R settings patched into the state (3.4);
- *voices*: it behaves as one voice. A note-on changes the cutoffs of the filters that are still ringing from
  the note before (against the stem the one-voice model nulls the notes at 86.8125 s and 134.8213 s to 97.5 dB,
  a two-voice model to 28.0 and 33.5 dB);
- *pitch bend*: none. Centre, +max, -max and +10 % bend sent before a note change nothing (the fitted LP
  cutoff stays 61.5458 in all five cases, `logs/pitchbend.txt`).

**The MIDI tool** (`ix/MIDI_Tool II`, sliders `0 0 127 0 127 0 100 0 0 127 0 10 1 0 0`): input any channel, all
notes, velocity scaling 100 %, random velocity 0, transpose 0, **random pitch 10 %**, pitch reset yes. It passes
every note unchanged and puts a random pitch-bend message before each note-on and note-off (its bend centre
is written as 16384, so the message's MSB is 64 ± 6). Reaktor ignores bend here, and the stem nulls with a model
that has none, so the tool has no audible effect. The track model's notes (`tracks.py`, 10 notes in
60 .. 216 s: 31/127, 30/115 x4, 120/12 x2, 28/127 x2, all 187.5 ms) are the item's notes without the tool, which
is therefore right. In the stem the notes start at round((t - 60) x 44100) (one starts a sample earlier) and
last 8268 or 8269 samples (`stem_notes.json`).

## 2. The graph

All mono (`N_Chan` 1) except the last node. Installed builds used: `EventADSR1`, `Noise1`, `CompensatedSVF1`,
`ChannelDuplicator2` (and `LinearGain1` only in the null test).

| # | node | parameters | from Reaktor |
|---|---|---|---|
| 1 | `SC EventADSR*` | Attack **2.2387** ms, Decay 100 ms, Sustain **1**, Release **1** ms; Gate, Trigger and Peak from the notes | A, D, R = 10^(fader/20) ms; S as is |
| 2 | `SC Noise*` | Type **Clip** (4); `Levels` = audio cable from 1 | binary ±1 noise; the module's 0.5 is in Peak |
| 3 | `SC CompensatedSVF*` | Type **0** (HP), Res **0.73**, Cutp per note | first "2 Pole SV C", HP output |
| 4 | `SC CompensatedSVF*` | Type **2** (LP), Res **0.73**, Cutp per note | second "2 Pole SV C", LP output |
| 5 | `SC ChannelDuplicator*` (`N_Chan` 2) | Idx **[0, 0]** | the same signal on L and R |

Cables: 1 Out → 2 Levels; 2 Out → 3 In; 3 Out → 4 In; 4 Out → 5 In; 5 Out → the track's output router.

`CompensatedSVF` is the same Core cell (decoded here: input FIR (x + x[n-1])/4, w clipped at 1.9, damping
2(1 - Res) with the same warp); `EventADSR` is the same envelope law. Neither needed any change.

**Per note** (three values; `notes_exact.json` has them per note):

| note | Peak = 0.5 x (0.5 if pitch > 64) x vel/127 | HP Cutp | LP Cutp | (arithmetic HP / LP) |
|---|---|---|---|---|
| 31, vel 127 | 0.50000 | 0.0040 | 61.5458 | 0 / 61.5156 |
| 30, vel 115 | 0.45276 | 0.0040 | 59.5216 | 0 / 59.5313 |
| 28, vel 127 | 0.50000 | 0.0035 | 55.5230 | 0 / 55.5625 |
| 120, vel 12 | 0.02362 | 111.1714 | 119.9973 | 111.125 / 120 |

The Cutp values are fitted on Reaktor (the model then nulls to -92 .. -125 dB per note; with the arithmetic
values -35 .. -66 dB, which is 0.05 semitone and inaudible, but the measured ones cost nothing).

**How the notes drive it:**

- `Gate` and `Trigger` of the EventADSR: both 1 for the note's length, both on the same instant (the kernel
  starts the attack on the trigger's edge and releases when the gate is 0; a trigger that arrives a control
  block before its gate is lost);
- `Peak`, HP `Cutp`, LP `Cutp`: the note's values, held until the next note. **Peak must be in place at least
  one control block (1.45 ms) before the gate**: a parameter reaches the kernel through `K2A`, which glides
  over the block, so on the trigger sample a Peak sent on the same instant still reads as the old value
  (measured: notes came out 36 dB low / 25 dB high that way). The cutoffs should also be there before the gate
  (set in the gate's own block, their glide overlaps the attack: +3 .. +11 dB above 1 kHz on a low note that
  follows the high one, 40 dB under the note). The snippet puts all three 40 ms before each note;
- with a control-rate gate the node's release starts 64 samples after the gate falls (measured, `logs/gate_timing.txt`):
  the snippet ends each gate one block early. Uncompensated it is +0.03 dB per note.

**Gains:** the graph's output equals the plugin's output (same level, sample for sample in the null test), so the
mixer strip keeps the VST version's level: track volume 2.3698 x 1.4142 as `gen.py` does for this branch.

## 3. Proof

Rig: Reaktor through scsynth NRT + VSTPlugin (`rk.py`), the graph through scsynth NRT with the installed
SynthDef builds (`sc.py`). Passage 60 .. 216 s, the track's 10 notes, saved state.

### 3.1 The SynthDef chain against REAPER's stem, sample for sample (`t13.py`, `logs/stem_null.txt`)

The Noise node is replaced by a buffer holding the shift-register sequence **generated from its recurrence**
(count 0 at 60 s; nothing fitted per sample) and multiplied by the envelope in a `LinearGain1`; the note data
is fed sample-accurately as audio signals; the rest is the graph: `EventADSR1` → `CompensatedSVF1` HP →
`CompensatedSVF1` LP → `ChannelDuplicator2`, x 2.36982 (track fader).

| | level | residual below the stem |
|---|---|---|
| REAPER stem, 156 s | -33.82 dB | |
| SynthDef chain x fader | -33.82 dB | **96.8 dB** |
| exact model (Python, double precision) x fader | -33.82 dB | 96.7 dB |

Per note, chain residual below the note: 93.4, 93.8, 97.7, 103.2, 104.6, 99.2, 94.9, 97.5, 102.0, 103.9 dB.
L = R exactly. A note moved by one sample gives -37 .. -60 dB instead, so the test does discriminate.
Against the rig's own Reaktor render with the rig's sequence the chain nulls to 68.0 dB over the passage
(95 .. 103 dB on eight notes; two notes are one sample longer in the rig and stay at 60 .. 62 dB; `logs/rig_null.txt`).

So the stem is: this noise × this envelope → these two filters × the fader, and nothing else.

### 3.2 The graph with its own Noise node, as a random process (`stats.py`, `stats_model.py`, `analyse.py`, `analysis.txt`)

300 offline renders of the graph (fresh noise each) against 300 draws of Reaktor's process (the exact model
on random positions of the shift-register sequence). Level = energy of a note's window, per band.

**Expected level, graph − Reaktor, dB (± standard error):**

| note | n | overall | 20-60 | 60-120 | 120-250 | 250-500 | 500-1k | 1k-2k | 2k-4k | 4k-8k | 8k-16k |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 31 v127 | 600 | +0.02 ±0.03 | -0.05 ±0.09 | -0.10 ±0.07 | +0.13 ±0.05 | -0.03 ±0.05 | -0.02 ±0.03 | +0.01 ±0.02 | 0.00 ±0.02 | +0.05 ±0.01 | +0.03 ±0.01 |
| 30 v115 | 1200 | +0.03 ±0.02 | +0.11 ±0.06 | 0.00 ±0.05 | +0.01 ±0.04 | +0.07 ±0.04 | +0.02 ±0.02 | +0.07 ±0.02 | +0.02 ±0.01 | +0.05 ±0.01 | +0.03 ±0.01 |
| 28 v127 | 600 | +0.06 ±0.03 | -0.03 ±0.09 | +0.07 ±0.07 | +0.05 ±0.05 | -0.02 ±0.05 | +0.10 ±0.03 | +0.02 ±0.02 | +0.01 ±0.02 | +0.05 ±0.01 | +0.06 ±0.01 |
| 120 v12 | 600 | +0.03 ±0.00 | – | – | **+6.86 ±0.24** | **+2.18 ±0.12** | +0.22 ±0.03 | +0.06 ±0.02 | +0.05 ±0.02 | +0.03 ±0.01 | +0.04 ±0.01 |

(– : more than 70 dB under the note.) The steady +0.03 .. +0.06 dB is the release starting a block late (these
renders did not shorten the gates). The two bold cells are 55 and 51 dB under that note's level (Reaktor's process: 62 and 53 dB under): see 3.5.

**Spread of a note's level from one draw to the next, dB sd, graph / Reaktor:** overall 0.52/0.52 (note 31),
0.55/0.56 (30), 0.58/0.63 (28), 0.09/0.08 (120); 20-60 Hz 1.5 .. 1.6 / 1.6 .. 1.7; 60-120 Hz 1.3/1.3; 120-250 Hz 0.9/0.9;
above 4 kHz 0.2/0.2. Equal within the estimate, except the same two cells of note 120.

**The song's ten notes** (stem / fader gain) inside the graph's distribution: percentiles 74, 18, 42, 46, 73, 84,
45, 56, 4, 40 %. Per band and note (100 values) the stem's z-scores have mean +0.06, sd 1.15, largest 3.5 (the
120-250 Hz cell of the note at 86.8125 s again). The rig's Reaktor render, placed the same way: mean -0.21, sd 1.11,
largest 2.9.

**Whole passage per band, graph mean − stem, dB** (graph's own sd in brackets): overall +0.04 (0.19); 20-60 -0.24
(0.51); 60-120 +0.12 (0.45); 120-250 +0.20 (0.33); 250-500 -0.04 (0.33); 500-1k -0.20 (0.23); 1k-2k +0.11 (0.17);
2k-4k -0.05 (0.13); 4k-8k -0.08 (0.11); 8k-16k +0.09 (0.09).

**One render against the stem with the project's `stats`** (`final.py`, `logs/final.txt`): overall +0.26 dB; bands
(20-60 .. 8k-16k) -0.6, -0.3, +0.8, 0.0, +0.2, +0.2, 0.0, -0.1, +0.1 dB. For scale, Reaktor itself rendered in the
rig against the same stem: overall -0.2 dB; bands -1.3, -0.4, +0.4, -0.6, -0.3, +0.1, -0.1, -0.2, 0.0 dB. A single
comparison cannot do better than that, whatever is compared: it is the difference between two draws.

### 3.3 Long steady notes, Reaktor against the graph (`t15.py`, `logs/long_notes.txt`)

118 s of each note, level per band, graph − Reaktor, dB:

| note | overall | 20-60 | 60-120 | 120-250 | 250-500 | 500-1k | 1k-2k | 2k-4k | 4k-8k | 8k-16k |
|---|---|---|---|---|---|---|---|---|---|---|
| 31 v127 | +0.03 | +0.04 | +0.08 | -0.01 | +0.04 | +0.04 | +0.01 | -0.02 | -0.01 | 0.00 |
| 30 v115 | +0.03 | +0.05 | +0.02 | +0.03 | -0.01 | 0.00 | -0.01 | -0.02 | 0.00 | 0.00 |
| 28 v127 | +0.05 | +0.11 | +0.04 | +0.02 | +0.05 | -0.03 | +0.02 | -0.02 | 0.00 | 0.00 |
| 120 v12 | 0.00 | +0.05 | +0.11 | +0.01 | -0.07 | +0.03 | -0.02 | 0.00 | 0.00 | +0.01 |

### 3.4 Stages isolated by patching the state (`t16.py`, `logs/stage_isolation.txt`)

- **Envelope alone** (note 64: HP at 8 Hz, LP at its 13.3 kHz ceiling, so inverse filtering returns noise x
  envelope). |recovered signal| against the `EventADSRKernel` law, peak 0.5: saved state (A 7, S 1, R 0) max
  difference 0.00016; A 20 D 20 S 0.5 R 20 → 0.00046; A 0 D 30 S 0.25 R 40 → 0.00007; A 40 D 10 S 0.8 R 10 →
  0.00069 (55 .. 73 dB under the envelope; the inverse filter's own drift is of that size, **inferred**). Attack 98.73 samples in
  Reaktor, 99 in `EventADSR1`; release ratio 0.97732 in both (`logs/noise_node.txt`).
- **Resonance**: fader patched to 0, 0.25, 0.5, 0.748 (saved), 1.0 → the filters run at 0.00, 0.24, 0.49, **0.73**, 0.98
  (fader x 0.98, snapped to 0.01).
- **Each filter** (exact model + generated sequence against Reaktor, one note per render): low notes = the
  low-pass alone (20, 31, 45, 64), high notes = the high-pass moving under a fixed low-pass (65, 90, 110, 120,
  127). Residual with the arithmetic cutoffs -35 .. -66 dB, with fitted cutoffs **-92 .. -125 dB**; the fitted
  cutoffs sit within 0.05 semitone of the arithmetic (HP "0" is 0.0036; LP "120" is 119.9973).
- **Noise node alone** (`t19.py`): |output| equals the envelope exactly (max difference 0); signs P(+) 0.4999,
  lag correlations < 0.002, flat within 0.07 dB per band.

### 3.5 Stereo, envelope per note, and the one place the timing of a parameter matters

- Stereo: L/R correlation 1.000000 and max |L-R| = 0 in the stem, in Reaktor and in the graph.
- Envelope per note (mean power over the 300 draws): note-on to 10 / 50 / 90 % of the plateau, graph | Reaktor,
  ms: low notes 0.73 .. 0.95 / 1.90 .. 2.36 / 3.4 .. 4.7 | 0.70 .. 0.88 / 2.02 .. 2.34 / 3.4 .. 4.6; note 120: 0.11 / 1.2 / 2.1 |
  0.09 / 1.2 / 2.1. Note-off to -6 dB: graph 3.6 .. 4.2 (2.3 for note 120), Reaktor 2.3 .. 3.2 (0.8): the graph is
  1.4 ms later, which is the release starting a block after the gate falls (compensated in the snippet).
  Offline a control-rate gate lands on the 64-sample block boundary before it, up to 1.45 ms early (measured);
  in the app it is a block boundary too (**inferred**).
- The notes at 86.8125 s and 134.8213 s (note 120) start 187.5 ms after a low note, whose 8 Hz high-pass is
  still ringing (time constant 72 ms). Reaktor jumps the high-pass to 5 kHz on the note-on sample, which cuts
  that ring with a small click. In the graph the cutoff arrives through a one-block glide before the note,
  so its click is 2 ms earlier and has more energy in 120-500 Hz (the bold cells in 3.2: -48 dB where the
  note is at +7 dB). Measured on the exact model (`t17.py`): cutoffs changed 1.45 / 10 / 50 / 94 ms before the
  note-on differ from Reaktor by 44 / 36.5 / 28 / 22.5 dB below that note, which is itself 10 .. 12 dB under the
  loud ones. Giving low and high notes separate chains removes the click instead (47.1 dB below the stem
  overall, 28 and 33.5 dB below those two notes): no better, and four more nodes.

## 4. Snippet for the generator

`noise/gen_snippet.py` (not applied anywhere; syntax-checked only, not run in the app). It defines
`noise_track(mc, X, canvas, tr)` for the track loop of `tools/sandglassdust/gen.py`, plus the nodes, cables and
per-note values as plain data. Core of it:

```python
one = {"N_Chan": "1", "expanded": True}
env = mc.add('SC EventADSR*', 1, dict(one, Trigger=[0], Gate=[0], Attack=[2.2387211], Decay=[100.0], Sustain=[1.0], Release=[1.0], Peak=[0.5]), X(0))
noi = mc.add('SC Noise*', 1, dict(one, Type=4, Density=[0.5], Levels=[0.0]), X(1))               # Clip
hp  = mc.add('SC CompensatedSVF*', 1, dict(one, Cutp=[0.004], Res=[0.73], Type=[0]), X(2))        # HP
lp  = mc.add('SC CompensatedSVF*', 2, dict(one, Cutp=[61.5458], Res=[0.73], Type=[2]), X(3))      # LP
dup = mc.add('SC ChannelDuplicator*', 1, {"N_Chan": "2", "Idx": [0, 0], "expanded": True}, X(4))
mc.add('Router ScBus', 1, router_out(), X(5))
mc.cable(env, 'Out', noi, 'Levels'); mc.cable(noi, 'Out', hp, 'In'); mc.cable(hp, 'Out', lp, 'In')
mc.cable(lp, 'Out', dup, 'In'); mc.cable(dup, 'Out', 'Router_ScBus_1', 'Value')
# timeline: two MultiGate lanes (EventADSR Gate and Trigger, same blocks, each one control block short),
# three Curve lanes stepping 40 ms before each note: EventADSR Peak, HP Cutp, LP Cutp
strip(idx, tr['vol'] * SQ2)
```

Not checked in the app **(inferred from the code only)**: that two MultiGate lanes with the same blocks reach
Gate and Trigger in the same control block (the timeline stamps discrete lane values with their instant, and
equal stamps land in one block), and that a Curve lane's step 40 ms ahead is early enough for Peak. If Trigger
can precede Gate in the app, the note is lost: then feed both from one source. The timeline model also has a
`MultiValue` lane (blocks holding an arbitrary float) that would fit Peak and the cutoffs; I did not build one.

## 5. What still differs, and what would close it

1. **The noise sequence.** Same process, another draw, every playback. Each burst's waveform, and its level
   within the spread in 3.2, differs from the stem's. Existing SynthDefs cannot do otherwise: `Noise` has no
   seed, and the seeded source I found, `CongruentialRandom`, is a congruential generator: another sequence.
   *Change that closes it:* a shift-register noise source with a reset and a seed, about 15 lines in
   `ugens/OceanodePrimitives` plus a `~synthCreator` wrapper (or one more type in `Noise`): on the rising edge of
   `reset` load a 32-bit state (two 16-bit controls, a float cannot hold 32 bits), then
   `b[n] = b[n-19] xor b[n-27] xor b[n-32]`, output ±1. Reset from the note's gate and seeded per note, it
   restarts the stem's sequence on the gate's own sample. The ten states (the first 32 signs from each
   note-on, + = 1, first sign = MSB; `notes_exact.json`): A85CC6C2, 323FE277, C208380C, 9214F5CC, 6BAD713F,
   4BB63E4E, D1891587, 0483A040, 5296D69F, 11559425. Gain, prototyped: the exact model restarted from these
   states at each note nulls to **96.7 dB below the stem**, and the SynthDef chain fed that sequence to
   **96.8 dB** (3.1). The reset has to be on the gate's sample: a sequence that runs on its own (a file, a
   free-running generator) with the gate 1.43 ms off nulls to 22.6 dB only, 10 ms off to 13.4 dB
   (`logs/gate_vs_sequence.txt`).
2. **Note timing**: control-rate gates land on 64-sample blocks (≤ 1.45 ms); the release one block late is
   compensated in the snippet.
3. **The cut-ring click** at the two note-120 onsets: there, but earlier and with a different spectrum,
   51 dB or more under the note (3.5).
4. Cutoffs fitted for the song's four pitches only; another pitch uses the arithmetic (0.05 semitone off).

## Files

| file | what |
|---|---|
| `REPORT.md`, `gen_snippet.py`, `notes_exact.json` | this report, the snippet, per-note values and register states |
| `sc.py` | the graph offline: `graph()` (the five SynthDefs as the app would run them), `nulltest()` (same chain, given noise sequence) |
| `rk.py` | Reaktor alone, any notes / patched state |
| `svf.py`, `nmodel.py`, `est.py`, `dd.py`, `seq.py`, `lfsr.py` | filter and inverse filter, exact model, fits, sign recovery, the shift register |
| `t13.py` (stem null), `t12.py` (rig null), `t15.py` (long notes), `t16.py` (state patches), `t17.py`, `t18.py`, `t19.py`, `t20.py`, `t21.py`, `t8.py` | the tests; their outputs are in `logs/` |
| `stats.py`, `stats_model.py`, `analyse.py`, `analysis.txt` | the 300-draw statistics |
| `final_graph.wav` (2 ch, plugin level), `final_graph_x_fader_4ch.wav` (stem layout), `sc_null_stem.wav` (chain with Reaktor's sequence, plugin level, 0.5 s lead), `rk_full.wav` (Reaktor in the rig) | renders |
| `defs/` | the installed SynthDef builds used (copies) |
| `early/`, `sameblock/` | the statistics with the note values 20 ms early / in the gate's own block, kept for reference |
