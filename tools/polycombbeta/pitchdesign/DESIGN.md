# polycombBetaBox: one pitch system

Design proposal, 2026-12-25. Nothing in the instrument is changed by it. Files in this folder:

| File | What it is |
|---|---|
| `DESIGN.md` | this proposal |
| `mockup.html` | the proposed Pitch tab (static mockup; open it in a browser) |
| `mapmodel.py` | the proposed model in Python, split the way node and SynthDef would split it |
| `census.py` | counts over the 352 bank presets and the exactness check behind every number below (`python3 census.py`) |

Words used here: a **set** is the oscillators or the resonators (each has its own pitch map). A **voice** is one of the
24. **Static** = what a voice plays while nothing moves (held note, clock not ticked). **Motion** = what changes a
voice's note over time (random redraws, clocks, glide, Mono LFO to pitch).

---

## 0. In short

1. Each set gets **one pitch map**, built like PolycombBox's: *which step each voice plays* (an index shape over the
   voices) and *what a step means* (one of four **Notes** laws: Scale steps, Key map, Harmonics, Played notes).
2. Every pitch law of the 352 presets is one of those four laws, plus a few legacy details kept behind **one Law
   choice** (PolyComb 10 / 7 / 6 / 1.7, later 2025). The split was checked: the proposed model gives **352 of 352**
   presets the same notes as today's SynthDef law, voice by voice (PolycombBox's map engine today: 43).
3. A **Harmony steps** row (the harmonic sequencer) replaces the four scale slots, the two Slots controls and the
   Scale 2/3/4 controls. Step 1 is each map's own scale; steps 2..8 are scales, chords, overtone series, user tables or
   **Played notes** (the notes held on the Pitch input). Advance by clock (transport), by notes, or by the played key.
4. The node computes the static part (index shape per voice, tables, offsets) at frame rate and sends it as **four
   packed arrays**; the SynthDef keeps all motion and the law arithmetic itself, so motion stays block-accurate and the
   per-voice modulation is untouched. The SynthDef drops from 255 control names to about 187.
5. The Pitch tab shows about **34 controls** by default (36 median over the presets, 55 at most) instead of Beta's 75
   (median 77, up to 88). Harmony steps and Motion fold to one line each when unused.

---

## 1. Model

### 1.1 What a voice's pitch is

For voice v of a set, every law in every preset follows the same pipeline. Only the boxes marked *node* are new as a
place of computation; the arithmetic of each law is today's, unchanged.

```
 node (frame rate, from the map)                  SynthDef (every control block)
 ─────────────────────────────────                ────────────────────────────────────────────────────────────
 index shape g(v)  ─────────────────────►  index = chain( g(v) x (Step + Mono LFO Interval) + Random draw(v) )
 law, its table(s), Shift, Octave  ─────►  note  = LAW( index + Shift + motion degrees , table of the current step )
                                                    + Octave + random octave + step transpose + motion semitones
                                                    → glide between scale notes
 Transpose, Fine, Detune, Vibrato  ─────►  pitch = note (+ round pitch) + detune draw + Transpose + Fine + played note
                                                    + Global Transpose + vibratos + LFO 2 + DELTA + per-voice modulation
```

`chain` is how the index is rounded (today's Mapping: modulo 128, rounded, rounded to Group; PolyComb 6 resonators:
rounded; 1.7: not rounded). The Random draw is u(v) x Random (u from 0..1 per voice, redrawn on notes and/or clock
ticks). The decomposition `g(v) x Step` is exact for every shape the presets use, which is what lets the shape move to
the node while Step stays modulatable in the synth (21 presets send Mono LFO to Interval).

### 1.2 The map of one set (what a person edits)

| Group | Setting | Meaning |
|---|---|---|
| **Notes** | Notes | **Scale steps** (index = degree of a scale or chord; a new octave every N degrees) · **Key map** (index = semitones; each of the 12 keys lands on a note: snap to a scale, or a drawn map) · **Harmonics** (index = harmonic number over a base note) · **Played notes** (each voice plays one of the notes held on the Pitch input) |
| | Scale / Key map / Base | the table (library: scales, chords, the 1.7 Fit and Manual tables, the SC rows, overtones, micro, User, Played notes) or the base note |
| | Root | the table's key (C..B) |
| | Shift | moves every voice along the law's own steps: degrees (Scale steps), semitones before the map (Key map), semitones on the base (Harmonics) |
| | Octave | octaves added after the table |
| **Index** | Shape | Ramp · Triangle · Sine (Beta's Mapping waves) · Circle (1.7's circular) · Morph (PolycombBox's skew / roundness / PW, cycle shift, symmetry, comb, pow, scatter + seed) |
| | Step | index steps per voice (fractions and negatives allowed: 74 and 23 presets) |
| | Start | the first voice's index (Beta: 0; 1.7: 1) |
| | Waves, Reverse, Group, Bend | cycles across the voices; Step x voices - index; index rounded to a multiple; 1.7's power curve. Folded under "⋯" while at rest |
| **Each voice** | Transpose, Fine | semitones after the law (today's Pitch + 12 x "8", Fine) |
| | Detune, Vibrato, Vib rate | the per-voice random detune (one value: today's Detune + Detune Wide), the per-voice slow sine |
| | Resonators: same as oscillators | (resonator map only) PolycombBox's "own map" switch, inverted |

### 1.3 The Law choice (one per instrument, hidden behind a chip)

The presets come from five versions whose laws differ in details no one should have to see. The Law chip selects
them all at once; its popover shows only the details a preset actually uses.

| Law | What it changes (set by the converter; only the starred ones can appear in the popover) |
|---|---|
| **PolyComb 10** (default for new sounds until 2025 exists) | Mapping index: wave rounded before x Step, modulo 128, Group; resonators centre their wave (`round(sel*k + N/2)`), oscillators not; Harmonics base = 60 + Shift + the *resonators'* octave and random octave (both sets); Mono LFO Transpose reaches the oscillators' index twice, the resonators' once |
| **PolyComb 1.7** | index = Step x place from 1, Circle and *Bend*; Key map with *between keys: drop the fraction (Manual) / keep it (Scales)*; Harmonics with its own *Base*, negative index = subharmonics, index never rounded; detune from the fixed 1.7 draw sequence; Mono LFO Transpose and Interval reach the oscillators only; *Round pitch* (PolyComb 6's Pitch Quantize) |
| **PolyComb 6** | as 1.7, plus the rounded index (oscillators Step x round(place / *Repeat*), resonators round(Step x place)) and the Scales&Chords sequencer: octaves after the glide, the played note added inside, *first voice lower*, random key on every tick, *draws on every note* |
| **PolyComb 7** | as 6, the oscillators' places count from 0, and the sequencer is today's fed with the rounded index |
| **2025** (step 6 of the plan) | Pitch Index with the "deterministic" warp, Harmony H/P laws, inversions, Post Q (a Key map applied after the scale), Poly8, Circles, trans%, MIDI transposes with smoothing |

Census (both sets, per preset): no preset mixes a PolyComb 10 Tonal Mode with a legacy one, so one Law per instrument
is enough; the Notes law stays per set (e.g. 73 presets: Scales 1.7 oscillators over Harmonic 1.7 resonators). The
legacy details are not fully tied to the version, so the popover keeps them as separate switches that the Law sets by
default and the converter sets per preset: *index rounding* (none / 6 / 7: 19 PolyComb 6 presets play the
Scales&Chords sequencer over 1.7's unrounded index, 2 play 1.7's Key map over the rounded one) and, per map, *steps
flavour* (Scales&Chords 6 / Sequence 7: 2 presets have one of each).

### 1.4 Harmony steps (the harmonic sequencer)

One row of up to 8 steps, shared by both maps; each map has a "follows the steps" switch (presets: 23 have both
following, 12 only the oscillators, 3 only the resonators).

* **Step 1 is each map's own scale** (that is how all four older sequencers work: the first slot is each set's own
  table, the later ones are shared; 22 of the 23 presets with both stepping use the same first table anyway).
* **A step**: a table (any library entry, a user table, an overtone series of N partials (Even / Odd / All), a micro
  division of the octave, or **Played notes**), its **root** (semitones), **octave**, **inversion** (degrees).
  2025's slot `Root + 12 x Oct`, `Inv` and PolyComb 10's slot `trans`, `key` are exactly these.
* **Advance**: Clock (every N beats, locked to the transport) · Free clock (counts from the synth's start: today's
  behaviour, kept for converted presets) · Notes (each new note) · Played key (the played note mod 12 picks the step:
  2025 "manual") · Off.
* **Order**: Forward, Backward, Ping-pong, Random, Probability (2025's 4 x 4 Markov weights). The node turns any order
  into a list of step numbers that the synth reads by tick count, so a seeded order replays exactly.
* **Slide**: glide time between steps (2025 slide / smooth).
* Two clocks remain inside the SynthDef, because 2 presets redraw on the oscillators' clock at another rate than the
  resonators' steps (2018 "japanese 1": 4 vs 0.125 beats, "hirajoshi wars": 8 vs 0.167). The row shows one "every N
  beats"; a second one ("redraw every") appears in Motion only when it differs.

### 1.5 Notes from the Pitch input

* **Played notes as the scale** ("scales from the node pitch input"): choose *Played notes* as a map's scale or as any
  step's table. The table is the pitch classes of the notes held now, rooted on the lowest, kept through the release
  (PolycombBox's Follow input); the played root then moves the map by whole octaves only, so it stays in key.
* **Played notes as the voices** (today's Incoming Pitches 1/2/3): Notes = *Played notes* on one or both maps. New
  setting *Extra voices* (more voices than notes): Repeat (Beta today) · Octave up (PolycombBox "Expand pitches") ·
  Last note (PolycombBox's default, needed by MOVING SAWS).
* **Played note** (the single Pitch value, when the map makes the notes): After the map (default, both instruments
  today) · In the scale (PolycombBox: semitones before the snap) · As scale steps (Beta's Gate Trans = 2025's MIDI Inv;
  no bank preset uses it).

### 1.6 Motion (stays in the SynthDef, shown in the same tab)

| Motion item | Today's controls | Presets using it |
|---|---|---|
| Random index (amount, redraw: note / note + clock / fixed seed) | Map Random, Random Tick; PolycombBox Scatter + Seed + New seed on gate | 32 (13 on the clock) |
| Random octave (range, redraw: never / clock / note, each voice its own, value before the first draw) | Seq Octave Random / Step / Poly / Draw, Seq Note Draw | 42 |
| Random key (range, redraw, value before the first draw) | Seq Key Random / Step / Draw | 13 |
| Random transpose (range, quantum, redraw) | Seq Transpose Random / Q / Step | 19 |
| Glide between scale notes | Osc / Comb Gliss | 12 |
| Detune redraw on the clock | Detune Tick | 17 (all PolyComb 8-10) |
| Vibrato, oscillators together (1.7) | Osc Sine Vibrato + Rate | 109 |
| Mono LFO → Transpose / Interval / Pitch (read-only line, edited in Modulation) | Mono LFO Destination | 21 / 21 / 8 |
| 1.7 detune sequence (read-only note under Laws 1.7 / 6 / 7) | (implicit in the legacy Tonal Modes) | 300 |
| 2025: Poly8, Circles, trans%, random inversions, MIDI transpose (smoothed) | (new) | OCTOBER 2020: 3 / 2 / 0 / 0 / 35 (8) |

### 1.7 Every pitch-related control: where it goes

Kinds: **map** (a setting of the pitch map, stored in the snapshot, sent inside the packed arrays), **motion** (a
Motion card), **steps** (Harmony steps), **law** (Law chip or its popover), **stays** (a named SynthDef control, as
today), **gone** (folded into another setting by the converter, value-exact).

| Today (Box key) | New home | Kind | Carrier (§2.2) |
|---|---|---|---|
| **Global pitch** | | | |
| Transpose | Global Transpose (matrix target Pitch) | stays | `\transpose` |
| Global Pitch Knob | folded into Global Transpose (63 presets ≠ 0) — *open question 3* | gone / stays | `\gpitch` |
| Fine, Bend | folded into Global Transpose (Fine ≠ 0.5 in 5 presets, Bend in none) — *open question 3* | gone / stays | `\fine` `\bend` |
| Global Trans | added to both maps' Shift (28 presets) | gone | `\pset` Shift |
| Gate Trans | map "Played note: As scale steps" (both maps; 0 presets) | map | `\pset` |
| Glide | Global Glide | stays | `\glide` |
| Detune | Global Detune (matrix target) | stays | `\detune` |
| Vib A, Vib F | Global Vibrato, Rate (Vib A is a matrix target; 150 presets) | stays | `\viba` `\vibf` |
| **Oscillators / Resonators pitch** (Osc_ / Comb_) | | | |
| Tonal Mode | Law (PolyComb 10 / 1.7 / 6 / 7) + Notes (Sequence, Scales Chords 6, Sequence 7 → Scale steps; Harmonic, Harmonic 1.7 → Harmonics; Manual 1.7, Scales 1.7 → Key map) | law + map | `\pset` law, flavour |
| Trans | Shift | map | `\pset` |
| Pitch, Octave ("8") | Each voice: Transpose (= Pitch + 12 x Octave) | map | `\oscpitch` `\oscoct8` (node writes) |
| Fine | Each voice: Fine | map | `\oscfine` |
| Pitch LFO 2 | Modulation matrix row LFO 2 → Pitch (already there) | stays | `\osclfo2` |
| Detune, Detune Wide | Each voice: Detune (one value = the sum; 27 / 24 presets use Wide) | map | `\oscdet` (`\oscdetrnd` gone) |
| Detune Tick | Motion: detune redraw on the clock | motion | `\pset` |
| Vibrato, Vibrato Rate | Each voice: Vibrato, Vib rate | map | `\oscvib` `\oscvibrate` |
| Harmonic Base | Harmonics: Base (Law 1.7) | map | `\pset` |
| Pitch Quantize | Law popover: Round pitch (8 presets) | law | `\pset` |
| **Mapping** | | | |
| Map Wave | Index Shape (Ramp / Triangle / Sine; Law 1.7: Ramp / Circle) | map | `\pgeo` |
| Map Step | Index Step | map | `\pset` |
| Map Random | Motion: Random index amount | motion | `\pset` |
| Map Invert | Index Reverse | map | `\pgeo` + `\pset` sign |
| Map Length | Index Waves | map | `\pgeo` |
| Map Q | Index Group | map | `\pset` |
| Map Random Tick | Motion: Random index redraw "note + clock" | motion | `\pset` |
| Map Bend | Index Bend (Law 1.7/6/7) | map | `\pgeo` |
| **Sequence** | | | |
| Scale | map Scale (= step 1) | map | `\ptab` slot 0 / 1 |
| Scale Key, Scale Trans | step 1's inversion and root; without steps folded into Shift / Transpose (26 presets ≠ 0) | steps / gone | `\pseq` step 1 |
| Seq Octave | Octave | map | `\pset` |
| Seq Octave Random / Step / Poly / Draw | Motion: Random octave | motion | `\pset` |
| Osc Seq Key Random / Step, Comb Seq Key Random / Draw | Motion: Random key | motion | `\pset` |
| Osc Seq Transpose Random / Q / Step | Motion: Random transpose | motion | `\pset` |
| Gliss | Motion: Glide between scale notes | motion | `\pset` |
| Osc Seq Tick | Motion "redraw every N beats" (shown only if it differs from the steps' clock) | motion | `\pseq` |
| Comb Seq Tick | Harmony steps: every N beats | steps | `\pseq` |
| Comb Scale 2 / Key / Trans | step 2: table, inversion, root | steps | `\pseq` + `\ptab` |
| Comb Seq Slots | Harmony steps: length + "resonators follow" | steps | `\pseq` |
| **Legacy** | | | |
| Legacy Index Law | Law (1.7 / 6 / 7) | law | `\pset` chain + `\pgeo` |
| Osc Map Repeat | Law popover: Repeat (3 presets) | law | `\pgeo` |
| Osc Slots | Harmony steps: length + "oscillators follow" | steps | `\pseq` |
| Osc Scale 2 Trans | per-map root offset of step 2 (1 preset differs from the resonators') | steps (popover) | `\pseq` per-set offsets |
| Seq Scale 3 / 4 + Key / Trans | steps 3 / 4 | steps | `\pseq` + `\ptab` |
| Osc / Comb Seq Sub | Law popover: first voice lower by (18 presets) | law | `\pset` |
| Seq Note Draw | Motion: random octave / transpose redraw "on note" (21 presets) | motion | `\pset` bits |
| Osc Sine Vibrato + Rate | Motion: Vibrato, oscillators together (109 presets) | motion | stays `\oscsinevib*` |
| Osc / Comb Pitch Delta | Modulation (DELTA source), not the Pitch tab | stays | as today |
| Mono LFO 1/2 Destination Transpose / Interval / Pitch | Modulation tab; read-only line in Motion | stays | as today |
| **Box parameters** | | | |
| Incoming Pitches (0-3) | Notes = Played notes on the oscillator / resonator / both maps | map | `\ext` |
| User Scale A / B | gone as separate parameters: any map or step can hold a user table (edited on its keyboard) | map | `\ptab` |

What disappears from the user's view as a control of its own: Tonal Mode, Legacy Index Law, Global Trans, Detune Wide,
Osc Slots, Comb Seq Slots, Scale 2 / Seq Scale 3 / Seq Scale 4 (+ keys / trans), the two Octave Draw and the Key Draw
controls (now a motion card's "start value"), Incoming Pitches, User Scale A / B, and (if agreed) Global Pitch Knob,
Fine, Bend.

---

## 2. Engine split

### 2.1 Who computes what

| | Node (C++, frame rate) | SynthDef (control block) |
|---|---|---|
| Index | the shape per voice `g(v)` (all shapes, Waves, Reverse, Bend, Start, Repeat, the 6/7 place rounding, Morph and its seeded scatter) | `g(v) x max(Step + Mono LFO Interval, 0) + sign x u(v) x Random`, then the chain (mod 128, round, Group) |
| Tables | every table the preset can reach: the two maps' scales, steps 2..8, Post Q key map, overtone / micro / chord tables made from their parameters (2025 inversions with Step ≠ 1 included) | table lookup with octave wrap, key map, snap, harmonics: today's formulas |
| Steps | the order list (forward ... seeded probability), step entries | which step is playing (transport beat, free clock, note count or played key), slide |
| Random | — | all draws: random index, octave, key, transpose, detune (incl. the 1.7 sequence), Poly8 |
| Played notes | the held-note table and per-voice notes, in the note's own timetagged bundle | uses them at once |
| Display | the same formulas in C++ draw the map view and the generated notes, for every law (today's window cannot show the 1.7 laws: `voiceNotes()` returns false) | — |

### 2.2 Packed layout (all arrays are plain `NamedControl`s, like today's `\ext`)

| Name | Size | Contents |
|---|---|---|
| `\pgeo` | 48 | `g(v)`: [0..23] oscillators, [24..47] resonators |
| `\pset` | 64 | 32 per set (oscillators at 0, resonators at 32): 0 law (scale steps / harmonics / key map / played notes) · 1 flavour (10, Seq 7, Scales&Chords 6; harmonics 10 / 1.7; key map drop / keep fraction) · 2 index chain · 3 Step · 4 Random · 5 sign · 6 Group · 7 Mono LFO Interval reaches this set · 8 Mono LFO Transpose factor · 9 table slot of the map's scale · 10 Shift · 11 semitones after the map's table (Scale Trans) · 12 Octave · 13 Base · 14 round pitch · 15 first voice lower · 16..18 random octave range / start value / redraw bits (clock, own per voice, note) · 19..21 random key range / start / redraw bits · 22..24 random transpose range / quantum / redraw bits · 25 glide between scale notes · 26 random index on the clock · 27 detune on the clock · 28 follows the steps · 29 Post Q key-map slot (-1 off) · 30 harmonic number offset (2025 H: +1) · 31 spare |
| `\pseq` | 80 | 0 advance (free clock / transport / notes / played key / off) · 1 beats per step · 2 beats per redraw tick · 3 length · 4 order period · 5 slide · 6..37 order (step number per tick) · 38..61 steps 1..8 x (table slot, inversion, root; step 1's slot -1 = each map's own scale) · 62..77 per-set root offsets per step · 78 clock offset (beats) · 79 spare |
| `\ptab` | 396 | 12 tables x (size + 32 values): 0 / 1 the maps' scales, 2..8 steps 2..8, 9 Post Q key map, 10..11 spare. Written into the existing LocalBuf with `BufWr.kr` (today's `\ext` pattern) |
| `\ext` | 42 | per-note data (sent in the note bundle): 0 played notes on osc / reso / both · 1 extra voices rule · 2 held-note table size · 3..14 its pitch classes · 15 its root · 16..39 each voice's played note · 40..41 spare |
| `\pclk` | 1 | the shared modulation's transport clock bus (`scModulation::transportBus`, `ModTransportClockV2`: beat, run, discontinuity); 0 = free clock |
| `\pharm` | ~32 | (step 6, 2025) Poly8 probability / range / abs / redraw, Circles step / mod 12, trans% values and weights, random inversions, MIDI trans / inv switches and smoothing; a constant LocalBuf holds Reaktor's LCG draws per voice, as `draws17` holds 1.7's |

Name count: today 255 (at sclang's limit). Removed: 27 oscillator + 28 resonator + 13 legacy pitch controls, Global
Trans, Gate Trans, Detune Wide x 2, Detune Tick x 2, `\ext` (old) = 75. Added: the seven names above. **About 187**, leaving room for
the 2025 parts (filter core, LFO 3, subOSC 2025 ...). The 62-row constant table list and the four 62-option Scale
dropdowns leave the SynthDef too (the node already has them: `polycombBetaBoxData::scales`).

Presets fill the arrays through one pure function `pitchArrays(map, law, voices)` in the node (and its Python twin
for the tests); the converter writes map settings, never arrays.

### 2.3 Timing

* **Static values before the note.** Map changes go out with the other sound controls (`scSynthControlBatch`, only
  what changed). At synth creation they are `/s_new` arguments, so a synth is never born with default pitches. A
  preset recalled in the same frame as a scheduled note arrives first (untimed `/n_set` vs. the note's future
  timetag). A timeline that automates a map setting together with notes: the node puts the changed arrays into the
  note's timed bundle when both change in the same frame (`scheduled.inEffectNow`), as `\ext` is today.
* **Played notes** (as the scale or as the voices) are computed by the node per note and travel in the same bundle as
  the gate, with its timetag: exact.
* **Motion** stays in the SynthDef: redraws on note edges and clock ticks, step changes, glides, Mono LFO pitch: block
  accurate as today. The transport clock comes from the shared `ModTransportClockV2` bus, so steps fall on the beat
  regardless of when the note started.
* **Per-voice modulation** is untouched: the 24 modulation voices are the 24 map voices, `\mpitch` / `\mcombpitch` /
  `\mdetune` / `\mviba` are read per voice after the law (`modPitch`, `modComb`). A per-voice LFO therefore lines up
  with the map's voice dots (the map view can show it live later).

---

## 3. GUI

Mockup: `mockup.html`. ASCII outline (wide window; narrow windows stack the two map cards):

```
┌ Law: PolyComb 10 ▾ │ Transpose -15 st │ Glide 2 ms │ Detune 0 │ Vibrato 0 │ Rate 1 Hz │   played C3 · 24 voices ┐
├─ OSCILLATORS  [Scale steps ▾] ───────────────────┬─ RESONATORS  [Harmonics ▾]   ☐ same as oscillators ───────┤
│ 1 SCALE          2 WHICH STEP       3 EACH VOICE  │ 1 HARMONIC SERIES  2 WHICH HARMONIC   3 EACH VOICE      │
│ Scale [Hirajoshi▾] ┌──────────┐  Transpose 0 st   │ ▁▂▃▄▅▆▇ x1..x8   ┌──────────┐  Transpose 0 st       │
│ ▐█▌▐ ▌▐█▌▐█▌▐ ▌    │ •••••••• │  Fine      0.00   │ Shift  -5 st     │ ∿∿ dots  │  Fine      0.00       │
│ Root [C▾]          └──────────┘  Detune    0.16   │ Octave  3        └──────────┘  Detune    0.14       │
│ Shift  -5 deg    Shape [Ramp▾]   Vibrato   0.14   │                  Shape [Sine▾]  Vibrato   0.12       │
│ Octave  3        Step 1 Start 0  Vib rate  1.4    │                  Step 1 Start 0 Vib rate  1.6        │
│                  ⋯ Waves Reverse Group            │                  ⋯                                   │
│ GENERATED NOTES  • • • • • ▮ ▮ ▮ (bars = random)  │ GENERATED NOTES  ·  ·  · · · ···                    │
├─ HARMONY STEPS  Advance [Clock▾] every 16 beats  order [Forward▾]   ☑ oscillators follow  ☐ resonators ───┤
│ [1 maps' own: Hirajoshi C +0] [2 Chord M7 · F · +0 · inv 1] [+]                                            │
├─ MOTION   Random index (osc) 0..23 each note │ Random octave 0..2 never(+1) │ Glide 0.13 s │ Mono LFO 1→Interval │
└──────────────────────────────────────────────────────────────────────────────────────────── [+ Add] ───────┘
   unused:  ▸ Harmony steps: off          ▸ Motion: none  + Add
```

**Compared with today:**

| | PolycombBox "Pitch & Harmony" | Beta "Pitch" today | Proposed |
|---|---|---|---|
| First thing seen | two map cards: scale editor, index geometry, generated notes | Global pitch list, then two columns of 5 numbered sections each | two map cards as PolycombBox's |
| Controls shown | ~68 (6 header + 31 per map, all geometry always visible) | 75 default; 54-88 by preset, median 77 (89 keys) | ~34 default; 34-55 by preset, median 36 |
| Sequencer | none | per set: Tick, Slots, Scale 2/3/4 with key/trans, 15 draw controls | one row of step cells, folded when off |
| Legacy laws | none | Tonal Mode list of 7 entries + Legacy tab controls | one Law chip; details in its popover |
| Shows the notes for every law | yes | Sequence / Harmonic only | yes (the node's own formulas) |

**Why each visible control is there** (everything else is folded until used):

* *Law chip*: the one place that says which version's rules play; one click, never in the way.
* *Global Transpose, Glide, Detune, Vibrato, Rate*: the performance-level pitch controls of the ensemble (Detune,
  Vibrato and Transpose are modulation targets).
* *Notes*: the one choice that decides what the index means; it also hides the other laws' settings.
* *Scale / Base / Key map, Root*: what notes exist; the keyboard is PolycombBox's scale editor (Key map adds arrows).
* *Shift, Octave*: where on that scale the voices sit; the two settings that nearly every preset sets.
* *Shape, Step, Start*: which step each voice plays; drawn as dots on the index picture. Waves, Reverse, Group, Bend
  appear under "⋯" with a dot when not at rest.
* *Transpose, Fine, Detune, Vibrato, Vib rate*: per set, as both instruments have them today.
* *Harmony steps* and *Motion*: one line each until used; cards appear only for what a preset uses; "+ Add" lists
  the rest.

---

## 4. Preset compatibility

### 4.1 By extension of the map (all 352 presets, every voice, four Random draws, `census.py`)

| Map engine | Presets exact | Notes |
|---|---|---|
| PolycombBox's map today (`box_map.fit_map`) | **43** (osc 90, comb 94) | baseline found earlier |
| L1 scale steps over any table, ramp index, whole Step | 17 | needs raw tables: SC rows (25 presets), Manual rows, User 8 (repeated zeros), Micro 8 (fractions); PolycombBox's Table mode sorts and de-duplicates them |
| L2 + Beta's index shapes: Triangle / Sine, Waves, Reverse, Group, Random | 49 | Triangle 6, Sine 5, Waves ≠ 1 8, Reverse 5, Group 2, Random 32 |
| L3 + harmonic series (PolyComb 10's law) | 52 | 3 |
| L4 + 1.7 laws: Key map (Manual / Scales), Harmonics 1.7, index from 1 | 120 | Scales 1.7 194, Manual 1.7 73, Harmonic 1.7 132 presets use them in some set |
| L5 + 1.7 index shapes: Circle, Bend, fractional / negative Step, round pitch | 315 | Circle 144, fractional Step 74, Bend 29, negative 23, round 8 |
| L6 + PolyComb 6 / 7: rounded index, Repeat, Scales&Chords 6, Sequence 7, first voice lower | **352** | index law 6: 10, 7: 8, Scales&Chords 6: 25, Sequence 7: 12, Repeat 3, first voice lower 18 |

The Key map cannot be PolycombBox's "snap to tones": of the 1.7 Scale Fitter rows the presets use, Fit Japan (114
presets) and Fit Dorian snap some keys up and some down with Reaktor's own tie rules, so the map stores the 12 targets.
The check is static (held note, draws at their frozen or most likely value); the draws themselves are produced by the
same SynthDef code as today, so they are covered by the null renders, not by this count.

### 4.2 By era

| Era (presets) | Law | Exact? |
|---|---|---|
| A, PolyComb 1.7 (210) | 1.7 | yes; 54 at L4, 156 at L5 |
| B', PolyComb 6 with the 1.7 structure (46) | 1.7 | yes; 7 at L4, 39 at L5 |
| B, PolyComb 6 (34) | 6 (27) / 1.7 (7) | yes; 27 at L6, 7 at L4 |
| C, PolyComb 7 (10) | 7 (8) / 6 (2) | yes; all at L6 |
| D, PolyComb 8-10 (52) | 10 | yes: 17 at L1, 32 at L2, 3 at L3 |
| OCTOBER 2020, POLYCOMB_2025 (35) | 2025 | planned for exact notes: the 2025 law reduces to Scale steps over node-made tables: with the Harmony index Step = 1 (all 35) a slot inversion is a degree shift, overtones and micro are tables of size N, Post Q is a Key map after the scale, Poly8 an octave per table entry (fit is octave-periodic, so the order does not matter), H = Harmonics over the slot root with number index + 1. Not exact until checked: the "deterministic" warp of the Pitch Index (27 presets have skew 0.999999 = a ramp; 8 have 0: the warp must be ported, and may or may not equal PolycombBox's Morph), the slot clock against REAPER's song position, how held MIDI notes spread over Harmony's voices, and the smoothers. User tables come from the ensemble, not the preset: the converter copies them in |
| PolycombBox TREMOLO (SANTI_1) | 10 | yes: Scale steps over [0 4 5 7 10], Step 1, Octave 5: notes checked equal to PolycombBox's map (16 voices) |
| PolycombBox MOVING SAWS (SANTI_1) | — | notes yes with *Extra voices: Last note* (6 voices, Incoming pitches, comb follows); not yet the motion: PolycombBox glides each voice (Lag 60 dB, 1.93 s) where Beta glides only the played note (time constant, max 0.2 s), draws its detune once at synth start, and spreads vibrato rates ± around Rate (Beta: random up to Rate). These three become Motion options (glide law, detune redraw "never", vibrato law) in the engine-options step |

What cannot be exact, and why: nothing in the 352 at the note level. In sound, the residue is float order: where the
node now computes a sum the SynthDef used to compute (shape x Step instead of Step x shape, folded Global Trans /
Scale Key / Detune Wide), results can differ by one float32 step (~1e-6 semitone); the 1.7 Key map's 0.0001 guard
already protects its floor from that. `census.py` (double precision) finds at most 3e-14 semitone between the split
model and today's law over all presets and draws; the SynthDef probe of the proof plan measures the float32 figure.

---

## 5. Proof plan and implementation order

### 5.1 Proofs (each step must pass all that apply before anything is installed)

1. **Notes, exact, per preset.** `census.py` grows into `notes_test.py`: for all 352 bank presets, the 35 OCTOBER
   presets (from `study2025/presets25.json`), TREMOLO and MOVING SAWS, and Random draws u = 0, 1, 0.37 and a scattered
   draw: (a) the reference (`ensemble_pitch.notes`; for 2025 a Python reading of REPORT §2), (b) the node's C++
   `pitchArrays` + law twin (a native test binary, as the other native tests), (c) the SynthDef itself: an NRT render
   of a probe build (the same .scd with `~pitchProbe = true` writing each voice's oscillator and resonator pitch to a
   control bus) recorded for a held note, two clock ticks and a second note. Pass: every voice within 1e-4 semitone.
2. **Seeded null renders** (`nulltest.py`, `seed.scd`): installed build vs. new build, all 352 presets, 0 difference
   or below -120 dB where only float order changed; `pvmod_test.py` for the per-voice modulation.
3. **2025 and PolycombBox presets**: notes as in 1; then renders against Reaktor 2025 (`study2025/render/`, from the
   user's `poly2025.RPP`) and against PolycombBox (`tools/polycomb/moving_saws_test.py`, `tremolo_render_test.py`),
   judged by level / band / pitch-track differences, since the engines differ elsewhere.

### 5.2 Steps (each shippable alone; presets sound the same after each)

| # | Step | Visible change | Proof |
|---|---|---|---|
| 0 | Prerequisite: presets 204 / 206 move from the generic node "SC PolycombBetaBox*" to the Box (the generic node loses pitch control in step 2) | none | render 204 / 206 tracks 13 / 14 before / after |
| 1 | `scPolycombBetaPitch.h`: pure C++ map model (shapes, laws, tables, `pitchArrays`) + migration old keys → map, with `notes_test` (a)/(b) on all presets. The window's note display uses it (now right for the 1.7 / 6 / 7 laws too) | display only | 1 (a, b) |
| 2 | SynthDef: the 75 pitch controls become `\pgeo \pset \pseq \ptab \ext \pclk`, same arithmetic; the node fills the arrays from the *old* keys (snapshots unchanged) | none | 1 (c), 2 |
| 3 | New Pitch tab and map settings in snapshots; old keys migrated on load (banks and saved patches), banks rewritten by the converter; Legacy tab loses the pitch controls | new tab | 1 on migrated banks; 2 old bank file vs new bank file |
| 4 | Harmony steps: 8 steps, transport / notes / played key advance, orders, slide, Played notes as table; converted presets keep the free clock | new row | 2 (old presets untouched); unit tests for orders; renders of new features |
| 5 | Played notes as voices: extra-voices rule; Motion options for PolycombBox's glide / detune / vibrato laws (with the agreed "PolycombBox engine options" step) | options | TREMOLO / MOVING SAWS notes, then renders |
| 6 | 2025 law parts (`\pharm`, warp shape, Post Q, Poly8, Circles, trans%, MIDI trans / inv, H), then the OCTOBER 2020 bank with the other 2025 parts | Law 2025 | 1 on the 35, Reaktor renders |

---

## 6. Risks and open questions

1. **Exactness standard**: accept "every note within 1e-4 st and renders below -120 dB" where the node now adds
   numbers the SynthDef used to add, or insist on bit-identical renders (then the node must send unsummed parts and the
   layout grows)?
2. **Generic node**: after step 2 the generic "SC PolycombBetaBox*" node cannot set pitch (arrays). Fine once presets
   204 / 206 use the Box?
3. **Fold Global Pitch Knob / Fine / Bend into Transpose?** Simpler (three fewer controls); old presets then show
   their real transposition (e.g. -15 st) in Transpose.
4. **Clock**: converted presets keep today's free clock (counts from the synth's start); new sounds default to the
   transport. Or move everything to the transport (changes when steps fall relative to the first note)?
5. **Step 1 = each map's own scale**: the older sequencers work this way and it lets each map keep its scale when the
   steps are off. Is that the model you want, or should all steps be equal (2025's way)?
6. **Number of steps**: 8 (2025 has 4, PolyComb 10 has 4)?
7. **Played notes as the scale**: rooted on the lowest held note and moving the map by whole octaves (PolycombBox's
   Follow), right for you?
8. **Morphs** between presets with different laws or tables switch at the midpoint (as discrete controls do now);
   PolycombBox's pitch morph (`scPolyCombPitchMorph`) could follow later.
9. **Risk**: float ties in the Sine shape (exact quarter-cycle values) could round differently in C++ than in
   SuperCollider; the notes test covers every preset, and the C++ code must use float32 and SC's round (floor(x + 0.5)).
10. **Risk**: changing the Law chip on an old preset changes its sound by design; the chip says so in its tooltip.

---

## 7. Decisions (the user, 2026-12-25: "go with recommended answers")

1. "Sounds the same" = every voice's note within 1e-4 semitone and seeded renders below -120 dB where only the place of the
   arithmetic moved (bit-identical where nothing moved).
2. The generic node "SC PolycombBetaBox*" may lose pitch control. (Step 0 is already satisfied: presets 204 and 206 use the Box
   node "SC polycombBetaBox"; no preset or macro uses the generic node.)
3. Global Pitch Knob, Fine and Bend fold into Transpose (old presets show the summed value, e.g. -15 st).
4. Converted presets keep today's clock counting from the synth's start; only new sounds follow the transport.
5. Harmony step 1 = each map's own scale.
6. Up to 8 Harmony steps.
7. Played notes as the scale: rooted on the lowest held note, moving by whole octaves.
8. Morphs between presets with different laws switch at the midpoint, as now.

---

## 8. Implemented (2026-12-25): steps 1 to 3, and where the build differs from section 2.2

* Node model: `src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h` (Map, migrate(), pitchArrays(), notes(),
  fields()). Tests: `notes_test.py` (1a/1b), `probe.py` (1c, probe build `~pitchProbe = true`), `nullrender.py` (2),
  `mapbanks.py` (bank rewrite), `pitch_native.cpp` / `pitchlib.py` (the C++ model run natively with the app's flags).
* Arrays as built (the .scd's PITCH block names every slot): `\pset` slot 0 is the SynthDef's law code (the older
  Tonal Mode 0..6: the node derives it from Notes + Rules), slot 1 the index chain (0 Mapping, 1 1.7, 2 / 3 PolyComb
  6 / 7 osc / res), slot 26 Detune Wide (kept apart: the SynthDef adds it in its old order). `\pseq`: 0 the
  resonators' clock, 1 the oscillators' (redraw) clock, 2 Gate Trans, 6 + 8 step + 4 set + (address, size,
  inversion, root) for steps 1..8. `\pgeo` holds the operand the SynthDef multiplied by Step (rounded wave; 1.7:
  (place / voices) ^ Bend; PolyComb 6 / 7: their rounded forms). Tables: the 62 library rows stay a constant buffer
  (same addresses as before: bit-identical lookups); `\ptab` (12 x 33) is a second buffer, written by one `BufWr`,
  for user tables (address >= 744). `\pclk` is not added yet (step 4: transport advance).
* Global Trans and the table's key fold into Shift (whole numbers in every preset); Global Pitch Knob folds into
  Transpose: the node sends Transpose's whole part as `\gpitch`, the fraction as `\transpose`, so the SynthDef sums as
  before. Fine and Bend stay controls (presets 204 / 206 automate them on the timeline): the Pitch tab shows them only
  when they are not neutral or are published. Per set, Transpose = Pitch + 12 x Octave and Detune = Detune + Wide are
  one slider each over their stored parts.
* The random draws keep the old order in scsynth (the octave / key / transpose draws are made in the old order on
  purpose): every proof renders bit-identical, not only below -120 dB.
* Ready for step 4: steps up to 8 in the arrays and the SynthDef (Select over 8 entries), step tables any library row
  or a user table; missing: `\pclk`, advance modes other than the free clocks, orders, slide, Played notes as table.
  Step 5: `\ext` slots 1..15 reserved (extra-voices rule, held-note table). Step 6: `\pharm` not added; 70 control
  names free (185 of 255).

---

## 9. One law (2026-12-25, the user: "convert all snapshots to a single law")

The Law chip (PolyComb 10 / 1.7 / 6 / 7), the per-set Rules and the legacy-only popover entries are gone. Every sound
plays PolyComb 10's law; what the older laws did differently is either baked into ordinary map settings or kept as a
small general option. Saved maps carry `Pitch_Map_Version` 2.

* **The law** (both .scd files and `scPolycombBetaPitch.h` `notes()`, bit for bit): the index is the shape's place x
  Step through PolyComb 10's chain (random index, Reverse, modulo 128, rounded, Group); **Custom** adds each voice's own
  step x Step after that chain (a fraction or a negative step plays as it is), and each voice's **offset** (semitones)
  after the law. Notes: Scale steps (PolyComb 10's sequencer), Harmonic series (over 60 + Shift + the set's own octaves;
  a negative index below the base: 1.7's subharmonics), Key map (the nearest key, a fraction kept: 1.7's Scales rule;
  it now adds the set's Octave too). The Mono LFO's Transpose and Interval move the oscillators' map (as PolyComb 1.7;
  no PolyComb 10 preset used them).
* **General options** (each set, under "More"; shown when used): *Lowest note* (0; the older laws -140 / -37),
  *Key follow* (1; PolyComb 6's Scales & Chords 2), *Whole keys* (key map: the key below, the fraction dropped:
  1.7's Manual tables), *Round pitch* (rounds law + offset + detune: it acts on the detune draws and on Mono LFO
  movement, so it cannot be baked).
* **Baked by the migration** (`pcbPitch::migrate()`, one function for the node and `mapbanks.py`): 1.7's places from 1,
  Circle, Bend, PolyComb 6 / 7's rounded places and Repeat -> a Ramp (+ Shift) where that gives the same numbers, else
  Custom (places x the older Step where the products are exact, always under a Mono LFO's Interval); a first voice lower
  and a step the older sequencers cut -> offsets; 1.7's harmonic Base -> Shift; random index 0 and no detune clock on
  the older sets (they had neither); the resonators' random key on their clock (Scales & Chords 6); a PolyComb 10
  harmonic oscillator set takes the resonators' octave settings.
* **Dropped**: the 1.7 detune draw sequence (the detune is drawn per note as PolyComb 10 does), PolyComb 6's octaves
  added after the scale glide, the 1.7 / 6 / 7 index chains, Tonal Modes 2..6 in the SynthDefs.
* **Proofs**: `onelaw_test.py` (every voice at rest, 365 bank presets + the 120 library snapshots + the saved
  SANDGLASSDUST patches: 0 bits differ, also at played notes 48 / 67); seeded renders with draws off, installed builds
  against the new ones (single synth and parts, 20 s, a second note): 357 of 365 bit-identical, the 8 others are Mono
  LFO Interval presets (float rounding of the moving index: -16 .. -27 dB in the null, the same pitch to 1e-5 st) and
  Scales & Chords 6 presets (octave after the glide: -72 dB and lower). With the draws on, the 76 presets of changed
  behaviour over time and the detune off: 2 flagged by statistics against 16 by the null (seeds alone); with the detune
  on, the PolyComb 1.7 presets differ by their detune pattern (1.7 drew the same sequence every time), 5 of 10 plain 1.7
  presets flagged.
* **CPU** (% of one core, parts, the node): SANTI sounds 2.95 -> 2.85 (MASS) .. 12.21 -> 11.98 (TREMOLO); generic
  Selected/0 7.23 -> 6.89, 2018/19 6.22 -> 5.83. The voice synth 849 -> 774 UGens (2 channels), the single synth 17674 ->
  16084.
* The older tests `notes_test.py`, `probe.py`, `nullrender.py` and `census.py` read the version-1 world (Tonal Modes);
  `onelaw_test.py`, `mapbanks.py` and `pitch_native` are the single law's.

## Follow the oscillators, Chance / Direction, Harmony and Motion cards (2026-12-26)

* **Follow the oscillators** (`Comb_Map_Follow_Osc`, default off; \pset slot 28 of the resonators): each resonator voice
  plays its oscillator voice's note inside the SynthDef (both files): the oscillators' law, Harmony steps, random draws,
  scale glide, offsets, played notes, then their Round pitch, voice glide (\pmot[0]) and Lowest note; the resonators'
  Transpose, Fine, Detune and Vibrato after it. Damp2 reads the followed note. Window: the resonators' columns 1-2 and
  motion grey out, column 3 stays live.
* **Chance** (`*_Map_Oct_Chance`, 1) and **Direction** (`*_Map_Oct_Dir`: up / down / either way, 0) of the random
  octave, per set. \pset slot 29 holds 1 - Chance (0 = every voice jumps), slot 30 the direction: a SynthDef or node that
  never sends them plays as before. The coin: a CoinGate per voice, triggered only while the chance is below 1 (no
  random number is used at Chance 1, so every other draw of the synth keeps its value); a draw in the synth's first
  block (the TRand made then) gets its coin on `started`'s edge.
* **Fold-away**: the resonators' random key that is never drawn (scale steps, no Harmony steps for them, not on their
  clock) loads as Shift (`foldKeyStart`, scPolycombBetaBox::complete; not while either key is published). Bit for bit
  the same notes: `fold_test.py`. 53 of the 494 converted presets fold.
* **Audition**: \pseq slot 3 = a Harmony step + 1 held by the window (never saved); only the tables read it, the clocks
  and the draws on a step's return run on underneath (an override of the step counter itself moved random draws in
  sclang's UGen order: 56 presets differed with the draws on).
* **One clock**: the window shows the step length; the oscillators' redraw clock moves with it while both are equal and
  is shown apart when a preset keeps its own (`Pitch_Redraw_Beats` differs from 16 in 56 presets, from the step length
  in 33). Both values stay stored.
* **Proofs** (scratchpad hm/): the pitch model against the LFO port's, every converted preset (banks + library, 494):
  9210 records (at rest u 0 / 0.37 / 0.5 / 1, played 60 / 48 / 67, and with random draws), 0 differ in any bit, folded or
  not. Parts renders (the LFO port's harness, 366 bank presets, \pmot from the map): new build vs LFO-port build, draws
  off and draws on, 366 / 366 bit-identical. Follow: the resonators' map scrambled under Follow, 10 presets, bit-identical
  renders; the single SynthDef's probe: comb pitch = osc pitch per voice, bit for bit except voice 1 under a voice glide
  (1 ulp, 3.8e-6 st: sclang folds the two sums with a different number of terms), tuning column +7.25 st to 7.6e-6.
  Chance: 0.25 / 0.5 / 0.8 within 2 standard errors (each voice and one for all); down / either way as expected.
