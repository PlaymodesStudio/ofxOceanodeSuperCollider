# NOISE, sinus A, sinus B: one ordinary note lane per track

Preset 206's three converted Reaktor tracks are each played today by several lanes (gate rows, a trigger lane, per-note curves
written ahead of the notes, a second row for "ghost" notes). Here each track is played by **one ordinary Piano Roll lane**
(pitch, gate, velocity per note, notes as long as REAPER had them), as the REAPER MIDI items were. The graphs derive what
the extra lanes did, using existing SynthDef nodes only. Nothing was written to gen.py, a preset or the app's data folder.
Not run in the app: everything below is offline (scsynth -N with the builds installed in OceanAudio, the app's scsynth and
plugins), driven the way the timeline drives the nodes. Statements are measured unless marked *(read in source)*.

## Result

| | design (one lane) | measured difference from today's version |
|---|---|---|
| **NOISE** | lane -> Gate In / Note On front end -> EventADSR (Peak = velocity) x level -> RegisterNoise -> HP -> LP; pitch sets HP, LP and level by the ensemble's law (4 Mappers + Min + Multiply); 1 voice | level per note and band: today's chain and this one are both within 0.06 dB of Reaktor's exact timing per note, whole passage -0.023 dB; cutoffs by the law instead of fitted: at most 0.046 semitone (-44 .. -58 dB per note, bands within 0.06 dB). One audible-in-principle difference, toward Reaktor: at the two note-120 onsets the previous note's 8 Hz high-pass ring is now cut on the attack, as Reaktor does (today 40 ms early: 31-250 Hz of that note 35 .. 4 dB too low, about 40 dB under the note) |
| **sinus A** | lane -> Gate In / Note On -> EventADSR (Peak = velocity) -> SinReset (Reset = Note On, Pitch = Pitch In) -> saturator, L = R; 2 voices | level -0.030 dB (today's notes were 64 samples too long, this one is Reaktor's length: exact-drive level difference 0.000 dB); per note after alignment -40.9 dB; against Reaktor's exact timing per note -47.9 dB (today -41.7) |
| **sinus B** | as A, + pitch = Pitch In + pitch envelope (EventADSR -> Mapper -> Arithmetic): no curve written ahead, no glide; ghost notes kept as ordinary quiet notes of the lane | level -0.007 dB; per note after alignment -45.4 dB; against exact timing -50.7 dB (today -46.2); held pitch and the fall after note-off within 0.4 cent of today, 0.3 cent of exact; ghost windows within 0.03 dB of exact (today -0.03 dB) |

All three lanes play the same in live play and in Render Audio (the scheduler's 2 ms pitch / 1 ms velocity lead changes
nothing, measured). The snippet's own output, played through the rig from its node files, cables, bindings and lane, is
**sample-identical** to the graphs measured below (`snippet_render.py`, results/snippet_render.txt, all three tracks, both
drive modes).

## 1. What the timeline gives a note lane, and why the graph needs a front end

*(read in source: ofxOceanodeTimelineEvaluation.cpp, ofxOceanodeTimelineScheduler.cpp, scSynthdef.cpp, oceanodeParameter.sc,
OceanodePrimitives.cpp)*

- A Piano Roll lane writes three vector targets, one value per voice slot: **Pitch** and **Velocity** of the note the slot
  last opened (held after the note ends, so a release keeps them), **Gate** 1 while the note sounds. The gate is "1", not the
  velocity, because none of these nodes is an "instrument" (a node needs both a gate and a pitch parameter for that).
  Voices: the note group's `voices`; a note takes the slot free the longest (so two voices alternate).
- Generic SynthDef parameters take the lane's values timestamped. Live, the scheduler sends **pitch 2 ms and velocity 1 ms
  before the gate**; Render Audio (frame-stepped) stamps all three on **the same instant**. scsynth applies a value at the
  start of the 64-sample block it falls in, and an OceanodeParameter reaches the synth through `K2A`: it ramps over that
  block and only arrives on its **last sample**.
- `EventADSRKernel` starts on the trigger's first sample above 0 and takes Peak there. Fed directly, gate, trigger and peak
  ramp in the same block: the trigger fires on the ramp's first sample, where Peak is still 1/64 of the way (the sinus
  report measured 0.2 -> 0.7559 written together giving 0.2087). That is why today's NOISE wrote Peak 40 ms ahead and the
  sinus tracks used one constant Peak per voice. `SinReset` and `Sig` glide every value over 1/30 s: that is why sinus B
  wrote its pitch 0.375 s ahead. And one lane has one gate binding, while EventADSR's Trigger and Gate and SinReset's
  Reset all need it.

The front end (the same three nodes in each track):

| node | what it does |
|---|---|
| **Gate In** = `SC SampleAndHold*` with Gate 1, Edge off (it then follows its Input, no smoothing) | the lane's gate as an audio signal (its block ramp), cabled to the envelope's **Gate**: the release starts where the note ends |
| **Note On** = `SC LogicOps*` OR, Threshold 0.99, In1 = Gate In (In2 unconnected = silence) | 1 from the **last sample** of the block in which the gate rose to the first sample of the block in which it fell. By then pitch and velocity have arrived even when written on the same instant. Cabled to the envelopes' **Trigger** and SinReset's **Reset** |
| **Pitch In** = `SC SampleAndHold*` with Gate 1, Edge off | the lane's pitch as audio (as Sig would be with no lag). sinus: into SinReset Pitch (B: + pitch envelope); NOISE: into the law's Mappers |
| the envelope's **Peak** | bound to the lane's velocity directly (EventADSR takes it at Note On) |

A latched pitch (Sample and Hold edge mode, gated by Note On) was built and measured first: it holds pitch 0 until the first
note, which through the app's Global Pitch path (below) glided the first note of each voice of sinus A (-36.3 dB per note
instead of -40.9). The follower has no such start and measured the same otherwise; the latched variant stays in
`graphs.py` (`LATCH = True`).

Resulting timing (envelope taps, every note): onsets 0..64 samples after the written note-on (median 29..36), releases
1..63 after the note-off, **sounding length = written length** (mean +0.7 / -2.9 / +6.6 samples for A / B / NOISE; today
+63.7 / +60.1 / +5.6). Optional: the track's latency offset at **-0.726 ms** centres the onset on the note (`ONE_LANE_LATENCY_MS`
in the snippet, on by default; live scheduler only, Render Audio does not apply it *(read in source)*): per note against
Reaktor's exact timing, no alignment, NOISE -25.7 -> **-33.3 dB**, sinus A -16.7 -> **-24.9 dB**, sinus B -17.5 -> **-23.7 dB**
(today: -28.5, -21.1, -19.8 dB) (results/latency_variant.txt).

## 2. The graphs (gen_snippet.py; layout in results/snippet_dryrun.txt, no overlapping nodes)

**sinus A** (9 nodes, N_Chan 2 = 2 voices): Gate In, Note On, Pitch In, EventADSR (A 1.122 / D 7.943 / S 1 / R 56.23 ms,
Peak <- velocity), SinReset (Phase -0.033205, Pitch <- Pitch In, Reset <- Note On, Levels <- EventADSR), ParabolicSaturator,
ChannelMapper [1,1], ChannelDuplicator [0,0], Router. Lane: 55 notes, pitch 25, velocity 96, as played. Note group voices 2.

**sinus B** (12 nodes): as A with S 0 / D 100 s / R 866 ms, Phase -0.034875, plus EventADSR 2 (pitch envelope 0.1 ms /
100 s / 1 / 3652 ms, Trigger <- Note On, Gate <- Gate In, Peak 1) -> Mapper (0..1 -> -3..0) -> Arithmetic + (In1 = Pitch In)
-> SinReset Pitch. Lane: the 14 notes as played (velocity 127, 0.375 s) and the 11 ghost notes (section 4).

**NOISE** (15 nodes, mono, 1 voice): Gate In, Note On, Pitch In; Mapper "level" (64..64.001 -> 0.5..0.25), Mapper HP
(64..128 -> 0..127), Mapper LP (0..64 -> 0..127), Mapper LP top (64..64.001 -> 127..120), Arithmetic Min (LP), EventADSR
(2.2387 ms / 100 / 1 / 1 ms, Peak <- velocity), Arithmetic Multiply (envelope x level) -> **RegisterNoise** Levels,
CompensatedSVF HP (Res 0.73, Cutp <- Mapper HP) -> CompensatedSVF LP (Cutp <- Min) -> ChannelDuplicator -> Router. The law,
pitch <= 64: HP 0, LP pitch x 127/64, level 0.5; above: HP (pitch-64) x 127/64, LP 120, level 0.25 (the gate's halving);
checked for **every pitch 0..127** through the installed builds: largest difference 0.0005 semitone, level exact
(results/noise_law.txt), so notes 61..64 (LP 121..127) are right too. RegisterNoise (tools/sandglassdust/extras, the
coordinator's new SynthDef) replaces `Noise`: Sync To Transport on, ±1 like Noise Clip, so the 0.5 stays in the level.

Each canvas carries a comment box saying this in plain words.

## 3. Proofs (scripts in this folder; printed output in results/)

Rig: `rig.py` sends what the app sends (values as /n_setn at their instant, cables as `_sel` + `/n_mapan`, In.ar inputs as bus
numbers, unconnected inputs on a silent bus), the installed builds copied by `prepare.py`. `graphs.py` holds today's
versions (lanes exactly as gen.py writes them: gate rows, ghost row 7.5 ms, Sig 0.375 s ahead; NOISE gates one block short,
Peak/cutoffs 40 ms ahead), the one-lane versions, and an **exact drive** (every note-on/off on its own sample, audio rate:
the graphs' sound with Reaktor's events, which both versions approximate). One block phase (render start 0.5 s before
song 60 s); 44.1 kHz, block 64, as the app's server preferences.

### sinus A (results/sinus_A.txt)

| | one lane vs today | today vs exact | one lane vs exact |
|---|---|---|---|
| level, whole passage | -0.030 dB | +0.030 dB | 0.000 dB |
| octave bands 31 / 62 / 125 / 250 / 500 Hz | -0.03 / -0.03 / +0.02 / 0.00 / 0.00 dB | | |
| per note, aligned (mean / worst) | -40.9 / -40.9 dB (shift 63 samples, every note) | -41.7 / -36.4 dB | **-47.9 / -44.4 dB** |
| per note, no alignment | -10.2 dB | -21.1 dB | -16.7 dB (-24.9 with the latency offset) |
| peak | 0.75591 = 0.75591 | | |

Live drive and the Global Pitch path (below) give exactly the same numbers. L = R in all.

### sinus B (results/sinus_B.txt; per note = the note up to 5 ms before its ghost)

| | one lane vs today | today vs exact | one lane vs exact |
|---|---|---|---|
| level, whole passage | -0.007 dB | +0.007 dB | 0.000 dB |
| octave bands 31 .. 500 Hz | -0.01 / -0.01 / +0.01 / +0.05 / +0.20 dB (exact vs today +0.21 at 500 Hz, 56 dB under the track) | | |
| per note, aligned (mean / worst) | -45.4 / -40.8 dB (shift 64) | -46.2 / -37.3 dB | **-50.7 / -44.1 dB** |
| the same through Global Pitch | -45.2 / -39.8 dB | -41.1 / -33.5 dB | -46.2 / -38.5 dB |
| held pitch | -0.005 cent (today -0.019, exact +0.007) | | |
| pitch 0.1 / 0.25 / 0.5 / 1 / 1.5 / 2 s after note-off, semitones re note | one -0.0822 -0.2005 -0.3807 -0.7168 -1.0075 -1.2605; today -0.0818 -0.1982 -0.3807 -0.7191 -1.0055 -1.2608; exact -0.0837 -0.2003 -0.3819 -0.7176 -1.0074 -1.2617 | | |
| the 3 notes that change pitch, first 100 ms vs exact | one -60.4 / -60.2 / -71.5 dB, today -55.3 / -56.7 / -55.6 (no glide: the pitch arrives on the attack's first sample) | | |
| the same through Global Pitch | one -39.5 / -42.2 / -39.7 (live -42.4 / -44.1 / -42.7), today -40.8 / -42.6 / -42.6 | | |

**Global Pitch path.** A generic SynthDef node follows Global Pitch by default, so in the app a cable into SinReset's
Pitch goes through `OceanodeGlobalPitch` (`A2K` -> `K2A`: block-stepped, one block late) *(read in source)*. Both versions
were rendered both ways ("_gp" rows, neutral Global Pitch values). It affects today's sinus B (its Arithmetic cable) as
much as this one; the pitch-changing onsets then take a one-block glide in both (a phase offset of about 7 degrees).

### NOISE

Three kinds of evidence:

1. **RegisterNoise, sample for sample** (results/noise_register.txt; the play start on a block boundary, the README's k = 0).
   The rig's exact drive against the extras' exact model (`extras/rnmodel.py`): -76.6 dB (REAPER moves one note one sample).

   | per note (10 notes) | residual against exact, no alignment | level against exact | octave bands, mean abs difference (largest) |
   |---|---|---|---|
   | today's drive | -22.5 .. -33.0 dB (mean -28.5) | -0.015 .. +0.040 dB | 31 / 62 / 125 Hz: 4.3 / 4.3 / 2.6 dB (38.5: note 120's ring), 500 Hz up <= 0.18 |
   | one lane | -17.1 .. -29.1 dB (mean -25.7; with the latency offset mean -33.3, worst -28.6) | -0.040 .. +0.057 dB | <= 0.26 dB in every band (1.9) |

   Whole passage, one lane vs exact: -0.007 dB, bands within 0.05 dB; today vs exact: +0.016 dB, within 0.06 dB; one lane vs
   today: -0.023 dB. The waveform residual is the control block (each onset 0..63 samples off on the running register).
2. **The same noise under both notes** (results/noise_det.txt: a fixed noise restarted at each version's own attack, in
   place of the noise node), so only the drive differs: one lane vs today with the law's cutoffs, after the 63-sample
   shift, **-63 .. -66 dB** per low note; the law against the fitted cutoffs alone -44 .. -58 dB per note, bands within
   0.06 dB; envelope energy per note +0.001 dB, peaks identical (0.5 / 0.45276 / 0.02362). Note 120 (twice), band levels
   re the note at 31 / 62 / 125 / 250 Hz: one lane -37.5 / -36.5 / -41.5 / -44.3, exact -39.1 / -37.4 / -39.7 / -45.2, today
   -82.4 / -75.1 / -66.6 / -57.3 dB: the cut-ring click, now where Reaktor has it.
3. **Statistics with the old `Noise` node** (results/noise_stat.txt, 100 seeded renders per version, expected level per
   note type and octave band): one lane - today, whole passage, every band within ±0.1 dB (overall -0.00 ± 0.03); one lane -
   exact per note within ±0.3 dB everywhere except 16 kHz on the loud notes (+0.37 ± 0.33) and note 120 at 125 Hz
   (-2.3 ± 0.6, about 40 dB under that note); today - exact on note 120: -35 / -28 / -17 / -4 dB at 31..250 Hz. Spread per
   draw equal (e.g. overall 0.62 / 0.59 dB sd).

## 4. Ghost notes of sinus B: kept, as ordinary notes

REAPER plays a 1.4-sample note where each item wraps its loop; Reaktor gives it one sample of attack. Measured on the
exact drive: the ghost peaks at 0.0353 (-29.0 dB re full scale, 27.9 dB under the notes) on top of the main note's tail
(0.0549, -25.2 dB just before it); its energy is -31.9 dB of the track's. Small, but not nothing where it sits: **dropping
them lowers the 2 s after each ghost by 2.08 dB** (up to 2.39; residual -5.0 dB there). As notes of the lane at the same
times, 2 semitones under the item's note (Reaktor: -2.32 falling to -3), velocity 0.035939 (4.6 of 127), 1/32 beat:
**+0.03 dB** in those windows, residual -9.7 dB (today's ghost row: -0.03 dB, -10.6 dB). Lengths 1/64, 1/16, 1/8 beat give
-0.01 / +0.11 / +0.28 dB; 3 semitones down is worse (-2.4 dB residual). 1/32 beat (23 ms) is longer than an app frame, so
Render Audio's frame-stepped evaluation sees them. Copying REAPER's note literally (same pitch, velocity 127, 64 samples)
does not work: Gate In holds the envelope to the end of the next block, the attack completes and the ghost comes out
22.7 dB too loud (measured). `SINUS_KEEP_GHOSTS = False` drops them.

## 5. What is not proved, and what to look at in the app

- Not run in the app. The timeline facts in section 1 are read in its source, not observed; the first things to check: the
  three lanes sound, NOISE's Peak follows the velocity (note 120 quiet), sinus B's pitch changes at 144 / 150 / 168 s.
- Note On's 0.99 threshold works at any sample rate; the latency offset's -0.726 ms assumes 44.1 kHz.
- The pitch binding writes to Sample and Hold's Input, whose slider is -1..1: the timeline widens a pitch target to the
  roll's keys *(read in source)*, and the snippet also sets that binding's `clampToRange` false.
- RegisterNoise's noise is REAPER's only when play starts on a block boundary; otherwise it is the same bursts shifted by
  under 64 samples (extras/README.md).
- One block phase was rendered; per-note numbers move with it, the means over 55 / 14 / 10 notes cover all offsets.

## 6. Would a small SynthDef change be better? (not made)

- **A `Sig` without the 1/30 s lag** (or a "Lag" parameter defaulting to it): would be named for what Gate In and Pitch In
  do; the sound would be sample-identical (both are `K2A` of the value). Gain: readability only.
- **EventADSR taking its gate as a level** (OceanodeLevelGate, as the recent Boxes do): Gate, Trigger and Peak from one gate
  value carrying the velocity, sampled when the ramp has arrived, would remove Note On for NOISE (SinReset still needs a
  reset). Gain: one node and two cables per track; the sound would be the Note On timing measured here. Not worth changing a
  SynthDef used elsewhere for that.

## Integration

Replace in `tools/sandglassdust/gen.py` the block from `SINUS = {` (line 241) to the end of `noise_track` (line 355) with
`gen_snippet.py`; the two calls in the track loop stay. RegisterNoise needs the installed OceanodePrimitives plugin from
the extras (restart OceanAudio). Strips unchanged (`tr['vol'] x SQ2`).

## Files

| file | |
|---|---|
| `gen_snippet.py` | the functions for gen.py |
| `snippet_dryrun.py` | runs the snippet with gen.py's helpers and templates (read only), prints nodes / cables / bindings / lane, checks overlaps, dumps JSON |
| `snippet_render.py` | plays that dump through scsynth and compares it with the measured graphs |
| `rig.py`, `graphs.py`, `analysis.py`, `sdwrite.py`, `sdparse.py`, `prepare.py` | the offline rig, the graphs (today / one lane / exact), measures, helper SynthDefs written in Python (seed, taps, buffer players, locked noise; test only), scsyndef reader, work-folder set-up |
| `sinus_report.py`, `noise_report.py` (`det`, `reg`, `stat N`), `noise_law_check.py`, `latency_variant.py` | the measurements |
| `run_all.sh`, `results/` | everything in order (about 10 minutes; renders in `$ONELANE_WORK`, deleted after) and its output |
