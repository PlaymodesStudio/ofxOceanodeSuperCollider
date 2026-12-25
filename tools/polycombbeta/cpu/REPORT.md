# polycombBetaBox CPU: where it goes, and how to cut it without changing the sound

§1–5 are the evaluation (nothing in the app, the node or the installed builds was changed then); §6 is what was
implemented afterwards (C, then A + C). The prototypes (SynthDef variants,
an Option A voice def, a scratch OceanodeAnalog) live in the scratch folder (`CPUEVAL_DIR`, default
`/private/tmp/claude-501/s/082639364471/scratchpad/cpueval`); the scripts are in this folder.

**Method.** All renders are NRT on the installed scsynth (3.14.1, 44.1 kHz, block 64). CPU is the scsynth process's
own CPU time (rusage user+sys), minus an empty render with the same definitions loaded, as a % of one core. Runs are
foreground, best of 2. Repeatability is ±0.05 %. Stubbing a single stage moves the graph layout, so single-stage
numbers are good to about ±0.3 %. "SANTI scenario" is `santi1/beta_render.py`'s score: 45 s, 2 ch, dry, the shared
LFO synths and routes, `\modon 3`, Pitch 60 → 55 at 25 s. Its totals include the modulation synths on both sides, as
in the earlier table. "Generic scenario" is `compare.py`: 20 s, 2 ch, drone, Pitch 57 → 52 at 10 s, `\modon 0`.

---

## 1. Where Beta's CPU goes

The SynthDef has 17 670 UGens per synth: 16 600 at control rate and 1 042 at audio rate. All 24 voices and every
alternative stage are computed whatever is selected: `Select.ar` and `Select.kr` pick a result after every input
has run.

**Voices** (`prof.py`, Selected/0 "pendulun", Loop 1.7, generic scenario, % per instance):

| nv (built voices) | 1 | 4 | 8 | 12 | 16 | 24 |
|---|---|---|---|---|---|---|
| CPU | 0.54 | 1.70 | 3.33 | 4.88 | 6.34 | 8.96 |
| same, audio stages stubbed | 0.27 | 0.71 | 1.41 | — | 2.58 | 3.42 |

The cost is linear: **0.17 % fixed + 0.37 % per voice**. Of the per-voice part, 0.23 is audio and 0.14 is control rate.

**Stages** (24 voices, 8.96 % in all; each stage stubbed or its block never built):

| stage | % | per voice | note |
|---|---|---|---|
| the three comb circuits | 3.35 | 0.14 | Comb2 0.93 + its 3 `OnePole.ar` 0.77, Color 0.58, Loop 1.7 1.06. **Only one of them is heard** (271 of 365 presets: Loop 1.7) |
| … of which per-sample `pow` / `tan` (Comb2 shelf) and `cos` / `sin` (Loop 1.7 equal-power mix) | 0.9 | | the inputs are control rate: the same value is recomputed 64× per block |
| oscillator (PolyCombOsc) | 1.10 | 0.046 | |
| other audio (pre/post SVF4, ring, shaper, saturator, tremolo multiplies, pan, SubOSC, HP) | ≈1.1 | | each stage alone is within noise; the unused Box filters and shaper already idle |
| PITCH block (control rate, 6 322 UGens) | 1.15 | 0.048 | every Tonal Mode (Sequence, Harmonic, the three 1.7 laws, 6/7) computed for 24 voices every block |
| POLY LFO 1/2 + DELTA (3 457 UGens) | 0.88 | 0.037 | |
| per-voice modulation reads (866 UGens) | 0.11 | | |
| remaining control rate (tremolos, cutoffs, mixes, pan gains, MONO LFOs, envelopes; 5 873 UGens) | 0.94 | | part of it is the fixed 0.17 |

A control-rate UGen costs about 2–3 ns per block, a binary op at audio rate about 4.5 ns per block (SIMD), and an
`OnePole.ar` about 92 ns per block (`micro.scd`). Roughly **62 % of the cost is audio, of which most is the two
unheard comb circuits, and 37 % is control-rate arithmetic repeated 24×.**

**Compared with PolycombBox:** PolycombBox runs one synth per stage, each built for N voices
(`PCPitch<N>`, `PCOsc*<N>`, `PCCombR<N>` …, chained on 32-lane buses). Only the chosen stage types are made, and parts
that are off are paused. So it pays for N voices and one comb, where Beta pays for 24 voices and three combs. Once
Beta does the same (§3, X+C), the cost per voice is about the same on both: about 0.52 % per voice for Beta and
0.58 % for PolycombBox in the SANTI scenario.

---

## 2. Option A: one voice per synth, N instances

**Prototype** (`opta.py`): the .scd turned into `PCBVoice<n>`, where `\vi` says which of the 24 voices the synth is,
plus `PCBOut<n>`, the outputs' high-pass once. Each voice writes to a private bus.

**What crosses voices, and how the prototype handles it:**

| crosses voices in the 24-voice def | in Option A |
|---|---|
| voice-indexed arrays: `\pgeo` place, `\ext` notes, 1.7 detune table column, modulation channel (`\modon` 2/3), "first voice lower" | `Select.kr(\vi - 1, …)`; the arrays stay node-computed and are sent once to all voices (an `/n_set` on a voices group) |
| `\pset` / `\pseq` / `\ptab` | unchanged, the same to every voice. `\ptab` is written into a LocalBuf with a 396-value `BufWr` every block, in every synth: in a real build it becomes a server Buffer |
| the ONE random octave / key / transpose drawn per note or tick for all voices | a hash of the draw count and a per-node seed, the same in every voice (checked uniform). A real build draws it in the shared synth |
| per-voice draws (detune, random index, LFO rate/phase, tremolo rates, pan place, random post filter) | the same UGens, so the same distributions, drawn in another order |
| Level/Amp modulation (divided by the largest factor, Amp multiplied by it) | the product is the voice's own factor: each voice applies its own, and nothing is shared |
| Pitch / Comb Pitch / Vib A modulation (the first channel in the Global Pitch, others add the difference) | the voice adds (own − first channel) |
| pan laws relative to the voices (V / Voices, Box spread compensation) | from `\vi` and `\voices`: no state is shared |
| `/ voices` normalisation | per voice, from `\voices` |
| amp envelope × Level × MONO LFO Amp × Output Gain | linear after the sum, so applied per voice (the same deterministic envelope in every voice) |
| outputs' 8.18 Hz high-pass / LeakDC | `PCBOut` (shared) |
| SubOSC (follows the summed output's peak; 55 presets) | **not prototyped**: it must go in the shared synth with the Global Pitch |
| ModGate24 / Drone / `\gate` | unchanged: the gate goes to every voice. The modulation synths are untouched |
| `\mbox` target blocks | 24 channels each (fixed a stride bug found by the test) |

**CPU** (SANTI scenario, % of one core):

| sound | voices | PolycombBox | Beta now | A, prototype | A, prototype + C | **A proper ≈ X** | **A proper + C ≈ X+C** |
|---|---|---|---|---|---|---|---|
| MASS | 4 | 2.21 | 10.72 | 3.67 | 3.30 | 3.10 | **2.75** |
| MOVING SAWS | 6 | 3.64 | 10.62 | 5.56 | 5.00 | 4.67 | **4.17** |
| MOVING SAWS2 | 6 | 3.81 | 10.98 | 5.65 | 5.11 | 4.77 | **4.23** |
| CRUSTACIS | 14 | 7.31 | 11.41 | 10.99 | 9.71 | 8.61 | **7.34** |
| Grisey | 14 | 7.96 | 12.52 | 11.51 | 10.35 | 9.09 | **7.94** |
| TREMOLO | 16 | 11.47 | 15.57 | 15.95 | 14.44 | 12.78 | **11.30** |

The literal "1-voice def × N" prototype is worse than a voice-count build (column X) by 0.17 % per voice. That is
the fixed part (MONO LFOs, envelopes, clocks, six LocalBuf tables, the 396-value `BufWr`) duplicated in every voice.
A real Option A moves that part into one shared synth. The overhead per synth is not measurable (48 extra synths:
0.000 %), so **A proper ≈ X, the def built for exactly N voices**, measured directly.

**Sound:**
- *Structure, sample for sample* (`derand.py`): with every random draw switched off, Option A against the current
  build on 26 presets (20 Selected / Classic / 2018 presets of 8–24 voices and all three combs, plus the 6 Santi
  presets) differs by ≤ −128 dB re peak and ≤ −134 dB rms. That is float rounding of the voice sum.
- *With randomness, statistics* (`stats_generic.py`, `santi_stats.py`, `compare.equiv`): a measure is flagged when it
  differs by more than its tolerance (level 0.5 dB, bands 1.5 dB, centroid 0.5 st / 25 %, AM 0.05, L-R 0.5 dB,
  chroma 0.95, pitches 0.1 st) and by more than 3 standard errors over the seeds. The same test, current against
  current with other seeds, is the null:
  - **SANTI scenario, 6 seeds:** all six OK, and the null flags nothing.
  - **Generic, 20 presets, 6 seeds:** 8 flagged; the null flags 8 too. These are random presets (random index,
    chaotic Color loops) where seeds alone move chroma and bands by many dB.
  - **The 8 again with 12 seeds:** 4 flagged against a null of 3. The largest is 2018/50 "LOW" (Color, fb 0.99): its
    80–160 Hz band is higher in the second note. A single synth with only the hashed shared draw shows the same shift
    (`lowtest.py`), so it comes from the draw values (octave jumps), not from the voice split.
- **Not bit-identical** (draw order), so the seeded null tests (`nulltest.py`) cannot vouch for an Option A build.
  The derandomised null plus the seed statistics take their place.

**Pausing silent voices:** Beta has ONE amp envelope for all voices, so all voices fall silent together. Pausing is
per node: the whole synth, or the voices group, pauses after the release. That works the same for every option, so
pausing is not an advantage specific to A. A's per-voice synths only pay off with real polyphony (an Extra Voices
pool), which Beta does not have.

**Node side** (`scPolycombBetaBox.h` today: one `ofxSCSynth`, controls set on it, Gate/Pitch cables `/n_mapan`):
- The voices go in one group. Every control and mapping is sent to the group, so the send code changes little.
- `\vi` is set at creation.
- A Voices change creates or frees voice synths without restarting the others. Today's "Voices moves without
  restarting anything" is kept.
- New: a shared synth (MONO LFOs, envelopes, clocks, shared draws, Global Pitch, SubOSC, output HP), its kr buses, a
  Buffer for `\ptab`, and an order inside the root group (shared → voices → out).
- PolycombBox's `createAll` / `updateParts` shows the create/free pattern.
- Effort about 3–4 days with tests.

---

## 3. Option B: voice-count builds of the single def

| | 4 | 8 | 12 | 16 | 24 (today) |
|---|---|---|---|---|---|
| def size per channel count | 175 KB | 288 KB | 402 KB | 516 KB | 744 KB |
| build time per channel count | 0.6 s | 0.9 s | 1.3 s | 1.7 s | 2.6 s |

CPU (SANTI scenario; B = the smallest of 4/8/12/16/24 that holds the voices, X = exactly N):

| sound | v | Beta now | B (ladder) | B + C | X | X + C | PolycombBox |
|---|---|---|---|---|---|---|---|
| MASS | 4 | 10.72 | 3.16 | 2.81 | 3.10 | 2.75 | 2.21 |
| MOVING SAWS | 6 | 10.62 | 5.52 | 4.84 | 4.67 | 4.17 | 3.64 |
| MOVING SAWS2 | 6 | 10.98 | 5.63 | 4.90 | 4.77 | 4.23 | 3.81 |
| CRUSTACIS | 14 | 11.41 | 9.29 | 7.85 | 8.61 | 7.34 | 7.31 |
| Grisey | 14 | 12.52 | 10.03 | 8.57 | 9.09 | 7.94 | 7.96 |
| TREMOLO | 16 | 15.57 | 12.91 | 11.48 | 12.78 | 11.30 | 11.47 |

- **B is not bit-identical.** Removing voices removes their Rand/TRand UGens, so the server's random sequence lands on
  other draws. Seeded nulls: 2018/3 differs by 0.52 (peak 0.45), 2018/13 by 0.52, and Selected/0 at 16 voices by 0.28
  (only the pan draw). Only presets with no randomness null (2018/19). With draws switched off it is exact
  (`derand.py B`: 0 on all 26). So B is statistically equal, like A.
- **Cost:**
  - Disk: the ladder adds 1.38 MB per channel count. The PolycombBetaBox folder grows about 2.9× (22 MB → about
    63 MB for the 23 counts).
  - Compile: about 7 s per count instead of 2.6 s.
  - scsynth RAM: with "Load Only Used SynthDefs" only the variant in use is loaded; with eager loading this node's
    defs take about 2.9× the RAM. Load time is a few ms either way.
- Crossing a ladder step with Voices means a new synth: the sound restarts and redraws. Today Voices moves freely.
- **No gain for 24-voice presets: that is 289 of the 365 presets.**
- Effort: about 1 day (the def name by voice count in `synthdefFile`, a rebuild at ladder steps, install sizes).

---

## 4. Option C: cheaper stages, same samples

| change | where | sound |
|---|---|---|
| **C1 idle the two unheard comb circuits** (and Comb2's input/output OnePoles) | an "active" input on ReaktorComb2 / ReaktorColorComb / ReaktorComb.arLegacy (zeros out, state kept, as ReaktorSVF4 and PolyCombBoxFilter already do); the .scd passes `combtype == k` | **bit-identical** |
| **C2 hoist per-block constants** | ReaktorComb2: `pow(10, shelfdb/20)` and `tan(pi·fs/sr)` once per block when those inputs are not audio rate; ReaktorComb legacy: `cos`/`sin` of the mix likewise (`hoist.patch`) | **bit-identical** |

Proof (`cnull.py --all`): **all 365 presets**, seeded, 20 s, current build + installed plugin against the pruned def
(what C1 gives) + the hoisted plugin: **0 difference on every sample** (null depth −∞). The scratch plugin built from
the unmodified source also renders identically to the installed one.

CPU, generic scenario (per instance):

| preset | comb | Beta now | C2 only | C1 only | C1 + C2 |
|---|---|---|---|---|---|
| Selected/0 pendulun (24 v) | Loop 1.7 | 9.03 | 7.97 | 6.75 | **6.25 (−31 %)** |
| 2018/19 particles of fear (23 v) | Comb2 | 7.99 | 6.98 | 6.28 | **5.80 (−27 %)** |
| 2018/3 no worries (11 v) | Color | 8.99 | 8.04 | 6.21 | **6.19 (−31 %)** |

SANTI scenario: column C of §3 (MASS 10.72 → 8.50 … TREMOLO 15.57 → 13.33).

**Further, statistically equal, not prototyped as code** (upper bounds from §1, where the block was never built):
- **C3 the PITCH block mostly in the node:** up to −1.15 % at 24 voices (−0.048 per voice). The node already computes
  the map at frame rate (`scPolycombBetaPitch.h`). Only the selected law would be computed, and only the per-note
  random index, detune draws, clocks, glide and vibrato would stay on the server. Alternatively, one multi-voice
  C++ UGen.
- **C4 the POLY LFOs + DELTA as one C++ UGen:** up to −0.88 % at 24 voices.

Both change the draw order (statistics, not samples). Together with C1+C2 they would bring a 24-voice preset to
about 4.2 %. They go naturally with the GUI simplification: fewer modes in the SynthDef means less control-rate
work.

Not recommended:
- Cubic → linear delay interpolation in the combs: audible HF loss in long rings.
- Running the pitch chain every n blocks: stepped vibrato and glides.

C1 side notes:
- Switching Comb Type while a note sounds starts the new loop from silence. Today the unheard loops keep ringing
  underneath.
- If the idle UGens allocate their lines on first use, each synth also stops allocating 24 × 128 KB of comb lines
  it never uses.

---

## 5. Recommendation

1. **Now: Option C (C1 + C2).**
   - It is bit-identical for all 365 presets, so the installed sounds do not change and the seeded null tooling
     still applies.
   - It saves 24–31 % on every preset, including the 289 presets with 24 voices, which A and B cannot help.
   - Effort: about 1 day (three UGen inputs, a few lines of .scd, rebuild OceanodeAnalog and the PolycombBetaBox
     defs, the null test as above).
   - Risk: low.
2. **Then: Option A done properly** (voice synths + one shared synth + out), with C included.
   - It reaches PolycombBox's CPU for the converted sounds: **MASS 2.75 (PB 2.21), MOVING SAWS 4.17 (3.64),
     MOVING SAWS2 4.23 (3.81), CRUSTACIS 7.34 (7.31), Grisey 7.94 (7.96), TREMOLO 11.30 (11.47)**.
   - It keeps Voices changes restart-free and makes the defs smaller (91 KB per channel count instead of 744).
   - It costs the same as B (B+C is within 0.1–0.7 % of A+C) but without B's ×2.9 install size and ladder restarts.
   - Effort: 3–4 days.
   - Risk: medium. The shared synth's order and buses, SubOSC (55 presets), and the draw order mean the 364 presets
     are no longer bit-identical, only statistically equal. That is proven here for structure (≤ −128 dB with draws
     off) and statistics; listening to a few random presets is still wise.
   - If the effort is not available, B (ladder) + C is the quick substitute with the same CPU.
3. **Optional later, with the GUI simplification: C3/C4** (the pitch law in the node, one LFO UGen). About 2 % more at
   24 voices; they shrink the control-rate graph that the many modes create.

**Expected CPU per sound** (% of one core, SANTI scenario):

| sound | PolycombBox | Beta now | after C | after A + C |
|---|---|---|---|---|
| MASS | 2.2 | 10.7 | 8.5 | 2.8 |
| MOVING SAWS | 3.6 | 10.6 | 8.5 | 4.2 |
| CRUSTACIS | 7.3 | 11.4 | 9.3 | 7.3 |
| Grisey | 8.0 | 12.5 | 10.4 | 7.9 |
| TREMOLO | 11.5 | 15.6 | 13.3 | 11.3 |
| a 24-voice preset (Selected/0, generic) | — | 9.0 | 6.25 | 6.25 |

**Unification with PolycombBox.**
- Option A's per-voice synth is not PolycombBox's architecture. PolycombBox is per-stage synths, each N voices wide,
  only the chosen stages made.
- CPU does not require that architecture: A+C already matches PolycombBox.
- What A gives the unification is a single engine: one voice def whose stages are switches, which is what the SANTI
  conversion already plays PolycombBox presets on. It also gives the same node shape for both: voices + shared
  control + modulation.
- Unification would then mean converting PolycombBox presets to that engine (the converter exists) and retiring
  PolycombBox's stage synths, not merging two stage graphs.
- A per-stage split of Beta in PolycombBox's style would also work, but it is a larger rewrite (every switch becomes
  a stage def × voice counts) for no CPU gain over A+C.

---

## 6. Implemented (2026-12-25): C, then A + C

### Step 1, Option C (bit-identical)

- **OceanodeAnalog** (`ugens/OceanodeAnalog/OceanodeAnalog.cpp`, `.sc`):
  - an `active` input after the last one of `ReaktorComb2.arExact`, `ReaktorColorComb.arSat` and `ReaktorComb.arLegacy`:
    at or below 0.5 the UGen outputs zeros and computes nothing (state kept). Absent (older defs, PolycombBox's): active.
  - their lines are allocated the first time they are active (a voice whose circuit is another allocates none).
  - C2: `pow` / `tan` of the Comb2 shelf and `cos` / `sin` of the 1.7 equal-power mix once per block when those inputs
    are not audio rate (`hoist.patch`).
  - `OnePoleGate.ar(in, coef, on)`: SC's OnePole sample for sample (the `ScOnePole` port) while on, zeros otherwise:
    Comb2's three OnePoles.
  - (for step 2) `ShareOut.kr` / `ShareIn.kr`, see below.
- **polycombbetabox.scd**: `comb2On = combtype < 1`, `colorOn = (combtype >= 1) * (1 - legacyComb)` (where
  `Select.ar(combtype, ...)` takes each), passed to the three circuits and the OnePoles.
- Proofs (`step1_null.py`, `step1_null_ch.py`, the SANTI_1 UGen null `p1_null.py`):
  - all 365 presets, seeded, 20 s, a second note: build before + its plugin against the new build + plugin, **0 samples
    differ (bit for bit)**; comb types 271 Loop 1.7, 70 Comb2, 24 Color. 1, 4 and 16 channels (26 presets): 0.
  - the 94 cases of the existing OceanodeAnalog UGens, old plugin against new: **0**; PolyCombBoxFilter against SC's
    filters (`p2_filter.py`): bit-identical.

### Step 2, Option A (one synth per voice, C included)

`synthdefs/Defaults/PolycombBetaBox/polycombBetaParts.scd` (installed in `Synthdefs/Defaults/PolycombBetaBox/`,
1.1 MB for 1..16 channels against 22 MB for the single synth's counts; builds in 2.5 s):

- `PolycombBetaShared` (once, first in the voice group): MONO LFOs, both envelopes (the amp envelope with the largest
  Level / Amp factor), clocks, the draws for all voices, Global Pitch and its vibrato sine, the 1.7 detune row, and
  **everything that is the same for every voice** (the Tonal Modes' sums and switches, the POLY LFOs' rates, phases and
  coefficients, the audio path's switches): `shareKeys`, 164 values. It also writes `\ptab`, `\pgeo` and the voices'
  played notes to its bus, so a voice reads only its own.
- `PolycombBetaVoice<n>` (one per sounding voice, `\vi`): the voice's own work, all its controls in **one** Control
  unit (one per control cost 0.75 % at 24 voices), 849 UGens.
- `PolycombBetaOut<n>` (last): the voices' sum + SubOSC, x the amp envelope, the 8 Hz high-pass, out.

What it took to null:
- **scsynth makes a synth's units at its first block, in DSP order** (Graph_FirstCalc), so a voice made with the shared
  synth is made after the shared synth has run its first block. `ShareOut` keeps two blocks on the bus (this block's,
  the block before's; the block before's when made = the values its inputs start from) and `ShareIn` reads the block
  before's when made: the voices start from what the 24-voice synth's voices started from (a voice made later: from the
  last block, as a running voice would).
- **sclang folds a sum used once into the sum that uses it** (Sum3 / Sum4): a voice-independent sum the 24-voice synth
  made once (24 consumers) and a voice re-made (one consumer) was regrouped and rounded the pitch 1 ulp apart, which a
  resonator with feedback 1 turned into −45 dB in 15 s. Made once in the shared synth and read whole, they round as
  before. The first voice's pitch sums have no modulation terms in the 24-voice synth: the voice selects between both sums.
- `\ptab` read through its old buffer's semantics (0 while the synth is made, `started`).

Proofs:
- (a) **draws off** (`step2_derand.py`, all 365): 343 presets ≤ −120 dB re peak (median −130.3 dB, rms median −139 dB).
  The 22 others are presets that amplify rounding: the single synth against itself with only its voice sum reversed
  (`step2_rounding.py`) differs as much (18 SubOSC presets −112..−120 both; "roads", "microtonal resonators", near silent,
  −78 / −82; "falling 1" −102 / −105; "cluster 41" −116 / −119).
- (b) **with draws, statistics** (`step2_stats.py`, compare.equiv, 6 seeds): SANTI scenario: 1 of 6 flagged
  (CRUSTACIS chroma; with 12 seeds the null flags it too: random index); generic, 43 presets (Selected 14, Classic 10,
  2018 18, Factory 1; 8..24 voices, all comb types, 12 SubOSC): 8 flagged, the null 7; the 8 again with 12 seeds: 2
  flagged (hades AM +0.089 where the null has +0.052; sinecluster chroma, flagged by the null too), the null 3.
- (d) the node compiles (`-fsyntax-only`, the app's flags): ofxOceanodeSuperColliderNodesSynths.cpp, serverManager.cpp.
- `step2_node_sim.py`: the node's message pattern in NRT (group sends, Voices 8 → 12 → 6 with voice synths made and
  freed, a Pitch cable mapped on the group and unmapped): no scsynth messages, levels and pitches as the single synth's.

Behaviour that differs from the single synth (not presets: live changes):
- A voice added by raising Voices starts fresh: its oscillator and resonator from silence, its tremolo / vibrato from
  new random phases. Its POLY LFO joins the running cycle (exact for LFOs without rate random). In the single synth the
  unheard voices kept running and came in with their resonance (3 s after adding 4 voices: level −2.8..+4.2 dB,
  spectrum within 1.5..8.5 dB on the presets tried).
- Comb Type changed while a note sounds: the new circuit starts from silence (step 1 too).

CPU (`steps_cpu.py`, % of one core, best of 2; this run's machine was about 0.3 % busier than §1–5's):

| sound | voices | PolycombBox | before | after C | after A + C |
|---|---|---|---|---|---|
| MASS | 4 | 2.18 | 11.28 | 9.01 | **2.99** |
| MOVING SAWS | 6 | 3.94 | 11.48 | 9.14 | **4.43** |
| MOVING SAWS2 | 6 | 3.94 | 11.47 | 9.19 | **4.51** |
| CRUSTACIS | 14 | 7.56 | 11.80 | 9.71 | **8.24** |
| Grisey | 14 | 8.47 | 13.31 | 11.07 | **8.94** |
| TREMOLO | 16 | 12.08 | 16.41 | 13.93 | **12.48** |
| Selected/0 pendulun (generic) | 24 | — | 9.29 | 6.63 | 7.26 |
| 2018/19 particles of fear (generic) | 23 | — | 8.11 | 5.84 | 6.29 |
| 2018/3 no worries (generic) | 11 | — | 9.29 | 6.28 | **3.21** |

At 24 voices A + C costs about 0.6 % more than C alone (the shared synth and what each voice synth carries: its Control,
ShareIn, its own clocks of a note), still 22 % less than before; below about 20 voices it is cheaper than C, and from
14 voices down it is within 0.3–1.1 % of PolycombBox.

---

## Files

All scripts run with `/opt/homebrew/bin/python3.14` from this folder. They need `CPUEVAL_DIR` for the builds, and
`build_plugin.sh` for the scratch plugin.

| file | what |
|---|---|
| `h.py` | sclang builds, `.scsyndef` UGen counts, NRT with rusage CPU, the bank presets |
| `prof.py` | §1: variants (stage stubs, nv, block removal), CPU per instance |
| `micro.scd` | per-UGen cost micro benchmark |
| `opta.py` | §2: the Option A source transform (PCBVoice / PCBOut) |
| `santi.py` | SANTI scenario on any build (current, nv, C, A); `cpu` tables |
| `santi_stats.py` | SANTI scenario, seed statistics against the current build, with the null |
| `compare.py` | generic scenario, measures, `equiv` (tolerance and 3 SE) |
| `stats_generic.py` | 20-preset sample, seed statistics |
| `derand.py` | structure null with draws off (A: ≤ −128 dB; B: 0) |
| `cnull.py` | Option C null on all presets (0 difference) |
| `lowtest.py` | the LOW investigation (hashed shared draw in a single synth) |
| `hoist.patch`, `build_plugin.sh` | C2 in OceanodeAnalog.cpp; the scratch builds (arm64, never installed) |
| `step1_null.py`, `step1_null_ch.py` | §6 step 1: before vs C on all presets / at other channel counts (0 bits) |
| `realA.py` | §6 step 2: builds polycombBetaParts.scd; turns a single-synth score into the parts' (group, shared, voices, out) |
| `step2_derand.py`, `step2_rounding.py` | step 2 with draws off against step 1; how much a preset amplifies rounding |
| `step2_stats.py` | step 2 with draws: generic sample and SANTI sounds, by seeds, with the null |
| `step2_node_sim.py` | the node's message pattern (group sends, Voices up / down, cable on the group) |
| `steps_cpu.py` | the CPU table: before, C, A + C, PolycombBox |
