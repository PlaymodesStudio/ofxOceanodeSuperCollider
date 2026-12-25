# POLYCOMB_2025 study

Files studied: `~/Desktop/POLYCOMB_2025.ens` (2025-09-21, "2025") and `~/Desktop/POLYCOMB_2025_8ch.ens`
(2025-09-30, "8ch"), against PolyComb 10 (`…/SANDGLASSDUST/ENS/PolyComb_10_espills_quad_24_cristalls.ens`, "10"),
9 (`PolyComb_9_32OSC`), 16osc_mass, 8, 7, 6 and 1.7.

**Measured** = read from the files by the scripts in this folder. **Inferred** = my reading of a netlist or a
pattern, not checked by a render. Every table here is reproducible with the scripts listed at the end.

## 0. The decoder, and how the snapshots were read

The extractor's snapshot values are **wrong for this file**, not only the names:

* It maps a snapshot record's local id through snapshot ids that are unique in the whole file. The 2025 ensemble
  has **10 instruments** (Synth 143572, Compressor 338398, delay2 357079, reverb/Metaverb 357822, 3-Band EQ 359182,
  Vol 360615, Tube 3X 413301, SineShaper 413373, **Harmony 432691**, Brick 0-51 516865) whose ids overlap. So in every
  snapshot (all banks, not only OCTOBER 2020) it **drops** the Synth's Pre Cut (sid 8), Pre Res (9), Shape (11), Post
  Res (12), Post Cut (21) and Osc Pitch (128) and reports the ensemble's panel value instead (e.g. DESFASES-NOTCH:
  decoder Cut 58.6, real 79.8; Shape 2, real 1), and maps two Synth records (Receives 158, 134) onto **Harmony**
  controls (Post Quantize, Overtones Q).
* An OCTOBER 2020 snapshot is an **ensemble** snapshot: one DSIN entry (tag 101) holding one state per instrument,
  in instrument order (Synth 373 records, Compressor 9, delay2 8, reverb 5, EQ 11, Vol 1, Tube 3, SineShaper 3,
  Harmony 93, Brick 3). The extractor reads only the first (Synth) state and names it by that state's inner name,
  which is the Synth's selected instrument snapshot at store time: "TEST-CHANS" (BEAMS slot 2). The Harmony inner
  name is "arabian 1" (Harmony's own bank "Bank 1": arabian, arabian 1, gerard).
* The values themselves are not misread or misassigned: the 35 Synth states are 35 different record sets (none equal
  to BEAMS/TEST-CHANS), each in its own entry, and the extractor's `container_name` already carries the true name.
  The regex over `DSINl…DSIN` finds 406 names; they equal, in file order, the container names of the 403 Synth states
  + 3 Harmony states (406/406). The names are correct in `container_name`; only `name` is the inner one.
* Receives (`Receive` modules) store their **chosen Send** per snapshot (sid at record +0xd2), Snap Values at +0x59;
  the extractor treats neither as a control. This is how modulation routing (and LFO3) is stored.

Fix for `ReaktorPatchExtractor.swift` (described, not applied): build the snapshot-id table **per top-level
instrument** (adding Receive +0xd2 and Snap Value +0x59 ids); attribute every record run inside an ensemble
entry to an instrument (by id set, ties such as Tube 3X / Brick by instrument order) and emit one state per
instrument; map instrument-bank snapshots with that instrument's table only; report `container_name` as the name.
`snapraw.py` does exactly this in Python, and every value in this study comes from it, not from the extractor.

Receive values are Send ids (Synth: 13 ids 191 … 241 for its 13 Sends, given in creation order:
191 PolyLFO1, 192 PolyLFO2, 199 chsize, 200 root, 204 chpoly, 231 LFO1, 233 LFO2, 235 LFO3, 237 delta, 238 nvoices,
239 PolyLFO3, 240 Tremolo, 241 ADSR). Checked: every stored nvoices / chsize / root receive reads its own Send
(396 / 72 / 72 of 396 / 72 / 72), `sends25.json`.

## 1. What is unchanged from PolyComb 10 (Synth instrument, section by section)

Snapshot ids: only **32** of the Synth's 323 panel controls keep a PolyComb 10 snapshot id (29 with the same label).
The rest were re-created; many were copy-pasted, and Reaktor copies a pasted control's snapshot values, so
`oldmatch.py` finds the PolyComb 10 control each one carries in the old banks (raw word equal in ≥ 95 % of 355
same-named snapshots). Core cells compared with `audio_corecmp.py` (canonical form; equal = same computation).

| Section (2025 name ← 10 name) | controls: same sid / carry 10 values / new | Core cells | Verdict |
|---|---|---|---|
| Oscillator Bank ← Osc | 5 / 6 / 10 | 4-Wave Slave (143609 = 10's 15394), FM sine 143614 = 15414, Noise, Impulse ×2, Saw 532592 = 54356 same; **BLIT Saw 523671 new** | sources unchanged; **new shapes `click` (9), `sample` (10), `BLsaw` (13)**; FM gets an ADSR (2000–2004, env amount 0 in all OCT presets); Sample macro (Samp, Ls, LL, gain, 2 fine, LFO2) |
| Pre-Resonators Filter ← PRE-CUT | 4 / 0 / 4 | **new**: "Audio old" filter core (5225 modules) + "Shape" panel/display | **changed**: Cut/Res/LFO1/LFO2 same sids and ranges; the hp2…lp4 list (sid 10) is gone, replaced by Filter Type LP/BP/HP/N (2092) and slope 6/12/24 dB (2094/2095/2096) |
| Post Resonators Filter ← POST-CUT | 4 / 4 / 5 | same new filter core | changed as pre; adds an ADSR on cutoff (2017–2021) |
| Oscillator Pitch Modifiers ← Oscillator Pitch Set | 6 / 2 / 1 | 144219 = 10's 114518 | same, but **Pitch (128) range −12..12 → −36..36** (same stored position = 3× the semitones); per-pitch vibrato added (1828–1830) |
| Resonator Pitch Modifiers ← Resonator Pitch Set | 0 / 8 / 2 | 285939 = 114518, clipper 291275 = 72792 | same controls re-created (carry 10's 56/127/638/1330/1336/1341); "OscP" switch, vibrato added |
| PolyTremolo ← Post-trem | 2 / 0 / 2 | — | same + "rnd" (1701) |
| RingMod ← RingMod | 0 / 0 / 5 | 362448 = 114518 | same structure, ids re-created |
| Resonators ← Reson | 0 / 0 / 6 | Comb2 small cell 464047 = 70929; Comb2/Delay core new | **changed**: 3-way switch carbon / complex / simple (2540). carbon = Comb2 (121 of 123 wires of 10's Comb2; damping input fixed to 96 instead of 10's Damp chain); complex = a feedback-delay loop (Feedback / Delaytime / Delay / E clipper); simple = new Simplecomb. Feed range −1..1.01 → 0..1; Sat Lvl, Color, Damp, Damp2 gone; On switch (2410), GainC, d/w, modulated gain |
| Post-AMP ← Amp | 5 / 0 / 2 | — | A/D/S/R same; **Amp (240) range 0..2 → 0..4** (same position = 2×) |
| Global Pitch ← Global Pitch | 3 / 3 / 5 | polydetune 386059 = 114518 | changed: **10's "Trans" (1313) is now "Inv"** and feeds the pitch maps' index (an inversion), not semitones; adds polydetune (2012), bend (2650), three routable mods |
| POLY LFO1/2 ← POLY LFO1/2 (oscillators amp/freq) | 0 / 2 / 42 each | **all new** (MultiWave LFO 137 modules, deterministic cells, Line, clips) | **rebuilt**: no wave list; mode switch deterministic / random / brownian / monobrownian (2118/2512/2690); skew/round/pwm shaping, Len, BPM*/÷, sync, ease, Frn, ph+, loop, Sym/%/Rndm/iQ, Gated ADSR, vib, pow, "Laser Opacity" post-processor |
| POLY LFO3 | 0 / 2 / 42 | as POLY LFO1 | **new** (third copy) |
| LFO1, LFO2 ← MONO LFO1/2 | 0 / 1 / 9 | MultiWave LFO 455497 / 491011 = 10's 22710 | same core; ids re-created |
| LFO3 | 0 / 1 / 9 | 491100 = 22710 | **new** (third mono LFO, same core) |
| Oscillators / Resonators Pitch Map ← Sequence OSC / RESO + Mapping | 0 / 0 / 17 each | deterministic cells new | **changed**: the tonal sequencers moved to the Harmony instrument (§2); what is left is the Pitch Index (Step, Length, ph, rept, comb, Invert, Symm, Rndm, Q, pow + new "deterministic" skew/round/pwm), an H/P switch and "offs" |
| Delta: LFO sum Derivative ← DELTA (6/7) | 0 / 0 / 5 | — | diff T, Gain; inputs PolyLFO1/2 |
| subOSC | 0 / 2 / 9 | subOSC core 495441, Sine Shaper 538023 new | **new design**: octave (−3..5), note, Rel, amp, fine, tremolo, routable pitch/amp, sine-shaper dist |
| Sine Shaper (Synth), Tremolo, ADSR, Stereo | new | Sine Shaper 528759 new | new: Sine Shaper after the comb; global Tremolo and ADSR as Sends; Stereo panner (2 outputs) |

Unchanged in substance: oscillator cores, FM, noise/impulse, pitch-modifier cells, ring mod, mono LFO core, the
Chords and Scales tables (§2). Everything else is rebuilt or extended. Full lists: `sections25.json`,
`controls25.json` (every control with id, path, range, step, entries, saved value, the 10 control it shares an id
with or carries).

## 2. What is new

### Harmony (instrument 432691) — the pitch law

Harmony is a separate polyphonic instrument whose outputs P (per voice), S (chord size) and root feed the Synth's
ports P / SIZE / root (Sends chpoly, chsize, root). It replaces PolyComb 10's two Sequence OSC / RESO blocks with
**one** sequencer shared by both pitch maps. Tables (`tables.py` → `harmony_tables.json`, read from the Event Tables
saved in the file): **Chords (7 × 115) and Scales (12 × 65) are identical to PolyComb 10's** (114/114 chords,
60/60 scales against `convert/pitch_tables.json`). Table row = the List's value (Fifth = 1 … ; "Fifth" plays
[0, 5]); chord size by list value: 1 → 2, 2–14 → 3, 15–41 → 4, 42–82 → 5, 83–108 → 6, 109–115 → 7; scale size:
1–18 → 5, 19–28 → 6, 29–60 → 7, 61–63 → 8, 64–65 → 12. User tables are **ensemble data, not stored per preset**:
slot 1 [0 1 5 7 10 11 10 …], slots 2–4 [0 3 7 8 10 …].

Per Harmony voice j = 1..24 (measured netlist, `pitch/harmony.net.txt` regenerated by `pitch_net.py p25 432692 --deep`):

1. `hidx_j = (j − 1) · Step(28) + Inv_slot + inv`, `inv = Inversions + (MIDI Inv switch 1 ? note − 60 : 0)`.
   Inversions = Key(25) + [Quantize_Q(24)(Randomizer(range rndm 22)), |x| (26) folds to positive], redrawn on clock
   events (step button 23). OCT presets: rndm 0, Key 0, Step 1 in all 35.
2. Slot mode (switch 69/111/123/135, set from the "Chords" list: 5 Chords, 4 Scales, 3 User, 2 Overtones, 1 Micro):
   * Chords / Scales / User: `m = 12·floor(hidx/S) + T[row][hidx mod S]` (row = list value; User: S = size fader).
   * Overtones: n = 2·hidx + 2 (Even), 2·hidx + 1 (Odd), hidx + 1 (All); `m = Log(n · Expon(1)) = 1 + 12·log2 n`
     (as wired: +1 semitone; Q button rounds to semitones). S = size fader (96).
   * Micro: `m = hidx · 12 / size` (95).
3. `P_slot = m + Root + 12·Oct + trans` (Root 61/106/118/130, Oct 62/107/119/131); root out = Root + trans; S out =
   the slot's size.
4. Slot index c from the Global Clock: `c = floor(SongPos / (96 / beat)) mod Len` (Song Position in 1/96 notes; beat
   list value = whole notes divided: "1*4" = 4 bars per step), then by mode (List 5): >> c, << Len−1−c,
   >< ping-pong, rndm round(|LCG|·(Len−1)), Probability (Markov: 4 rows of 4 weights in Snap Value Arrays), manual
   (MIDI note mod 12, or OSC × 10), slide (fader 59, 0..3). Smoothed by "smooth" (151). OCT: mode ">>" in all 35.
5. `P = P_slot[c] + Poly8_j`. **Poly8**: with probability poly8 (fader 141, 0..1 position) a voice moves
   `12·round(r1·rng)` semitones (rng 143, 0..4 octaves), × a random sign unless |x| (148); r0, r1, r2 are Reaktor's
   `Random [0..1]` Core macro (LCG ×1103515245 + 12345, & 0x7fffffff, × 4.6566e−10) seeded with the voice number,
   voice + 66, voice + 123, redrawn on "ck" (144: the clock) or a fader change → deterministic per voice.
6. Post Q (switch 159 = 1 on): `P + F[scale][(P − Base) mod 12]` (Reaktor "Scale Fitter", Base unconnected = 0,
   27 scales, List 158). **Same cell as PolyComb 1.7's Scale Fitter** (7292/7191), whose offsets the SynthDef already
   holds (measured on 1.7); the table itself is in an opaque Init Array I could not decode.
7. `trans = Transpose + (MIDI trans 2 ? smooth_153(note − 60) : 0) + Circles + trans%`;
   Transpose = smooth_150(Quantize_Q18(Randomizer(range 16)), |x| 21) + Pitch(19) + fine(20), drawn on clock events
   (step 17); Circles = (count of clock events) · step(160), mod 12 if mod12 (161); trans% = one of four values
   (167–170, default 0/1/5/7) picked by weights (Snap Value Array) on each clock event when switch 171 is on.
8. The new P values reach the Synth when "M" fires (a change of inv + trans, retrigg, or the Gate when G (3) = 1).
   MIDI enters only through Note Pitch − 60 (inv, trans), the Gate, and the manual clock. Harmony is polyphonic, so
   how held notes spread over its voices was not followed further (inferred: each voice sees its own note).

**Synth side** (Oscillators / Resonators Pitch Map, same law, own controls): per synth voice k,
`idx_k = PitchIndex_k + INV + offs` (INV = Global Pitch "Inv" 1313 + a routed modulation; offs 2565 / 2624), then the
H/P switch (2381 / 2623, **P in all 35 OCT presets**):
* P: `pitch_k = 12·floor(idx_k / S) + P_H[(idx_k mod S) + 1]` — the Harmony voices 1..S are the chord tones, the
  synth wraps its own index over them by octaves ("sort V", Iteration over voices).
* H: `pitch_k = root + 12·log2(idx_k + 1)` (harmonic series of the Harmony root).
then `+ transpose` (Global Pitch out P: Pitch + vibrato + polydetune + fine + bend + routed mod), then the Pitch
Modifiers as before. Pitch Index = PolyComb 10's Mapping (same sub-macros) plus the "deterministic" warp: phase
warped by skew (k = (skew + 1)/2; ph < k → ph/2k, else ½ + (ph − k)/2(1 − k)), then a triangle, then x^round, then a
pwm window. skew ≈ 1 makes the warp a plain ramp (27 OCT presets have 0.999999, 8 have 0).

### LFO3 / POLY LFO3 and the routing

Modulation is routed by **Receive selectors** whose chosen Send is stored per snapshot: 44 Receives in the Synth,
13 sources. LFO3 (mono, same core as LFO1/2) and POLY LFO3 (same as POLY LFO1/2) are simply two more sources any
selector can pick. Measured in OCTOBER 2020 (route counted when its gain is not 0): PolyLFO3 → post cut 15,
osc pitch 4, ring 4, reso pitch 2, global pitch 1 (23 presets); LFO3 → Tremolo A 10, Tremolo F 7, comb mix 4, FM 2,
post cut 1, sub amp 1 (21 presets); Tremolo → amp 7, osc amp 2; ADSR → Tremolo A 8; delta → FM 3 / global pitch.

### Other new parts

* **Laser Opacity** (one per POLY LFO: Q 0..12, Scale 0..2, off ±1, smooth, ADSR + button): a quantize / scale /
  offset / smooth / envelope post-processor of the POLY LFO. **Neutral in all 35 OCT presets** (Q 0, Scale 1,
  off 0, smooth 0, ADSR off).
* **polydetune** (Global Pitch, 2012 det 0..1, cell = the detune cell 114518): a per-voice detune added to the
  transpose. Used (> 0) in 23 OCT presets.
* **Sample oscillator**: Shape entry 10 + Sample macro. **No OCT preset uses it** (Shapes: Saw 10, SawFM 7, Sine 6,
  Noise 4, Impulse 4, BLsaw 3, geiger 1). `click` (9) unused; `BLsaw` (13, BLIT saw) in 3.
* **Deterministic LFO option**: in the POLY LFOs it is mode 1 of 4 (deterministic / random / brownian /
  monobrownian); OCT: POLY LFO1 d 19 / b 15 / m 1, LFO2 m 16 / b 14 / d 5, LFO3 m 24 / b 10 / d 1. The same
  deterministic warp is in the Pitch Index (above).
* **Filters**: new core with LP/BP/HP/Notch × 6/12/24 dB (OCT: pre LP in 33, post LP 31 / BP 3 / Notch 1).
* **Global Tremolo, ADSR, Delta** as Sends; **subOSC** redesigned (amp > 0 in 17 OCT presets); **Sine Shaper**
  after the comb (on in 9); **Stereo** (2741).
* **Effects** (separate instruments, stored only in ensemble snapshots): Compressor (core = the Compressor
  cell of 1.7 – 9, 31668), delay2 (Delay 4p core, feed / dw / mode filter / cutoff / reso / BPM× ÷), Metaverb 2.7b
  (Lo/Hi Cut, Mix, Size), 3-Band EQ (On in 6), Vol, Tube 3X (On in 3), SineShaper (on in 11), Brick 0-51 limiter
  (on in 7). Not in 8ch: Compressor.

## 3. Voices and outputs

Polyphony = u32 in the instrument record (+1777, 2025 files +1799); checked against the file names.

| File | Voices | Synth outputs | Ensemble outputs | Instruments |
|---|---|---|---|---|
| POLYCOMB_2025 | 24 | 2 (Stereo macro) | 2 | 10 |
| POLYCOMB_2025_8ch | 24 | 8 | 8 | 9 (no Compressor) |
| PolyComb_10 (24 cristalls) | 24 | 4 | 4 | 1 |
| PolyComb_9_32OSC | 32 | 2 | 2 | 1 |
| PolyComb_16osc_mass | 16 | 2 | 2 | 1 |
| PolyComb_8_beta_Espills | 24 | 2 | 2 | 1 |
| PolyComb_1.7 | 24 | 2 | 2 | 2 |

Voice-count dependent in a snapshot: **Voices** (2597) is a fraction: `nvoices = round(Voices × polyphony)` (OCT:
24 in 22 presets, 17 in 9, 12 in 2 …) — the same preset in a 32-voice file plays 23 voices. Through nvoices / Voice
Info everything spread over voices depends on it: the Pitch Index (divides by nvoices + 1), POLY LFO phase spreads,
Harmony's per-voice index (more voices = more chord tones / octaves), Poly8 and other per-voice seeds (voice
number), Stereo placement (v / nv).

## 4. POLYCOMB_2025 vs POLYCOMB_2025_8ch

Measured (`snapraw.py`, module ids): the same modules (same ids) except: 8ch removes the Compressor instrument and
its ensemble wiring, adds 6 outputs to Stereo, the instrument and the ensemble (8 Outs) — 22 modules only in 2025,
32 only in 8ch. All Core cells identical except the Compressor's two. Panel values (the file's current state) differ
in 107 controls. Snapshots: identical record for record in every bank (402 of 403 Synth states, all Harmony and FX
states) **except OCTOBER 2020 "256"**, which 8ch stores again with 4 more records (Circles, trans%, Tremolo
receive/A) — 8ch's "256" was re-stored later. 8ch's ensemble snapshots have no Compressor state.

## 5. Snapshot provenance (both files; full table `provenance25.json`)

Evidence: records stored vs empty (an empty 32-byte record = the control did not exist when the snapshot was last
stored), equality with the same-named snapshot (same bank / slot) of the older files on every shared control
(Receives excluded: Send ids are numbered per file), and raw comparison with other files of the line
(`oct_vs_older.py`, `oct_names_elsewhere.py`).

| Bank | Snapshots | Stored of 373 | Most likely made by | Evidence / confidence |
|---|---|---|---|---|
| OCTOBER 2020 1–34 | 34 | 358–364 | **polycomb_newlfo6** (2020-09-26) | high. The bank and these 34 names exist in polycomb_newlfo6 / _stereo / _stereo_midi (2020-10-29), PolyComb_Morph2 (2021, 2022), Astral, arp (2022), polycomb_midi_simple_c (2026). Synth states **identical to newlfo6_stereo_midi on every record both store** (34/34; the 2025 file stores nothing more, stereo_midi one record more each); vs newlfo6 identical in 26 (the rest differ in the top-level Amp, stored only later); Harmony states equal to newlfo6's (85/85 shared records). So the 2025 file carries them unchanged. |
| OCTOBER 2020 35 SAPIENS_MELODRAMA | 1 | 364 | 2025 file (new) | high: the name is in no other file |
| SELECTED | 128 | 65–72 | as PolyComb 10's (legacy eras: A 1–82 = 1.7, B' 83–128 = 6) | high: identical on every shared control to the same slot of 10, 9, 8, 7 and 6 (128/128 each) and of 1.7 (82/82) |
| Bank 2 | 128 | 64–72 | 1.7 (era A) | high: identical to 10, 9, 8, 7, 6 and 1.7 (128/128 each) |
| 2018 1–86 | 86 | 80–113 | as PolyComb 10's (eras B 34, C 10, D 41 for 1–85) | high: identical to 10 (85/86), 9 (86/86), 8 (73/73); to 7 45/48 and 6 34/37 (presets re-stored in 8–10 differ). **xespills (86)** equals PolyComb 9's and differs from 10 on Global Pitch (1310): the 2025 line took it before 10 changed it |
| 2018 87–96 analog, sonifica1–5, epic, artemisa, trapsonar, resoclicks | 10 | 85 / 113 | the **sonificator** line (2018) | medium: in no 1.7/6–10 file; names found in PolyComb_4osc_sonificator*_minimal / 16osc_sonificator (trapsonar, resoclicks only in sonificator_4_minimal) — doubtful until the inventory compares values |
| Bank 3 VENT, VENT 1, WIND, 256, mmin9 | 5 | 68–72 | 6 / 7 | high: identical to the same slots of 10, 9, 8, 7, 6; "256" differs from 1.7's SELECTED "256" (8 of 12): a later version |
| Bank 3 256_2 | 1 | 364 | 2025 structure (instrument snapshot, no Harmony state) | high |
| Bank 4 prometheus, space-drone (hold) 2, griffi, atmospheres1 (hold), the moon, 257 | 6 | 72 | **1.7** | high: identical to the same slots of 10–6 and to the same names in 1.7's SELECTED (12/12) |
| Bank 4 LULLABY, ENO | 2 | 72 | 6 / 7 | high: identical to 10–6; 1.7's Bank 2 LULLABY differs (8 of 12), ENO is not in 1.7 |
| BEAMS INIT | 1 | 113 | an edited copy of 2018 "INIT" (9 of 27 shared controls differ) | medium |
| BEAMS TEST-CHANS | 1 | 117 | the newlfo / cyclo line (2019; BEAMS and TEST-CHANS first appear in polycomb_reese / newlfo, Nov 2019) | doubtful (name evidence only) |
| Harmony "Bank 1": arabian, arabian 1, gerard | 3 | 93 | 2020 line (Harmony-only presets) | — |

Same names in Bank 3 / 4 (VENT, 256, prometheus, griffi, the moon, ENO, LULLABY): stored values equal to their
older namesakes on every shared control; no edited variants. OCTOBER "256" / "MASS" / "BASS" share only a name
with SELECTED 65 / 2018 74 / SELECTED 77 (8 of 23, 12 of 29, 9 of 23 shared controls equal): different sounds.

The old banks' extra stored records (15–40 per snapshot, e.g. FM / post-filter / global ADSR = the Amp ADSR, every
vib VibA = Global VibA, polydetune = resonator det, Laser Opacity Q/Scale/off) are **copy-paste inheritance**, not
re-stores: Reaktor gave the pasted controls their source's value in every snapshot. Some sources are not PolyComb
10 controls (Sample gain / LFO2, post-filter env 2021: values of an intermediate version).

## 6. What each preset uses

Legend in `features.py`; data `features25.json`. map = H/P switches (osc/reso); Harmony = mode, Len, chord / scale
per stepped slot with root and octave; extras: rT random transpose, MIDI-T MIDI note transposes, P8 Poly8 with
probability > 0, PQ Post Q on, Ci Circles step, sm smoothers, Inv slot inversion; LFO modes d/b/m per POLY LFO;
post-10 blocks: routes from new sources, FMlfo (FM LFO gain, exists in 10), Fenv post-filter env, sub subOSC amp,
SinSh Sine Shaper, pdet polydetune, GPmod Global Pitch mods, offs pitch-map offs, ftype non-LP filter; fx
(comp = Compressor switch value, not decoded which is on).

| # | preset | src | comb | map | Harmony | Harmony extras | LFO modes | post-10 modulation / blocks | fx |
|---|---|---|---|---|---|---|---|---|---|
| Oct 1 | DESFASES-NOTCH | Saw | carbon fb0.27 dw1.00 | P/P | Chords L1: m9+5 r0 o3 | MIDI-T | ddd | LFO3>post cut offs3/0 ftype1/4 | comp1 dly0.6 rev0.21 brick eq |
| Oct 2 | EILLISH | SawFM | simple fb0.71 dw0.17 | P/P | Chords L4: M7 r2 o2; Major r4 o2; Minor r1 o2; M7 r2 o2 | MIDI-T sm | bmm | pdet0.09 GPmod | comp2 dly0.0 rev0.40 eq |
| Oct 3 | MASS | Noise | complex fb0.98 dw0.92 | P/P | Chords L1: m9 r4 o2 | MIDI-T | bmm | SinSh pdet0.31 offs10/0 | comp2 dly0.5 rev0.16 |
| Oct 4 | 256 | Saw | simple fb0.99 dw0.09 | P/P | User L1: user4 r0 o2 |  | dmm | FMlfo sub0.06 pdet0.13 offs10/2 | comp2 dly0.2 rev0.27 brick eq |
| Oct 5 | REEZE EXCITER | Saw | carbon fb0.99 dw0.67 | P/P | Chords L1: m9 r4 o2 | MIDI-T | dmm | pdet0.32 GPmod offs10/0 | comp2 dly0.2 rev0.20 sinesh |
| Oct 6 | I AM THE MOTHER | SawFM | simple fb0.95 dw0.91 | P/P | Chords L1: WTCluster r0 o6 | MIDI-T PQ Japan Inv2 | bbb | PolyLFO3>global pitch FMlfo pdet0.14 GPmod | comp2 dly0.3 rev0.18 brick |
| Oct 7 | D E S F A S E S | Saw | carbon fb0.27 dw1.00 | P/P | Chords L1: m9+5 r0 o3 | MIDI-T | ddm | LFO3>tremolo A Trem A from LFO3 pdet0.13 offs3/0 | comp1 dly0.2 rev0.12 brick |
| Oct 8 | HOLST PLANETS | BLsaw | carbon fb0.39 dw0.14 | P/P | Chords L4: M7 r2 o2; Major r4 o2; Minor r1 o2; M7 r2 o2 | rT4/Q4 MIDI-T sm Inv3 | bmb | pdet0.09 GPmod | comp2 dly0.3 rev0.40 |
| Oct 9 | IRIDISCENCE | Saw | simple fb0.99 dw0.07 | P/P | Chords L1: m9 r0 o2 | MIDI-T | dmm | LFO3>comb mix sub0.02 pdet0.06 | comp2 dly0.2 rev0.39 |
| Oct 10 | IRIDISCENCE 1 | Saw | carbon fb0.72 dw0.07 | P/P | Chords L1: m9 r0 o2 | MIDI-T sm | dmm | LFO3>comb mix sub0.05 pdet0.17 | comp2 dly0.2 rev0.39 |
| Oct 11 | ADDITIVESAWS | BLsaw | carbon fb0.39 dw0.45 | P/P | Overtones L1: otAll r0 o3 | MIDI-T sm | dmm | sub0.03 pdet0.16 | comp2 dly0.2 rev0.23 brick |
| Oct 12 | MASS-COMPLEX | Noise | carbon fb0.99 dw0.57 | P/P | Chords L1: m9 r4 o2 | MIDI-T | dmm | PolyLFO3>post cut LFO3>tremolo A Trem A from LFO3 GPmod offs10/0 | comp2 dly0.2 rev0.20 sinesh |
| Oct 13 | DISTORT | Noise | carbon fb0.99 dw0.57 | P/P | Chords L1: m9 r4 o2 | MIDI-T | dmm | PolyLFO3>post cut sub0.32 SinSh GPmod offs10/0 | comp2 dly0.2 rev0.20 tube sinesh eq |
| Oct 14 | BASS | Noise | carbon fb0.99 dw0.57 | P/P | Chords L1: m9 r4 o2 | MIDI-T | dmm | PolyLFO3>post cut LFO3>tremolo A Trem A from LFO3 Fenv67.72 sub0.32 SinSh GPmod offs10/0 | comp2 dly0.2 rev0.20 tube sinesh |
| Oct 15 | CLAVINOISE | Impulse | OFF carbon fb0.99 dw0.00 | P/P | Chords L1: m9 r4 o2 | MIDI-T | dmm | PolyLFO3>post cut LFO3>sub amp LFO3>tremolo A Trem A from LFO3 Fenv61.42 SinSh GPmod offs10/0 | comp2 dly0.2 rev0.44 tube sinesh eq |
| Oct 16 | GEIGER | Impulse | carbon fb0.55 dw0.00 | P/P | Scales L1: hirajoshi r4 o2 | MIDI-T | dbb | PolyLFO3>osc pitch Fenv25 offs0/12 ftype1/2 | comp2 dly0.2 rev0.00 sinesh |
| Oct 17 | GEIGER-TONAL | Impulse | carbon fb0.33 dw0.53 | P/P | Scales L1: hirajoshi r4 o2 | MIDI-T | dmb | PolyLFO3>post cut PolyLFO3>osc pitch Fenv25 offs0/12 | comp2 dly0.2 rev0.52 sinesh |
| Oct 18 | GEIGER_WIDER | Impulse | carbon fb0.55 dw0.00 | P/P | Scales L1: whole r4 o2 | MIDI-T | bbb | PolyLFO3>osc pitch LFO3>comb mix ADSR>tremolo A Trem A from ADSR Fenv25 pdet0.13 GPmod offs0/12 ftype2/1 | comp2 dly0.2 rev0.50 sinesh |
| Oct 19 | CANIQUES | geiger | OFF carbon fb0.55 dw0.00 | P/P | Scales L1: whole r4 o2 | MIDI-T | bbb | PolyLFO3>osc pitch LFO3>comb mix ADSR>tremolo A Trem A from ADSR Fenv25 pdet0.13 GPmod offs0/12 ftype2/1 | comp2 dly0.2 rev0.50 sinesh |
| Oct 20 | ENGLISH | SawFM | simple fb0.86 dw0.24 | P/P | Chords L2: M13 r1 o2; M13 r7 o2 | rT7/Q5 MIDI-T P8 p0.24 rng1 up Pitch+12 | ddm | PolyLFO3>post cut sub0.03 pdet0.14 | comp2 dly0.7 rev0.33 brick |
| Oct 21 | OVERTONES | Sine | OFF simple fb0.95 dw0.00 | P/P | Overtones L1: otAll r0 o5 | MIDI-T Inv2 | bbb | PolyLFO3>ring sub0.04 SinSh pdet0.06 GPmod ring | comp2 dly0.3 rev0.34 |
| Oct 22 | CAVE | Saw | simple fb0.99 dw0.13 | P/P | Overtones L1: otAll r0 o5 | MIDI-T Inv2 | bbb | PolyLFO3>reso pitch PolyLFO3>ring SinSh pdet0.06 GPmod ring ftype1/2 | comp1 dly0.3 rev0.21 |
| Oct 23 | MYSTIC CAVE | Saw | simple fb0.99 dw0.16 | P/P | Scales L1: hirajoshi r4 o5 | MIDI-T PQ Japan sm | bbb | PolyLFO3>reso pitch PolyLFO3>ring sub0.02 SinSh pdet0.12 GPmod ring ftype1/2 | comp1 dly0.3 rev0.48 |
| Oct 24 | TREMOLO PARTIALS | Sine | OFF simple fb0.95 dw0.00 | P/P | Overtones L1: otAll r0 o5 | MIDI-T Inv2 | dbb | Tremolo>osc amp PolyLFO3>ring LFO3>tremolo F LFO3>tremolo A Trem A from LFO3 FMlfo sub0.04 pdet0.10 GPmod ring | comp2 dly0.3 rev0.22 |
| Oct 25 | MANRESA BELLS | Sine | carbon fb0.94 dw1.00 | P/P | Chords L1: Minor r0 o1 | MIDI-T | ddm | LFO3>tremolo A Trem A from LFO3 FMlfo Fenv25 pdet0.11 offs3/0 | comp2 dly0.2 rev0.28 brick |
| Oct 26 | MANRESA BELLS COMPLEX | Saw | carbon fb0.94 dw1.00 | P/P | Chords L1: Minor r0 o1 | MIDI-T | ddm | PolyLFO3>post cut Tremolo>amp LFO3>tremolo F ADSR>tremolo A Trem A from ADSR FMlfo Fenv25 pdet0.16 offs3/0 | comp2 dly0.2 rev0.28 sinesh |
| Oct 27 | CLAVE CLEAN | Sine | OFF carbon fb0.99 dw0.00 | P/P | User L1: user5 r0 o2 | MIDI-T | dmm | PolyLFO3>post cut LFO3>FM LFO3>tremolo A Trem A from LFO3 FMlfo Fenv61.42 sub0.24 SinSh GPmod offs10/0 | comp2 dly0.2 rev0.44 |
| Oct 28 | NIGHT CLUB | Sine | OFF carbon fb0.99 dw1.00 | P/P | User L1: user5 r0 o2 | MIDI-T | dmm | PolyLFO3>post cut LFO3>FM Tremolo>osc amp LFO3>tremolo F ADSR>tremolo A Trem A from ADSR FMlfo Fenv61.42 sub0.09 SinSh pdet0.16 GPmod offs10/0 | comp2 dly0.2 rev0.44 |
| Oct 29 | DOOM FANFARE | Saw | carbon fb0.83 dw0.00 | P/P | Chords L2: Minor r0 o1; Major r2 o1 | rT2/Q2 MIDI-T | bbm | PolyLFO3>post cut Tremolo>amp LFO3>tremolo F ADSR>tremolo A Fenv25 pdet0.16 offs3/0 | comp2 dly0.3 rev0.41 sinesh eq |
| Oct 30 | DOOM WHISTLE | Sine | OFF carbon fb0.69 dw0.00 | P/P | Chords L2: m9 r0 o2; M9 r2 o2 | rT2/Q2 MIDI-T | bbm | PolyLFO3>post cut Tremolo>amp LFO3>tremolo F ADSR>tremolo A FMlfo Fenv25 sub0.09 pdet0.17 offs3/0 | comp2 dly0.3 rev0.41 |
| Oct 31 | DOOM ARPEGGIOS | SawFM | carbon fb0.83 dw0.00 | P/P | Chords L2: Minor r0 o1; Major r2 o1 | rT2/Q2 MIDI-T | bbm | PolyLFO3>post cut Tremolo>amp LFO3>tremolo F ADSR>tremolo A FMlfo Fenv25 GPmod | comp2 dly0.3 rev0.41 |
| Oct 32 | DOOM PAD | SawFM | carbon fb0.83 dw0.00 | P/P | Chords L2: Minor r0 o1; Major r2 o1 | rT2/Q2 MIDI-T Ci+7 | bbm | PolyLFO3>post cut Tremolo>amp LFO3>tremolo F ADSR>tremolo A FMlfo Fenv25 sub0.06 | comp2 dly0.3 rev0.41 |
| Oct 33 | DOOM PAD - FORGIVENESS | SawFM | carbon fb0.83 dw0.00 | P/P | Chords L2: Minor r0 o1; Major r0 o1 | MIDI-T P8 p0.51 rng2 up Ci+7 | bbm | PolyLFO3>post cut Tremolo>amp LFO3>tremolo A FMlfo Fenv25 sub0.06 | comp2 dly0.3 rev0.64 |
| Oct 34 | PERLIN PARTIAL WAVES | BLsaw | carbon fb0.39 dw0.54 | P/P | Overtones L1: otAll r0 o3 | MIDI-T sm | mmm | LFO3>tremolo A Trem A from LFO3 sub0.03 pdet0.16 | comp2 dly0.2 rev0.33 |
| Oct 35 | SAPIENS_MELODRAMA | SawFM | carbon fb0.83 dw0.00 | P/P | User L1: user5 r0 o2 | MIDI-T P8 p0.51 rng2 noclk up slide | bbm | PolyLFO3>post cut Tremolo>amp LFO3>tremolo A FMlfo Fenv25 sub0.06 | comp2 dly0.3 rev0.46 |
| Bank 3 1 | VENT | Noise | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.15 |  |
| Bank 3 2 | VENT 1 | Noise | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.15 |  |
| Bank 3 3 | WIND | Noise | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.13 |  |
| Bank 3 4 | 256 | Saw | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.04 |  |
| Bank 3 5 | mmin9 | Saw | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.11 |  |
| Bank 3 6 | 256_2 | Saw | simple fb0.99 dw0.09 | P/P | (no Harmony state: instrument snapshot) |  | dmm | LFO3>tremolo A FMlfo pdet0.13 offs10/2 |  |
| Bank 4 1 | prometheus | Saw | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.13 |  |
| Bank 4 2 | space-drone (hold) 2 | Sine | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.09 |  |
| Bank 4 3 | griffi | Saw | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.11 |  |
| Bank 4 4 | atmospheres1 (hold) | Saw | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.13 |  |
| Bank 4 5 | the moon | Sine | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.13 |  |
| Bank 4 6 | 257 | Saw | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.26 |  |
| Bank 4 7 | LULLABY | Sine | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.07 |  |
| Bank 4 8 | ENO | Sine | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | FMlfo Fenv100 pdet0.07 |  |
| BEAMS 1 | INIT | Saw | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | Fenv50 |  |
| BEAMS 2 | TEST-CHANS | Sine | ? fb0.00 dw0.00 | ∅/∅ | (no Harmony state: instrument snapshot) |  | ∅∅∅ | Fenv50 |  |

**Convertible with today's rules: none of the 35.** Every OCTOBER preset uses, at least: the Harmony / P pitch law
(35), the rebuilt POLY LFOs (35: they feed osc amp, cutoff, FM, delta), the new pre/post filter core (35), and
per-preset routing of modulation sources (35). Beyond that: LFO3 21, PolyLFO3 23, subOSC 17, post-filter env 16,
polydetune 23, Sine Shaper 9, Tremolo/ADSR sends 9/8, comb "simple" 7 / "complex" 1 (and comb off in 7), BLsaw 3,
Len > 1 chord sequences 8, random transpose 6, Poly8 3, Post Q 2, Circles 2. Bank 3 / 4 / BEAMS (except 256_2) are
old instrument snapshots: convert them from their PolyComb 10 / 1.7 / 6 originals, not from this file.

## 7. Can the 2025 file serve as the single source for SELECTED / Bank 2 / 2018?

Values: **yes, they are the same snapshots** — 354 of 355 same-named PolyComb 10 snapshots are identical on every
shared control (xespills differs in one control, INIT/BEAMS is a different snapshot).

As a source: **no**. Measured: the 2025 old-bank snapshots hold 64–113 of 373 records (PolyComb 10 holds 93–342 of
422 for the same presets). PolyComb 10's filter-type lists, comb macro (Sat Lvl, Color, Damp, Damp2, mix laws),
POLY LFO waves and settings, sequencers / tonal modes, Mapping and most pitch-set controls were deleted and
re-created without their values. What the 2025 file stores beyond the shared controls is inheritance from
copy-pasting (ADSRs = amp ADSR, etc.). And played in 2025 these presets change meaning: osc Pitch ×3 (range),
Amp ×2 (range), Global "Trans" becomes an inversion index, and they store no H/P switch and no Harmony state, so
they play through whatever chord the Harmony instrument holds. Keep converting them from 10 / 1.7 / 6 / 7 as today.

## 8. Proposed SynthDef additions (all options defaulting to today's behaviour)

Ordered by OCTOBER presets unlocked (all four first items are needed by all 35; a preset plays faithfully only with
all of its items).

| # | Addition | Presets | Effort / risk |
|---|---|---|---|
| 1 | **Harmony pitch law**: option "Pitch law: PolyComb 10 / 2025". 4 slots × (mode Chords / Scales / User / Overtones / Micro, list row, Root, Oct, slot Inv, User size + per-slot 12-value user table), Len / beat / clock mode, Transpose (Pitch, fine, rndm, Q, step, abs, smooth), Index Step, Inversions, MIDI trans / inv with smoothing; Synth side Pitch Index (10's Mapping + deterministic warp), H/P switch, offs, Global Inv. Reuse conv_pitch / the existing Chords & Scales tables (identical). | 35 | high effort (a C++/sclang re-implementation of a sequencer + per-voice index wrap), low–medium risk: laws are read off the netlist; clock timing vs host transport needs a check |
| 2 | **POLY LFO 2025 model** (deterministic / random / brownian / monobrownian, skew / round / pwm, Len, BPM, ease, Frn, ph+, Sym/%/Rndm/iQ, Gated, vib, pow); Laser Opacity can stay out (neutral in all) | 35 | high / high: the 137-module LFO core, "transverse" and "Line" still need reading; brownian sequences come from seeded randoms — exact match possible only if their seeds are found |
| 3 | **Filter core 2025** (LP/BP/HP/Notch × 6/12/24 dB) as a new filter model | 35 | medium / medium: a 5225-module core to read; mapping LP12→lp2, LP24→lp4 would be an approximation |
| 4 | **Routing**: per-destination source selectors (PolyLFO1/2/3, LFO1/2/3, Tremolo, ADSR, delta) — the Box's modulation matrix can express it in the converter if LFO3, POLY LFO3, Tremolo, ADSR and delta exist as sources | 35 (LFO3 21, PolyLFO3 23) | medium / low (LFO3 = same core as LFO1/2) |
| 5 | Comb options: carbon = Comb2 with damping constant 96; "simple" (Simplecomb); "complex" (feedback-delay loop, compare with Loop 1.7); comb On switch; Feed 0..1 | carbon 20, simple 7, complex 1, comb off 7 | low for carbon/off, medium for simple/complex |
| 6 | subOSC 2025 (octave, note, Rel, amp, fine, tremolo, pitch/amp mods, sine-shaper dist) | 17 | medium / medium |
| 7 | Post-filter ADSR envelope (2017–2021) | 16 | low |
| 8 | polydetune, bend, Global Pitch routed mods, pitch-map offs | 23 / 5 / 17 / 19 | low |
| 9 | Global Tremolo and ADSR as modulation sources | 9 / 8 | low |
| 10 | Sine Shaper after the comb (in/out gain, amt, Mult) | 9 | low / medium |
| 11 | Effects: delay2 (34 with dw > 0), Metaverb (34), Brick limiter (7), FX SineShaper (11), Tube 3X (3), 3-Band EQ (6), Compressor (1.7 cell: already modelled for 1.7), Vol | as listed | MixerPro approximations are possible; delay2 / Metaverb / Tube / Brick are new cores: medium–high |
| 12 | BLsaw source; Poly8; Post Q (table from the 1.7 Scale Fitter); Circles; trans% | 3 / 3 / 2 / 2 / 0 | low each |

Cannot be judged without rendering the ensemble: the brownian / monobrownian sequences and their seeds, the new
filter and comb models against PolyComb 10's, Metaverb / delay2 / Tube / Brick, the Post Q table, the overall level
(Amp range, Vol, effects), how incoming MIDI notes spread over Harmony's voices, and clock alignment to the host.
No plugin state exists for this version, so the user would need to provide either (a) renders from Reaktor 6
standalone or a REAPER project with Reaktor 6 hosting POLYCOMB_2025.ens: each OCTOBER 2020 preset recalled as an
ensemble snapshot, 120 BPM (the tempo the snapshots store), one held note of known pitch (e.g. C3/60, so MIDI
transpose = 0) for 8 bars plus 4 bars of tail, transport running from bar 1 (the chord clock follows Song
Position), dry and with the effect instruments on; or (b) a REAPER project / FX chain whose Reaktor plugin chunk
embeds this ensemble, which could be reused for offline renders with any test MIDI.

## Measured vs inferred

Measured: instruments, ids, ranges, steps, saved values, all snapshot records and their equalities, table
contents, voice counts and outputs, cell identities, which presets use which control values, name presence in
other files. Inferred: the semantics of netlists (Harmony law, Poly8, H/P law, deterministic warp, comb types),
Receive ids mapped by creation order (checked on 540 forced cases), unnamed switches' meaning (Compressor 41/42,
reverb 30, delay 9), the sonificator / newlfo origin of 2018 87–96 and BEAMS (names only), polyphony offset
(cross-checked by file names only).

## Files here

Scripts (python3.14; scratch cache in `$STUDY2025_SCRATCH`, default the session scratchpad):
`ens.py`, `labels.py`, `net.py`, `pitch_net.py`, `pitch_core.py`, `ctltree.py`, `audio_*.py` (previous agent: caches,
netlists, cell comparison), **`snapraw.py`** (per-instrument snapshot reader), `extract25.py`, `oldmatch.py`,
`provenance.py`, `features.py`, `sections.py`, `tables.py`, `oct_vs_older.py`, `oct_names_elsewhere.py`,
`macrofp.py`.
Data: `controls25.json` (all controls of all instruments), `presets25.json` (every snapshot state of both files, values
by sid; Receives as Send names), `features25.json`, `provenance25.json`, `sections25.json`, `oldmatch_p10.json`,
`harmony_tables.json`, `sends25.json`, `oct_vs_older.json`, `oct_names_elsewhere.json`, `audio_cells.json`.
