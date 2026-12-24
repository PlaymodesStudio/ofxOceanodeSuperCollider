# Arpegi HIRAJOSHI (REAPER track 11): Reaktor Prism as a graph of existing SynthDefs

Scope: the instrument alone (Prism with the state REAPER saved, `../presets/11_fx1.vstpreset`), before the OhmBoyz delay.
Nothing was changed in the addon outside this folder, in the app's data folder or in git. `gen_snippet.py` is not applied.
Statements are measured on offline renders (scsynth -N + VSTPlugin for Prism, scsynth -N for the graph) unless marked
*(read in the ensemble file)* or *(inferred)*.

## 1. Result

Prism on this track is **random by construction**: every note is a noise burst into a bank of resonators, so two strikes of
the same key differ by several dB per partial, and two Prism renders with different timing are different draws. A sample
null against Prism is therefore not a meaningful target (Prism against itself, second strike against the first: residual
**-1 dB**). The graph below is the same machine built from existing SynthDefs — noise burst -> resonator bank -> the reverb
Prism uses -> Prism's output soft clip — with every number fitted on Prism, and it is compared as two random sources are:
on the mean and spread of many renders.

No new or modified SynthDef and no new UGen. 16 nodes, 13 SynthDefs:
`EventADSR`, `Noise`, `LinearGain`, `AudioMerge`, `HPF`, `LPF`, `CustomResonatorFreqs`, `ChannelMapper`, `ChannelDuplicator`,
`MetaVerb`, `ClipMinMax`, `UnaryOps`, `Arithmetic`.

| | Prism | graph | difference |
|---|---|---|---|
| Partial frequencies, 14 pitches x 13 partials (182) | | | **0.00 cents** (largest) |
| Decay rate of each partial | | | **0.36 %** (largest) |
| Level of partials 1..6 at the note-off, mean over the 14 pitches | | | +0.15, +0.18, -0.06, +0.03, -0.20, -0.33 dB |
| Energy of each partial over the note, partials 1..13 | | | between -0.58 and +0.55 dB, mean +0.13 dB |
| Strike-to-strike spread of the fundamental | 5.2 dB | 4.7 dB | |
| Run of 8 notes, reverb off, RMS (96 runs each side), run A / run B | -18.50 / -17.86 dB | -18.52 / -18.04 dB | **-0.02 / -0.18 dB** |
| Run of 8 notes as saved (with reverb), RMS L / R, run A | -19.46 / -19.38 dB | -19.50 / -19.54 dB | **-0.04 / -0.16 dB** |
| the same, run B | -19.34 / -18.74 dB | -19.73 / -19.30 dB | -0.39 / -0.56 dB (-0.2 dB over three noise seeds) |
| Octave bands 125 Hz .. 8 kHz, runs as saved | | | within **-0.97 .. +0.60 dB** |
| Level in 16 time windows from 0 to 8 s, runs as saved | | | within **-1.06 .. +0.67 dB** |
| Peak (the soft clip at work) | -1.10 / -0.98 dB | -1.02 / -1.09 dB | +0.08 / -0.11 dB |
| L/R correlation 0-0.2 s, 0.2-1 s, 1-3 s, 3-6 s (run A) | 0.92, 0.60, 0.04, -0.03 | 0.91, 0.61, 0.10, -0.01 | |
| L minus R level, run B (the reverb leans right there) | -0.60 dB | -0.43 dB | |
| Same comparison, Prism against Prism (runs 1-48 against 49-96) | | | mean 0.2-0.4 dB, largest 0.65-1.15 dB |

The differences are the size of the comparison's own noise (last row), which is what "equal" means for a random instrument.
What is known to differ is in section 5: the first 94 ms of each partial (the graph's partials start decaying at once, Prism's
hold their level while the key is down: fundamental +1 dB at the onset), and the reverb's late tail when the runs come at
the same phase of its LFO, as they do on this track (up to 2 dB at -55 dB).

Listening files (the six runs of the track, 7 s each): `listen/Prism_reaktor.m4a`, `listen/Prism_graph.m4a`,
`listen/Prism_graph_other_noise.m4a` (same graph, another noise seed: how much two renders differ), and
`listen/Prism_AB_reaktor_then_graph.m4a` (each run: Prism, then the graph).

## 2. What Prism does on this track (measured)

### 2.1 The state

* The Player file decodes: the repo's extractor reads it once two things are allowed for (done in a scratch copy of the tool, not
  in the repo: port text encoding 7, read as 6, and module signature `0x00228C00`). It then finds 3125 modules, 3540 cables
  and 25 Core cells. Module names and the hierarchy are not resolved for this revision, so only 76 of the ~130 controls came
  out with a name (`controls_named.json`); the rest were identified by moving one control at a time in the saved state and
  rendering (`scan.py`, `results/scan_log*.txt`).
* The saved state is the factory snapshot **"Farewell"** (bank Keys & Mallets) with one control changed: id 745, 0.295 -> 0.
  It is the Echo's Mix *(inferred: it sits in the Echo's group of faders, and raising it adds a repeating tail)*: the song's
  echo is OhmBoyz, Prism's own is off.
* Effects chain as saved: Cabinet Mix 0 (id 716), 8-pole filter Mix 0 (1106), Flanger Mix 0 (1090, centre of a bipolar
  fader), Echo Mix 0 (745) — all four off, each checked by the scan: their other controls change nothing, their Mix does.
  **Reverb on**: Mix 0.65 (788), Size 0.73 (789), Lo Cut 0.305 (786, named in the file), Hi Cut 0.555 (787). With the reverb's
  Mix at 0 the output is exactly mono (L - R = 0) — the voices are mono, all the stereo is the reverb.
* Notes of the track in 60..216 s: 48, all velocity 127, all 93.75 ms long, six runs of 8 notes 93.75 ms apart starting at
  75.000, 87.000, 123.000, 134.911, 146.909, 158.914 s. Runs 1-4: 61 63 64 68 69 73 75 76; runs 5-6: 59 61 62 66 67 71 73 74.
  14 pitches.

### 2.2 The voice

* **A noise burst into a modal bank.** Reverb off, 48 strikes of one key 6 s apart: every strike has the same partial
  frequencies and decay rates and a different level per partial (fundamental between -10.4 and -24 dB over 24 strikes;
  spread 5.2 dB for the fundamental, 5.5 dB for the others — a Rayleigh-like draw). After the first ~35 ms each partial is a
  clean exponentially decaying sine: nothing more is injected (between 40 and 90 ms a partial's level changes by -0.14 dB,
  the same on every strike to 0.02 dB).
* Part of the excitation is the same on every strike (Prism's Impulse): the "coherent part" (|mean complex amplitude|^2 over
  mean power) is 0.43 for the fundamental (0.58 at note 59 .. 0.25 at 76), 0.24, 0.17, 0.14 for partials 2-4, under 0.1 above.
* No detune between strikes: the fundamental of 48 strikes agrees to 0.001 cent. No vibrato, no LFO effect on level (the
  decays are straight lines in dB over 40 dB).
* **Partials** (table at note 61; `tab/s<pitch>.json` has every pitch, `prism_voices.json` the fitted values):

  | partial | ratio | level at the note-off, dB | change per semitone, dB | decay dB/s (T60 s) |
  |---|---|---|---|---|
  | 1 | 1.0002 | -10.2 | -0.08 | 15.3 (3.92) |
  | 2 | 2.0003 | -31.0 | -0.24 | 18.4 (3.26) |
  | 3 | 3.0004 | -32.3 | -0.24 | 22.1 (2.72) |
  | 4 | 4.003 | -35.3 | -0.34 | 26.6 (2.26) |
  | 5 | 5.018 | -37.0 | -0.34 | 32.0 (1.87) |
  | 6 | 6.081 | -40.5 | -0.38 | 38.6 (1.56) |
  | 7 | 7.267 | -42.0 | -0.43 | 46.4 (1.29) |
  | 8 | 8.694 | -46.0 | -0.44 | 55.9 (1.07) |
  | 9 | 10.463 | -48.7 | -0.38 | 67.3 (0.89) |
  | 10 | 12.542 | -53.1 | -0.36 | 81.0 (0.74) |
  | 11 | 14.692 | -54.6 | -0.42 | 97.3 (0.62) |
  | 12 | 16.552 | -57.8 | -0.53 | 117.1 (0.51) |
  | 13 | 17.843 | -59.3 | -0.47 | 140.7 (0.43) |
  | 14-18 | 18.50, 18.63, 19.00, 18.30, 18.39 | -62.5, -62.3, -70.2, -65.3, -68.9 | | 169 .. 354 |

  Laws: the decay rate grows by a factor **1.2025 per partial** and **1.0328 per semitone** (both hold to 0.1 % over the
  14 pitches); the levels fall in straight lines with pitch (residual 0.4-0.8 dB = the noise of 48 random strikes, so the
  lines are used, not the single values); the tuning is slightly stretched (fundamental -0.2 cent at note 59, +3.2 cents at
  76). Above the 13th the ratios fold back (Prism's "Multi" bend): five partials sit between 18.3 and 19.0, measured at notes
  71 and 76 where they separate. Further partials (20.3, 22.5, 25.6, 29.6) are below -72 dB and are left out.
* **While the key is down the partials do not decay**, they start their release decay at the note-off (94 ms): at note 61 the
  13th partial holds -59 dB for 94 ms, then falls at 141 dB/s.
* Onset: the fundamental is within 1 dB of its level 15 ms after the note-on (measured through a 30 ms analysis window).
* **6 voices, the oldest is taken**: with 6 other notes after it a note is cut at the 7th note-on (-22 dB to under -68 dB
  within 20 ms), with 5 it is not. So in every run the 1st and 2nd notes ring for 0.5625 s only, cut by the 7th and 8th.
* **The note that takes a ringing voice is louder**: the taken voice's resonators are not cleared *(the ensemble's Trig Zero
  option; inferred)*, what is left in them goes on at the new pitch. 96 runs of each kind against single strikes: 7th note
  +4.2 / +4.1 dB on the fundamental (run A / B), +2.9 / +1.9, +1.5 / +1.7, +1.2 / +1.6 dB on partials 2-4, nothing above;
  8th note +1.8 / +3.7, +2.3 / +2.2, +0.9 / +0.4, +0.3 / +0.9 dB. Notes 1-6: -0.3 dB (no effect). With the notes 0.3 s apart
  (the taken voice 1.8 s old) the effect is gone.
* Not used by the track, so only noted: velocity 1 is 4.1 dB under velocity 127 (peak); a held note decays about 1.6 dB/s
  while held; the level and the burst depend on the note's length through the release only.

### 2.3 The reverb

* *(Read in the ensemble file)* the reverb is the Core cell **"Metaverb 2.7b"** with ports Sz, HP, LP, Mix, L, R; Size, Lo
  Cut and Hi Cut go to it directly and Mix goes through a multiplier with itself (Mix squared). Compared module by module
  with the "Metaverb 2.7b" cell of AnimaMundi2_tips.ens — the one the addon's **`MetaVerb`** SynthDef was written from — the
  two differ only by the Reaktor 6 sample-rate bundle (9 modules of 4673); every other module and constant is the same.
* Measured mix law, on short pings (voice decay set to its minimum in a copy of the state): as saved = 0.5797 x dry +
  0.4226 x wet (residual -53 dB); 1 - 0.65^2 = 0.5775, 0.65^2 = 0.4225.
* Reverb decay after a ping: about 14 dB/s (RT60 4.3-4.6 s) from 130 Hz to 1.1 kHz, 17 dB/s at 2.2 kHz.
* It is modulated: the same note at another time gives another tail. Its LFO period is 1.271 s (see 4.4).

### 2.4 The output

* A soft clip after the reverb, memoryless: the same events with the mixer's Sum 14.33 dB lower give its curve point by
  point: **y = x - 4/27 x^3** for |x| <= 1.5, 1 beyond (residual of that law -47.6 dB, largest error 0.008). It works on
  every run: the voices sum to 1.5-2.0, the output peaks at -0.4 .. -1.1 dB.

## 3. The graph

```
EventADSR 1 (15 ch) --Out--> Noise.Levels                       exciter envelope x white noise
            \---------Out--> LinearGain 1 (x 0.65) ---+         the envelope itself = the part that is the same on every strike
Noise --------------------------------> AudioMerge (2 inputs) --> HPF --> LPF --> CustomResonatorFreqs (15 ch x 18 resonators)
EventADSR 2 "alive" (15 ch) --Out--> LinearGain 2.Gain          a voice Prism takes away is cut
CustomResonatorFreqs --> LinearGain 2 --> ChannelMapper (all on channel 1) --> ChannelDuplicator (2 ch: L = R)
  --> MetaVerb (2 ch) --> ClipMinMax (+-1.5) --+--> Arithmetic.In1 (Subtract) --> out (Prism's output level, 1:1)
                                               +--> UnaryOps (Cube) --> LinearGain 3 (x 4/27) --> Arithmetic.In2
```

**Voices.** One channel per pitch of the track (59 61 62 63 64 66 67 68 69 71 73 74 75 76) and pitch 73 a second time:
15 channels, each permanently tuned. Nothing has to be written per note except gates, and no voice is ever retuned. The same
pitch never sounds twice within 12 s on this track.

| node | parameter | value | where it comes from |
|---|---|---|---|
| EventADSR 1 | Attack / Decay / Sustain / Release / Peak | 0.01 / 25 / 0 / 1 ms, 1 | a burst: with its gate cut after 28-38 ms (below) the energy arrives in time as Prism's burst does (35 % by 5 ms, 58 % by 10 ms, 84 % by 20 ms; Prism's linear fall: 35, 60, 90 %) |
| Noise | Type White, Levels <- envelope | | independent noise per voice |
| LinearGain 1 | Gain 0.65 | | fitted: coherent part of the fundamental 0.43 (Prism 0.43) |
| AudioMerge | nInputs 2 | | noise + 0.65 x envelope |
| HPF | Freq = 0.8 x fundamental per voice (198 .. 528 Hz) | | keeps the burst's noise out of the octaves under the note (Prism's exciter Lo Cut does the same job) |
| LPF | Freq = 6 x fundamental per voice (1.48 .. 3.96 kHz) | | the same above the partials (Prism's exciter Hi Cut); fitted on the 8 kHz and 16 kHz bands during the burst |
| CustomResonatorFreqs | Partials 18; Freqarray, Decayarray, Amparray (270 values each); Levels, Mix, Send 1 | `prism_voices.json` | frequencies: measured per pitch. T60 = 60 / decay rate, the two laws of 2.2. Amplitudes: computed (not tuned by ear or by iteration) from the measured level of each partial, the envelope, the two filters' gains at the partial and Ringz's unit gain: `pmodel.py` |
| EventADSR 2 | 0.01 / 100 / 1 / 1 ms, 1 | | a gate with 1 ms edges |
| LinearGain 2 | Gain <- EventADSR 2 | | |
| ChannelMapper | Mapping 1 x 15, Gaincomp 0 | | Prism's voices are mono |
| ChannelDuplicator | N Chan 2, Idx 0 0 | | L = R into the reverb, as in Prism |
| MetaVerb | Size 0.73, Locut 0.305, Hicut 0.555, Mix 0.65 | the state's values, unchanged | same Core cell (2.3) |
| ClipMinMax, UnaryOps (Cube), LinearGain 3 (0.148148), Arithmetic (Subtract) | | | y = c - 4/27 c^3, c = x limited to +-1.5 (2.4) |

**Amplitude rule.** A resonator decays from its first sample; Prism's partial holds while the key is down. The amplitudes make
the level at the note-off equal to Prism's for the partials where that costs less than 0.7 dB of energy over the note
(partials 1-6 at the low pitches, 1-3 at note 76); the faster ones are set 0.7 dB above equal energy, which puts them under
Prism at the note-off (partial 9: -1.2 dB, 13: -5.1 dB at note 61) and above it at the onset.

**The voice-taking notes.** Pitches 74, 75, 76 are only ever the 7th or 8th note of a run on this track, so their voices carry
the measured boost in their amplitudes (partials 1-4: 75: +4.7 +2.5 +1.5 +1.7 dB; 76: +2.6 +2.7 +0.3 +0.95; 74: +4.2 +2.7
+0.3 +0.95). Pitch 73 is the 6th note of runs 1-4 and the 7th of runs 5-6: it has two voices, a plain one and the 15th
channel with +4.35 +2.5 +1.5 +1.7 dB, and `prism_plan` sends the note to the right one.

**How the notes drive it** (`gen_snippet.py`, as `sinus_graph` does): two MultiGate lanes of 15 rows, row = voice.

* `notes` — bound to Gate and Trigger of EventADSR 1 (one lane, both parameters, so they change in the same control block).
  Each note is a block at its start whose length is the voice's **burst length, not the note's**: 37.58 ms x 2^(-0.3 x octaves
  from note 60), 38.2 ms at note 59 .. 28.5 ms at 76, less one control block. 37.58 ms is Prism's exciter D1 fader (31.5 dB,
  id 970, measured range 0..80); the pitch law is the manual's Time Scale at the saved -0.15 *(inferred, not measured apart
  from the onset being a little faster on high notes)*. The note's own length (93.75 ms everywhere) only matters through the
  amplitude rule above; the snippet asserts it, and velocity 127.
* `alive` — bound to Gate and Trigger of EventADSR 2: from the note-on to the start of the 6th note after it (Prism's 6
  voices), else 7 s. On this track: notes 1 and 2 of every run 0.5625 s, the others 7 s.

SynthDef builds the app does not have yet and compiles on first use: `EventADSR15`, `AudioMerge15_2`,
`CustomResonatorFreqs15_18`, `ChannelMapper15`. The other ten are installed, and the installed files are byte-identical to
the ones these tests ran (`Noise15@type0`, `LinearGain15`, `LinearGain2`, `HPF15`, `LPF15`, `ChannelDuplicator2`, `MetaVerb2`,
`ClipMinMax2`, `UnaryOps2`, `Arithmetic2@operation1`).

Not run in the app. The offline drive sets the gates as the timeline does (values taking effect on control-block
boundaries); everything else in the graph is static.

## 4. Proof

All numbers are in `results/`; the script that makes each is named.

### 4.1 Single strikes: 48 of each of the 14 pitches, Prism against the graph's resonator stage (`cmp_tab.py`)

| partial | frequency, largest error | decay rate, largest error | level at the note-off, graph - Prism, mean over pitches | energy over the note, graph - Prism | coherent part, graph / Prism | spread of a strike, graph / Prism |
|---|---|---|---|---|---|---|
| 1 | 0.00 cent | 0.10 % | +0.15 dB | +0.34 dB | 0.41 / 0.43 | 4.7 / 5.2 dB |
| 2 | 0.00 | 0.07 | +0.18 | +0.42 | 0.20 / 0.24 | 4.9 / 5.5 |
| 3 | 0.00 | 0.29 | -0.06 | +0.27 | 0.08 / 0.17 | 5.5 / 5.5 |
| 4 | 0.00 | 0.13 | +0.03 | +0.49 | 0.06 / 0.14 | 5.7 / 5.5 |
| 5 | 0.00 | 0.11 | -0.20 | +0.41 | 0.05 / 0.10 | 5.4 / 5.5 |
| 6 | 0.00 | 0.07 | -0.33 | +0.55 | 0.04 / 0.06 | 5.4 / 5.4 |
| 7 | 0.00 | 0.09 | -1.01 (by the rule) | +0.16 | 0.03 / 0.06 | 5.8 / 5.7 |
| 8 | 0.00 | 0.07 | -1.78 | -0.18 | 0.04 / 0.06 | 5.6 / 5.4 |
| 9 | 0.00 | 0.10 | -1.87 | +0.33 | 0.02 / 0.05 | 6.1 / 5.2 |
| 10 | 0.00 | 0.36 | -2.89 | +0.07 | 0.02 / 0.04 | 5.3 / 5.1 |
| 11 | 0.00 | 0.32 | -4.11 | -0.20 | 0.02 / 0.03 | 5.0 / 5.8 |
| 12 | 0.00 | 0.26 | -5.76 | -0.58 | 0.02 / 0.03 | 5.4 / 5.9 |
| 13 | 0.00 | 0.23 | -6.49 | -0.51 | 0.02 / 0.03 | 5.6 / 5.1 |

Per pitch the level of a partial scatters by 0.3-0.8 dB around these means on both sides: 48 random strikes fix a mean
power to about 0.6 dB. Per pitch (fundamental and 2nd partial at the note-off; energy of partials 1-13 together):

| pitch | fundamental Hz (cents from equal temperament) | partial 1, Prism / graph dB | partial 2 | T60 of partial 1, Prism / graph s | energy of the note, graph - Prism dB |
|---|---|---|---|---|---|
| 59 | 246.91 (-0.20) | -9.6 / -10.5 | -30.1 / -30.0 | 4.181 / 4.182 | -0.70 |
| 61 | 277.23 (+0.29) | -10.4 / -9.5 | -30.5 / -30.8 | 3.918 / 3.921 | +0.94 |
| 62 | 293.73 (+0.37) | -10.2 / -9.1 | -30.8 / -31.1 | 3.796 / 3.796 | +1.21 |
| 63 | 311.25 (+0.66) | -10.7 / -9.8 | -32.3 / -31.3 | 3.678 / 3.675 | +0.98 |
| 64 | 329.79 (+0.83) | -10.5 / -10.0 | -31.9 / -31.3 | 3.558 / 3.559 | +0.70 |
| 66 | 370.26 (+1.26) | -10.6 / -9.9 | -33.2 / -32.1 | 3.339 / 3.336 | +0.96 |
| 67 | 392.32 (+1.43) | -11.1 / -11.3 | -32.4 / -32.8 | 3.233 / 3.230 | -0.10 |
| 68 | 415.70 (+1.64) | -10.3 / -10.6 | -33.5 / -33.6 | 3.124 / 3.128 | -0.04 |
| 69 | 440.46 (+1.82) | -11.3 / -10.9 | -32.5 / -33.4 | 3.029 / 3.028 | +0.54 |
| 71 | 494.51 (+2.21) | -10.3 / -11.6 | -33.1 / -32.9 | 2.839 / 2.839 | -1.13 |
| 73 | 555.20 (+2.60) | -10.5 / -10.4 | -34.4 / -33.3 | 2.662 / 2.662 | +0.45 |
| 74 | 588.28 (+2.80) | -10.7 / -12.3 | -33.2 / -33.9 | 2.575 / 2.577 | -1.25 |
| 75 | 623.33 (+3.00) | -12.0 / -11.9 | -33.9 / -33.9 | 2.496 / 2.495 | +0.39 |
| 76 | 660.48 (+3.20) | -11.8 / -10.3 | -35.2 / -34.4 | 2.415 / 2.416 | +1.64 |

(Single strikes, so without the voice-taking boost of 74-76. The +-1 dB per pitch is the draw of 48 strikes on each side;
the mean over the pitches is +0.33 dB. The graph's levels are computed from lines fitted through all 14 pitches, not from
each pitch's own value.)

### 4.2 The first 200 ms (`onset.py`, `results/onset.txt`, `results/keydown_fluct.txt`)

Mean level of a partial against time, graph - Prism, note 59: fundamental +0.9 dB at 0 ms, +0.6 at 10 ms, +0.1 at 30 ms,
-0.5 at 70 ms, -0.8 from 90 ms on (this pitch's draw is 0.9 dB low, see the table above); 5th partial +1.8, +1.2, +1.3,
+0.7, +0.2. The shape error is the amplitude rule's: +1 dB on the fundamental at the onset, gone by the note-off.
Inside a note, 40 ms to 90 ms: Prism's fundamental moves -0.14 dB (the same on every strike to 0.02 dB), the graph's
-0.5 .. -1.1 dB (its release decay, the same on every strike to 0.02-0.26 dB): both are clean tones after the burst.
During the burst, band levels of the low five pitches, graph - Prism: 250 Hz .. 4 kHz +0.7 .. +1.4 dB, 63 / 125 Hz +4.3 / +3.1 dB
(at -65 / -46 dB), 8 kHz -4.4 dB, 16 kHz -15 dB (at -61 / -79 dB) (`filt_scan.py`). Without the two filters those bands were
17 dB (63 Hz) and 26 dB (16 kHz) above Prism.

### 4.3 The voice-taking notes (`steal_fit.py`, 96 runs of each kind, reverb off)

Level of each note's partials 150 ms after its note-on, graph - Prism: notes 1-6, partials 1-6: mean -0.2 dB, scatter
0.64 dB (the noise of two sets of 96); note 7: -0.6 / -0.4 dB on the fundamental (run A / B), note 8: -0.6 / 0.0 dB;
partials 2-4 of notes 7-8 between -1.8 and +0.6 dB.

### 4.4 The reverb

* Same Core cell (2.3), same mix law (2.3).
* Prism's own dry pings (5 pitches, 131 Hz .. 2.2 kHz) through `MetaVerb2` against Prism's reverb: level per 250 ms window over
  4 s within -1.1 .. +1.8 dB, no trend (mean of the 80 windows +0.1 dB) (`mvblip.py`).
* With MetaVerb's LFO started at the right moment the first 250 ms of a ping **null at -20 .. -24 dB** (and +2.6 dB at the
  wrong moment): the early reflections are sample-close. After half a second the two are uncorrelated (`lfo_scan.py`).
* Prism's own dry voices (its soft clip undone) through the graph's reverb and soft clip, against Prism as saved, 96 runs of
  each kind with the runs meeting every LFO phase (`chain_runs.py`): whole level L / R **-0.04 / -0.11 dB (run A), 0.00 /
  -0.02 dB (run B)**; per window 0-1, 1-2, 2-3, 3-4, 4-6, 6-8 s: -0.02 -0.23 +0.08 +0.36 +0.27 -0.01 dB (A), -0.08 +0.14 +0.27
  +0.56 +0.88 +0.42 dB (B).
* The same with every run at one LFO phase (runs 8.0 s apart = 6.0007 periods of MetaVerb's LFO): 0-1 s +0.07 / -0.21 dB,
  then +0.4 .. +1.3 dB from 1 s on. Moving Size by 0.005 turns that into -1.2 dB: for near-pure tones at fixed frequencies the
  late level depends on where the reverb's modes fall, and on that the SynthDef and the cell are not the same to the sample.

### 4.5 The soft clip

Law against the measured curve: -47.6 dB (2.4). Peak of the runs: Prism -0.63 / -0.43 dB (dry A / B), -1.10 / -0.98 dB (as
saved); graph -0.46 / -0.33, -1.02 / -1.09 dB. Without the clip the graph peaked 1.5 dB above Prism.

### 4.6 Runs of 8 notes, 96 on each side (`cmp_runs.py`, `results/cmp_runs.txt`)

Reverb off (runs 8 s apart) and as saved (9.14 s apart, so that the runs meet every phase of the reverb's LFO); the graph
with its own noise. Mean over the runs; in brackets the difference over its standard error.

| | run A dry | run A saved | run B dry | run B saved |
|---|---|---|---|---|
| RMS L (R when saved) | -0.02 (-0.1) | -0.04 (-0.2), R -0.16 (-0.6) | -0.18 (-0.9) | -0.39 (-1.6), R -0.56 (-2.3) |
| peak | +0.17 | +0.08 | +0.10 | -0.11 |
| band 125 Hz | +0.62 | -0.31 | -0.82 | -0.68 |
| 250 | +0.33 | -0.73 | -0.35 | +0.29 |
| 500 | -0.58 | -0.10 | -0.32 | -0.97 (-3.0) |
| 1 k | +0.30 | +0.60 (+3.3) | -0.15 | -0.15 |
| 2 k | -0.13 | +0.09 | -0.07 | -0.36 |
| 4 k | +0.16 | +0.57 | -0.43 | +0.12 |
| 8 k | +0.06 | -0.21 | -0.36 | -0.49 |
| 0-50 ms | +1.23 (+2.5) | +0.28 | +0.33 | +0.67 |
| 50-100 ms | +0.40 | -0.63 | -0.91 | -0.15 |
| 0.1-0.5 s (4 windows) | -0.06 .. +0.72 | -0.50 .. +0.20 | -0.80 .. -0.04 | -0.36 .. +0.44 |
| 0.5-1.0 s (4 windows) | -0.69 .. +0.17 | -0.28 .. +0.07 | -0.45 .. -0.07 | -1.06 (-3.4) .. -0.12 |
| 1-2 s (2 windows) | -0.56, -0.47 | -0.30, -0.46 | -0.22, -0.16 | -0.81, -0.59 |
| 2-4 s (2 windows) | -0.36, -0.20 | -0.20, +0.11 | -0.14, -0.20 | -0.84, -0.69 |
| 4-8 s (2 windows) | -0.21, -0.39 | -0.04, -0.33 | -0.36, -0.76 | -0.36, -0.78 |
| L/R correlation 0-0.2, 0.2-1, 1-3, 3-6 s: Prism | 1 | 0.92 0.60 0.04 -0.03 | 1 | 0.91 0.63 0.17 0.00 |
| the same: graph | 1 | 0.91 0.61 0.10 -0.01 | 1 | 0.91 0.64 0.15 -0.00 |
| L - R dB: Prism / graph | 0 / 0 | -0.07 / +0.05 | 0 / 0 | -0.60 / -0.43 |
| spread of a run's RMS: Prism / graph | 1.40 / 1.35 | 1.65 / 1.56 | 1.40 / 1.18 | 1.66 / 1.75 |

Run B as saved with two more noise seeds for the graph: L -19.48, -19.46 dB, R -18.93, -18.82 dB (Prism -19.34 / -18.74,
its own standard error 0.17): the -0.4 / -0.6 dB above is mostly that seed.

The comparison's floor, Prism against itself (`cmp_self.py`, runs 1-48 against 49-96): level features differ by 0.22-0.44 dB
on average and 0.65-1.15 dB at most. With 96 against 96 expect about 0.7 of that.

### 4.7 The whole passage (`cmp_pass.py`)

*Passage-sized draws* (4 runs of kind A + 2 of kind B out of the 96-run sets, 24 on each side), and where Prism's own
render of the track falls (`results/cmp_pass_pseudo.txt`):

| | Prism draws, mean (sd) | graph draws, mean (sd) | difference | Prism's render of the track | its place among Prism's own draws |
|---|---|---|---|---|---|
| RMS L | -19.18 (0.70) | -19.33 (0.49) | -0.15 | -20.31 | -1.6 sd |
| RMS R | -18.91 (0.69) | -19.20 (0.54) | -0.30 | -20.02 | -1.6 sd |
| peak | -0.18 (0.26) | -0.10 (0.14) | +0.08 | -0.29 | -0.4 |
| bands 125 .. 8 k | | | -0.74 -0.65 -0.14 +0.39 -0.02 +0.29 -0.24 | | -0.4 -1.2 -1.5 +1.3 -1.1 +0.1 +0.9 |
| level 0-0.75, 0.75-2, 2-4, 4-8 s | | | -0.16 -0.31 -0.07 +0.14 | -12.4 -15.8 -32.6 -59.7 | -1.1 -1.8 -1.8 -2.1 |
| L/R correlation 0-0.2, 0.2-1, 1-3, 3-6 s | 0.91 0.61 0.07 -0.01 | 0.91 0.62 0.11 -0.02 | | 0.91 0.64 0.20 -0.03 | |

The offline render of the track itself (plugin loaded 0.5 s before the first note, always the same draw: rendered twice,
identical to the sample) is a quiet draw of Prism: 1.1 dB under its own average. In REAPER the plugin has been running since
the project's start, so the song's stem is yet another draw; none of them is "the" reference.

*The track's notes through the graph*, 24 noise seeds (`results/cmp_pass_0.085.txt`): RMS L / R -19.04 / -18.55 dB (sd 0.7,
range -20.7 .. -17.8 / -20.2 .. -17.2); Prism's render -20.31 / -20.02 sits at -1.8 / -1.9 sd of them. Per run the graph gives
-19.4, -19.1, -18.8, -18.8, -19.0, -18.9 dB (sd 1.1-1.9); Prism's six runs are -22.4, -21.1, -17.8, -21.1, -19.2, -21.0. Bands
within 1.7 sd. Level 2-4 s / 4-8 s after each run: graph -30.1 / -56.4 dB, Prism -32.6 / -59.7 dB (-2.1 / -2.6 sd): see 5.2.

## 5. What still differs, and why

1. **The first 94 ms of every partial.** Prism's partial holds its level while the key is down and then decays; a `Ringz`
   resonator decays from the start. Result: fundamental +1 dB at the onset falling to 0 at the note-off; partials 7-13
   +2 .. +4.5 dB at the onset and -1 .. -6.5 dB from the note-off on (they are 32-50 dB under the fundamental and gone within
   0.4-1.3 s). Band levels over a run are unaffected (4.6). An earlier version kept the exciter noise on at a low level for
   the whole 94 ms: that gave the right mean level during the key-down but each partial's level wandered by 2-5 dB inside
   the note (Prism: 0.02 dB), which is the wrong character for a clean tone; it was dropped.
2. **The reverb's late tail when the runs come at one LFO phase.** MetaVerb's LFO period is 1.3331 s and the track's runs are
   12 s = 9.001 periods apart: in the graph all six runs meet the reverb at the same phase. Prism's LFO period is 1.271 s
   (measured, 4.4 % shorter; with a scratch copy of MetaVerb whose LFO runs 1.046 times faster the first 250 ms null at
   -20, -24, -15, -10 dB for pings at 0.5, 8.5, 16.5, 24.5 s, against -24, +2, +2, +2 dB for MetaVerb as installed), so
   in Prism the phase moves on by 0.44 period from run to run. With Prism's own voices as input the graph's reverb stage gives
   the passage 0.2 / 0.7 dB more level (L / R) and +1.6 / +2.1 dB at 2-4 / 4-8 s after each run, at four LFO phases alike
   (`chain_det.py`); with the LFO-rate prototype +0.2 / +0.25 dB and +0.85 / +1.4 dB (`proto_chain.py`). Averaged over
   phases there is no such offset (4.4: 0.0 dB on the level, +0.1 .. +0.9 dB on the late windows). So on this track expect
   the graph's tail, 2-8 s after each run and 30-60 dB under the run's peak, about 1-2 dB above Prism's.
3. **The reverb is the same algorithm, not the same samples**: the null holds for 250 ms (4.4). Which pitches the tail favours
   at a given moment differs; the level, decay, spectrum and stereo statistics do not (4.6).
4. **The part that is the same on every strike** is right for the fundamental (0.41 / 0.43) and too small for partials 2-4
   (0.20, 0.08, 0.06 against 0.24, 0.17, 0.14): the graph's is a step (the envelope), Prism's an impulse with a flatter
   spectrum. It only narrows the strike-to-strike spread of those partials (graph 4.9-5.7 dB, Prism 5.5 dB: no visible effect).
5. **The voice-taking boost is a fixed number of dB** per voice. In Prism it is what the taken note left behind, so it varies
   with that note's level; the mean is matched (4.3).
6. **Partials above the 18th** (ratios 20.3 .. 29.6, under -72 dB, gone in 0.1 s) are not there.
7. **Only what the track plays is fitted**: 14 pitches, velocity 127, 93.75 ms notes, runs of 8. Another pitch, velocity or note
   length needs its own table (`pmodel.py` makes it from strikes rendered by `r_strikes.py`); the snippet asserts all three.
8. Not checked: the graph inside the app (it has not been loaded there), and REAPER's stem (no copy of it exists any more).

## 6. What a new or changed SynthDef would add

Nothing here is needed for the numbers of section 4. In order of what it would buy:

1. **MetaVerb's LFO rate** (a change to an existing SynthDef, one constant). Measured on Prism at 44.1 kHz and Size 0.73: the
   LFO runs 1.046 times faster than `0.66 * (sr / 4) / 9700`. Prototype in scratch only (`proto/metaVerbX.scd`: MetaVerb with a
   multiplier on that rate; `proto_lfo.py`, `proto_chain.py`): the reverb then follows Prism's for 25 s instead of one ping
   (numbers in 5.2), and on the track's passage the excess of the late tail halves (+2.1 -> +1.4 dB at 4-8 s, R level +0.7 ->
   +0.25 dB, L/R correlation at 1-3 s 0.07 -> 0.14, Prism 0.20). Whether the rate depends on Size in the cell was not read;
   AnimaBox uses the same maths and would want the same check. It would also stop the track's runs from all landing on one
   LFO phase.
2. **A resonator that holds while a gate is up** (a `CustomResonatorFreqs` variant with a second decay array used while a
   per-channel gate is high, or a hold input on the bank): removes difference 5.1 entirely — every partial flat for 94 ms,
   then its release — and with it the amplitude rule. Gain: the onset errors of 4.2 (fundamental 1 dB, upper partials up to
   4.5 dB at the onset and 6.5 dB after the note-off) go to the measurement noise. Not prototyped: the size of the error it
   removes is measured, not the result.
3. **A modal voice with Prism's own allocation** (6 retuned voices whose resonators keep their state when taken): the boost of
   5.5 would follow the taken note instead of being a mean, any pitch and run length would work without a table per pitch,
   and the 15-channel layout would shrink to 6. No level gain on this track.
4. A one-node cubic soft clip would replace four nodes; no change in sound (the four already give the law to -47.6 dB).

## 7. Files

Everything needed to redo this is here; renders are not (4 GB). `./setup.sh <scratch folder>` rebuilds a working folder
(scripts, the saved state, VSTPlugin host SynthDef, the SynthDef builds; checked: a fresh folder renders both Prism and the
graph). Python: `/opt/homebrew/bin/python3.14` (numpy only).

| | |
|---|---|
| `gen_snippet.py`, `prism_voices.json` | the function for gen.py and its data (self-test: `python3.14 gen_snippet.py`) |
| `pmodel.py`, `graph.py`, `export.py` | the fit (measurements -> resonator tables), the graph for scsynth -N, the JSON writer |
| `tab/s<pitch>.json`, `boost.json` | Prism's partial tables per pitch (48 strikes), the voice-taking boosts |
| `plib.py`, `nrtlib.py`, `scr.py`, `state.py` | Prism offline, SynthDef graphs offline, rewriting controls of the saved state |
| `r_*.py` | Prism renders: single notes, dry strikes, runs (8 s, 9.14 s, 12 s sets), the passage, voice-taking tests, reverb pairs |
| `scan.py`, `controls_named.json` | one control moved at a time; the controls the extractor named, with the saved values |
| `fitpart.py`, `partials.py`, `het.py`, `an.py` | partial analysis |
| `m_strikes.py`, `m_runs.py`, `all.sh` | the graph on the same events; `all.sh` redoes every graph-side result |
| `cmp_tab.py`, `cmp_runs.py`, `cmp_self.py`, `cmp_pass.py`, `steal_fit.py`, `onset.py`, `filt_scan.py` | section 4 |
| `softclip.py`, `mvblip.py`, `lfo_scan.py`, `chain_det.py`, `chain_runs.py`, `chain_scan.py`, `revsys.py`, `mvtest.py` | soft clip and reverb tests |
| `proto/metaVerbX.scd`, `proto_lfo.py`, `proto_chain.py` | the LFO-rate prototype (scratch only; not a repo SynthDef) |
| `results/` | the printed output of all of the above |
| `listen/` | section 1 |

Notes from the rig: a synth created at time 0 of an NRT score can read garbage on its input bus (MetaVerb blew up to 1e33):
effects start at 0.01 s here. Prism's noise generator is seeded at load, so a render is repeatable only for identical
event times.
