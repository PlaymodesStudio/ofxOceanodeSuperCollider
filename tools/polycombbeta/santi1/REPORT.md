# SANTI_1 on polycombBetaBox: what PolycombBox's six presets need

Research and design, 2026-12-25. Nothing in the instrument, its SynthDef, the presets or `bin/data` was changed. Files
in this folder:

| File | What it is |
|---|---|
| `REPORT.md` | this report |
| `dump_presets.py` | every non-default control of the six presets, defaults read from the node's own source (`--json OUT`) |
| `census.py` | which PolycombBox features the app's 54 PolycombBox sounds use (SANTI_1, `Presets/`, the 45 nodes saved in patches) |
| `ref_render.py` | PolycombBox reference renders of the six presets (the installed builds, seeded), analysed; WAVs deleted |
| `analyze.py` | the measures (level, octave bands, peaks, chroma, envelope / AM / centroid / band movement, stereo, pitch track) |
| `reference/<preset>.json` | the reference analysis: 3 seeds x (with effects, dry), segments 3-24 s, 24.5-31 s (glide), 31-45 s |
| `bench/` | the CPU measurements of §3.1 (test SynthDefs and the NRT timing script) |

Words: **PB** = PolycombBox (`scPolyComb`, Defaults/PolyComb SynthDefs). **Beta** = polycombBetaBox (one synth,
`polycombbetabox.scd`). **Box law** = a PB behaviour added to Beta as an option. "Neutral" = the value at which a
stage does nothing.

---

## 0. In short

* All six presets are **drones** (Drone on, or the older Env Mode 2 the node migrates to Drone), use **Classic comb**
  (PCCombR = `ReaktorComb`), PB's **Classic low-pass** before the comb, the **sine shaper**, **noise LFOs** of the shared
  modulation, **PB's pan spread**, and (all but MASS) MixerPro **EQ + Reverb**. Four play the **SuperSaw**; four have
  **FM** with a per-voice LFO on its amount (CRUSTACIS has FM on, but its Dust source ignores FM); five a per-voice
  LFO on pan.
* Beta already has, in the same law: the Classic comb (its "Loop 1.7" is the same UGen code; only the output
  saturator's level differs: 2 vs PB's 1), the shared LFOs (identical `ModLfoX`), the effect stages (same SynthDefs,
  same keys), the pitch map (DESIGN.md), Pre Cut / Comb Mix / Cut / Pitch matrix targets.
* Missing: SuperSaw, per-voice White, Dust; FM whose depth follows the carrier (PB: 8 x amount x carrier Hz); PB's
  filters (Classic LP; 1.7 = ReaktorMulti4 for MASS's post filter) and a filter bypass; the sine shaper (and turning off
  Beta's fixed saturator); PB's tremolo law (rate x (1 +- random), roundness, no 8 Hz smoothing) with per-voice depth
  and rate; PB's equal-power spread + Pan target + LeakDC output; FM / Pan / Trem Depth / Trem Rate as per-voice
  matrix targets; per-voice glide, "detune drawn once", PB's vibrato law (pitch design step 5); Drone in the node.
* Proposal (§3): **10 new control names** (Beta is at about 185 of sclang's 255 after the pitch step), two
  **OceanodeAnalog additions** (PolyCombOsc waves 9-11; one new idle-cheap filter UGen) so existing presets pay no
  CPU, and node work (Drone, targets, `\modon 3`). Every option defaults to today's behaviour.
* Reference renders of PB are done and analysed (§5); the comparison side waits for the additions.

---

## 1. The six presets, feature by feature

Read from `SANTI_1.json` with `dump_presets.py` (defaults from `scPolyComb.cpp` / `scModulation.cpp`), the score the
node builds (`tools/polycomb/preset_null_test.py score()`, a faithful re-reading of `createAll` / `updateParts`), the
node's map helper (voice pitches) and the SynthDefs. Only audible features are listed; stored values of switched-off
parts (Sub Level 0.554 with Sub off, Ring Pitch / Ratio with Ring off, Post Cutoff with Post Filter off, Comb Map
Scale with Comb Map off, Echo Mix with Echo off, EQ values with EQ off) are ignored.

### 1.1 What the keys mean (PB's DSP, per voice unless said)

| Stage | Keys | DSP (PB SynthDef) |
|---|---|---|
| Gate / amp | `Drone` (old `Env_Mode` 2), `Amp_*`, `Vel_Sens`, `Master` | ModGate holds every gate at 1; ModEnvAr = `Env.adsr(A, D, S, R, curves -4)` at audio rate; PCAmp: env x (gate level (1-vs) + velocity vs) x (1 + Amp mod) x tremolo x Master, then `LeakDC` (0.995: about 35 Hz high-pass) |
| Pitch | `Pitch_External`, `Osc_Map_*`, `Transpose`, `Detune`, `Glide`, `Vib_*` | PCPitch: p = map pitch (or the Pitch vector: extra voices take the last value); d = U(-1,1) x Detune, drawn **once** at synth start; osc note = `Lag(p, max(Glide, 0.02))` (60 dB time) + d + vibrato; vibrato = `SinOsc.kr(Rate x (1 + U(-1,1) x Rate Random), U(0, 2pi)) x Amount` (osc only, not the comb) |
| Source | `SuperSaw`, `White`, `Dust`, `Dust_Density`, `Osc_Amp`, `SS_Detune` | PCOscSSaw: 7 `LFSaw.ar(f + d_k)`, phases U(0,2), d_k = f x k x poly11(SS Detune) for k in [0, -0.110, -0.063, -0.020, 0.020, 0.062, 0.107], sum / 7, `HPF` at the unmodulated note; f = note Hz + FM. White: `WhiteNoise` per voice. Dust: `Decay2(Dust2(note Hz x 2^Density), 0.2 ms, 4 ms) x 3` (no FM). x level x Osc Amp |
| FM | `FM_On`, `FM_Amount`, `FM_Ratio`, `FM_Feedback` | PCFm: `SinOscFB(f x Ratio, fb) x f x clip(Amount + mod, 0, 2) x 8` Hz added to the oscillator frequency |
| Pre filter | `Filter_On` (default on), `Filter_Model`, `Filter_Type`, `Cutoff`, `Resonance`, `Key_Track` | Classic type 0: `XFade2(LPF(x, fc), BLowPass4(x, fc, rq), Res x 2 - 1)`, rq = 1.414 .. 0.02 by Res; fc = (Cutoff + KT x (note - 60) + mod) MIDI. Model 1 = `ReaktorMulti4` |
| Comb | `Comb_On`, `Comb_Feedback`, `Comb_Sat_Level` (12 dB), `Comb_Mix` (1), `Comb_Glide`, `Comb_Detune`, `Comb_Damp` | PCCombR: `ReaktorComb.ar(x, fc, fb, satL, mix, outLevel 1, damp)`; comb note = `Lag(raw note, max(Comb Glide, 0.02))` + own U(-1,1) x Comb Detune, raw note = map pitch + the voice's d **before** the oscillator's glide and vibrato |
| Post filter | `Post_Filter_On`, `Post_Filter_Model`, `Post_Type`, `Post_Cutoff`, `Post_Resonance` | as the pre filter, after the comb |
| Shaper | `Shaper_On`, `Drive`, `Shaper_Mix` | `XFade2(x, sin(x x Drive), Mix x 2 - 1)` (equal power: Mix 0.23 = 0.935 dry + 0.353 wet) |
| Tremolo | `Trem_Depth`, `Trem_Rate`, `Trem_Rate_Random`, `Trem_Roundness` | in PCAmp: 1 - ((w + 1)/2) x Depth, w = clip(SinOsc.kr(Rate x (1 + U(-1,1) x Random), U(0,2pi)) / Roundness, -1, 1) |
| Spread | `Placement` 0, `Spread` 1, `Spread_Center` 0 | 2 ch: voice i at pan 0.5 + (i/(n-1) - 0.5) x Spread + mod, `Pan2` (equal power); > 2 ch PanAz ring; all x 1 / sqrt(max(n / channels, 1)) |
| Modulation | `LFOk_*`, `matrix`, `params` | the shared scModulation (ModLfoX: Noise model = 2D value noise, y = voice index x Noise Scale); routes `(u x 2 - 1 if bipolar) x amount x target range`; "Modulate with" (`params`) = the control's base + amount x source x its range, written per voice by C++ every frame |
| Effects | `EQ_*`, `Reverb_*`, `Echo_*`, `Comp_*` | mixerProEQ, mixerProRvb (SpaceMaster), PCEchoR / mixerProEcho, mixerProComp |

### 1.2 Table (non-neutral values; "-" = off / neutral)

| | Grisey | MOVING SAWS | CRUSTACIS | MOVING SAWS2 | MASS | TREMOLO |
|---|---|---|---|---|---|---|
| Voices | 14 | 6 | 14 | 6 | 4 | 16 |
| Gate | Drone (Env Mode 2) | Drone (Env Mode 2) | Drone (Env Mode 2) | Drone (Env Mode 2) | Drone | Drone |
| Amp env | defaults (A 0.01, D 0.3, S 0.8, R 1, curves -4): only the onset is heard | same | same | same | same | same |
| Pitch source | map: **harmonic series** over note-24 (Harmonic Base 36, Interval 1, Cycle Shift 1): 36, 48, 55.02, 60 ... 81.69 at note 60 | **Pitch External** (Incoming pitches; voices beyond the notes play the last one) | map: semitones, Interval 1, Cycle Shift 1, **Index Random 13** (seed 0: new draw per load): e.g. 61 61 68 61 66 70 64 69 74 74 66 70 72 74 | map: **User scale [0 4 5 7 10]**, Interval 1: 60 64 65 67 70 72 | map: semitones, **Interval 0**, Transpose -24, Fine 0.27: all four at note - 23.73 | map: User scale [0 4 5 7 10], Interval 1: 60 ... 96 (16 voices) |
| Comb pitch | follows the voice (Comb Map off) | follows | follows | follows | follows | follows |
| Detune (once) | 0.06 st | 0.06 | **1.0** | 0.06 | 0.13 | 0.06 |
| Glide (osc) | 1.93 s | 1.93 s | 1.93 s | 1.93 s | - | 1.93 s |
| Comb Glide | - (jumps while the saw glides) | - | 1.93 s | 1.93 s | - | 1.93 s |
| Vibrato | 0.14 st, 0.24 Hz +-84 % | same | **0.84 st**, 0.24 Hz +-84 % | 0.14 st, 0.24 Hz +-84 % | - | 0.14 st, 0.24 Hz +-84 % |
| Source (x Osc Amp) | SuperSaw (0.5) | SuperSaw (0.5) | **Dust** -9.7 oct (1.0) | SuperSaw (0.5) | **White** (0.5) | SuperSaw (0.5) |
| FM | on, 0.331, ratio 1 | same | on but inaudible (Dust ignores FM) | same | - | same |
| Pre filter | Classic LP, 85.56 (1146 Hz), Res 0.3 | same | Classic LP 97.39, Res 0.3 | Classic LP 85.56 | Classic LP 89.87, Res 0.04 | Classic LP **57.80** (231 Hz) |
| Comb | Classic, fb 0.686, sat 12 dB, mix 1 | same | Classic, fb **0.927** | Classic 0.686 | Classic 0.709, sat **25.5 dB** | Classic **0.892** |
| Post filter | - | - | - | - | **1.7 model (ReaktorMulti4) type 9 (BP4)**, 64.13, Res 0 | - |
| Shaper | Drive 0.42, Mix 0.23 | same | Drive **0**, Mix 0.23 (a level only: x 0.935) | 0.42 / 0.23 | **8.17** / 0.22 | **3.48** / 0.07 |
| Tremolo | 0.25, 5 Hz +-41 % | - | 0.25, 5 Hz +-41 % | - | - | **per voice: Depth <- LFO 4, Rate <- LFO 5 x 20 Hz** ("Modulate with", unipolar), Roundness 0.37 |
| Spread | linear across, width 1 | same | same | same | same | same |
| LFO 1 (Noise model, 0.12 Hz free, Gain 1.14, Noise Scale 5.87, Quantize/Modulo 16) | -> FM Amt, bipolar +-0.728 | same | (-> FM Amt, inaudible) | same | LFO1 Noise, 6.54 beats -> **Cutoff +-24 st** (0.1778 x 135) | -> FM Amt +-0.728 |
| LFO 2 (Noise, 0.148 Hz, Noise Scale 1.15) | -> Cutoff +-16.5 st (amount 0.1223 x 135, bipolar) | same | same | same | LFO2 Noise 15.17 beats -> **Post Cut +-40.9 st** (0.3029 x 135) | -> Cutoff **0..+48 st unipolar**, Pow -0.11 |
| LFO 3 (Classic, 54.54 beats) | -> Pan +-0.248 bipolar | same | same | same | - | Noise, 10.02 beats -> Pan +-0.248 |
| LFO 4 / 5 | - | - | - | - | - | LFO4 Noise 8.81 beats, Gain 1.24, Noise Scale 6.59, Pow -0.43 -> Trem Depth; LFO5 Noise 16 beats, Gain 1.29 -> Trem Rate |
| Effects | EQ +6.08 dB at 2793 Hz Q1; Reverb mix 0.26, decay 4.75, size 39, late 1 | same | EQ same; Reverb 0.26 / 4.53 / 39, lowpass 4701, hi damp 0.2 | same as Grisey | none | same as Grisey |

Beat-synced LFO rates depend on the patch tempo (the references use 120 BPM). Every LFO has Seed 0 (a fresh noise
field per load, in both nodes): two loads of the same preset already differ in detail.

### 1.3 How the app's other PolycombBox sounds compare (`census.py`)

54 PolycombBox sounds exist (6 SANTI_1, 3 `Presets/` that are PB conversions of the sandglassdust Reaktor states,
45 nodes saved inside patches; the library `snapshot_N.json` is the imported 1.7 bank, which Beta plays from the
ensemble itself). Usage counts: comb Classic 53, Classic LP pre filter 49, Noise LFOs 48, vibrato 44 (Vib Rate
Random 41), shaper 43, SuperSaw 42, FM 42 (LFO -> FM Amt 39), LFO -> Pan 39, EQ 43, Reverb 42, Trem "Modulate with"
26 (all Roundness 0.37), gated (not drone) 28, Pitch External 17, glide 17, White 12, comb glide 9, post filter on 9
(1.7 type 9 in 4), several sources mixed 4 (SuperSaw + White), Sub 3, comb damp 5, Dust 1. Never changed anywhere:
SS Detune (0.5), Spread / Spread Center, Key Track, FM Feedback, Pitch Shift, Expand Pitches, Extra Voices. So the
SANTI_1 additions also serve about 40 of the 54 sounds; amp curves (3 sounds), Vel Sens (5) and mixed sources (4)
are the next gaps for the gated ones.

---

## 2. Gap table

"Same" = Beta can play it exactly with settings it has. "Other law" = Beta has the stage, with a different
formula. "Missing" = nothing in Beta.

| Feature (presets) | Beta today | Verdict | What differs |
|---|---|---|---|
| Classic comb (all) | Comb Type "Loop 1.7" = `ReaktorComb.arLegacy` | **Same but one value**: the same C++ path (law linear, extra 0, dc 0 = PB's call; the longer legacy line only engages below 5.4 Hz). PB's output saturator runs at level 1 (+-1 out at +-2 in); Beta's Comb Post Sat On = level 2, Off = none | needs a third Comb Post Sat value (level 1). Beta's comb frequency is control rate (PB audio-rate lag): glides step per block, inaudible |
| Comb Sat Level, Feedback, Mix (all) | `combsat`, `combfb`, `combmix` (mix law Linear, LFO shares 0) | Same | - |
| Comb follows the voice before the osc glide, own glide (all) | comb pitch from its own set, same detune draw | Other law | Beta has no per-voice glide (see pitch) |
| Pre filter Classic LP (all) | PRE-CUT = ReaktorSVF4 (6 outputs) at the same place (before the comb) | **Missing law** | PB: LPF + BLowPass4 crossfade (2- to 4-pole Butterworth); Reaktor's SVF4 is another filter |
| Post filter 1.7 type 9 (MASS) | POST-CUT = ReaktorSVF4.arMix, same place (after the comb, before the saturator) | **Missing law** | PB's 1.7 model is `ReaktorMulti4` (a ladder); also needs a bypass ("off") for every preset without a post filter: Beta's POST-CUT is always in the path (even LP2 at 136 st is not transparent) |
| Cutoff units | `precut` (MIDI, 0..135), `preres`; `cut` = 20 + 100 x cut st (clipped 0..1) | Convertible | Post cutoff above 120 needs the clip widened for the Box law only; `preres` range ends at 0.98 (PB 1.0) |
| Shaper (5 of 6, 43 sounds) | fixed saturator x(1-\|x\|/8) after POST-CUT | **Missing**, and the saturator must go | at PB's levels (+-0.5..1) the saturator compresses 6-12 %: audible |
| SuperSaw (4 presets, 42 sounds) | 8 sources, no SuperSaw | **Missing** | - |
| White per voice (MASS) | source "Noise" = one sequence shared by all voices (the ensemble's) | Other law | PB: an independent noise per voice: four combs at one pitch fed the same noise add coherently (several dB louder, other texture) |
| Dust (CRUSTACIS) | Geiger / Impulse | Missing | different processes |
| FM (Grisey, both MOVING SAWS, TREMOLO) | sine at pitch + ratio (semitones), depth in Hz (`fmamp`, + LFO2 x `fmlfo2`), waves 1-4 | **Other law** | PB's depth is 8 x amount x the voice's own frequency (every voice its own Hz) and is modulated per voice; ratio converts exactly (12 log2 r); FM feedback unused by any sound |
| Tremolo (Grisey, CRUSTACIS, TREMOLO) | post tremolo: (1-d) + d (sin+1)/2, rate U(0,1) x Rate, through an 8.18 Hz one-pole, + LFO 1 share | **Other law** | PB: rate x (1 +- U x Random), Roundness (clip to square), no smoothing; TREMOLO needs Depth and Rate per voice |
| Pan (all) | random place per note (linear) or 1.7 stereo panner | **Other law** | PB: fixed linear spread, equal power, LFO per voice on pan, level / sqrt(n / ch) |
| Output high-pass | 8.18 Hz one-pole on the outputs | Other law | PB: LeakDC per voice (35 Hz): -1.1 dB at 65 Hz (Grisey's lowest voice, MASS) |
| Levels, Master, Osc Amp | `osclevel`, `level`, `outgain`, velocity, /voices | Convertible (constants) | - |
| Amp ADSR (drones: onset only; 28 gated sounds) | linear attack, decay / release as time constants (x7 segments, curve -7) | Other law | PB: Env.adsr, curves -4 (3 sounds change them) |
| Drone (all) | node has no Drone | **Missing (node)** | - |
| Shared LFOs, routes (all) | the same scModulation and ModLfoX | Same law | Beta always runs 24 modulation voices and voice V reads channel floor((V-1) x 24 / Voices): for 14 / 16 voices the per-voice LFO values are not PB's (noise field y = index x Noise Scale; phase spreads); exact only for Voices dividing 24, after scaling Noise Scale by Voices/24 and Quantize/Modulo |
| Targets Pre Cut, Cut, Pitch, Comb Mix, Comb Pitch | in Beta's matrix (Pre Cut 100 st, Cut 1 = 100 st) | Same (rescale amounts x 1.35) | - |
| Targets FM Amt, Pan (5 presets), Trem Depth / Rate (TREMOLO) | not targets | **Missing** | Beta's controls are one value for all voices: "Modulate with" on them could not be per voice |
| Pitch map: harmonic series, user scale, semitones, index scatter | the new pitch map (DESIGN.md): Harmonics (Start 1, Shift -24), Scale steps, Key map, Morph shape with scatter + seed | Same (by the design) | TREMOLO / MOVING SAWS checked by DESIGN 4.2; Grisey, CRUSTACIS, MASS should be added to `notes_test.py` |
| Played notes, extra voices play the last note (MOVING SAWS) | `\ext` per-voice notes (node fills them) | Same once the node has the "Last note" rule (DESIGN 1.5) | node only |
| Per-voice glide 1.93 s (5 presets), comb glide (3) | played-note glide only, time constant <= 0.2 s; Played notes not glided at all | **Missing** | - |
| Detune drawn once (all) | drawn again on every note (and clock ticks) | **Missing** | - |
| Vibrato law (5) | Tr-Poly: U(0,1) x Rate, 8.18 Hz smoothing | Other law | PB: Rate x (1 +- U x Random), unsmoothed, osc only |
| Effects (5) | Comp / EQ / Echo / Reverb with PB's keys and SynthDefs | Same | Beta has no Blur (no PB sound uses it) |

---

## 3. Proposed additions (options; defaults = today's samples)

### 3.1 Principles

1. **Every option defaults to today**: a new dropdown entry or control whose default reproduces the current graph's
   output for every existing preset; proven by `nulltest.py` (352 bank presets, seeded) and `pvmod_test.py`: 0
   difference, as every step so far.
2. **No CPU for presets that do not use it.** Measured (NRT, one core, 24 voices, 60 s;
   `bench/bench.scd` compiled with the bundled sclang, then `bench/bench.py`; both write into the scratchpad): the whole Beta synth today 7.7 %; in sclang, always running, a SuperSaw bank would add 2.1 %,
   the Classic LP 0.6 %, a ReaktorMulti4 per position 1.8 %, the sine shaper 0.3 %, per-voice WhiteNoise 0.15 %.
   `Select.ar` computes every branch, so sclang-only additions would cost every one of the 352 presets up to +6.6 %
   (almost doubling the synth). Hence the audio-rate parts go into UGens that do work only when selected
   (PolyCombOsc already computes only its selected wave), and everything else is control-rate arithmetic.
3. **Few control names.** Beta's working copy (pitch step 2 in progress) has about 185 names; the 2025 options still
   need room (STUDY2025 §8: Harmony `\pharm`, LFO 2025, filter core, LFO3 ...). This proposal adds 10 names (§3.4).
4. **One place per stage**: PB's stages sit where Beta's corresponding stage is (PB order osc -> filter -> comb ->
   post filter -> shaper -> amp/tremolo -> LeakDC -> spread is Beta's order osc -> PRE-CUT -> comb -> POST-CUT ->
   saturator -> post tremolo -> pan -> amp -> high-pass), so each option is a law switch at an existing stage.

### 3.2 The additions, in the voice chain's order

| # | Addition | Where | Exact DSP (from PB) | Names |
|---|---|---|---|---|
| A1 | **Sources: SuperSaw, White (own), Dust** as `oscwave` 9 / 10 / 11 | PolyCombOsc (UGen) | wave 9: 7 phasors with SC LFSaw's arithmetic (phase += 2 f_k / SR, wrap at 1 to -1, start phase U(0,2) from the server's RGen), f_k = f + f x k x poly11(detune) with PCOscSSaw's coefficients and k list, f = carrier + FM (the existing fmfreq / fmdepth inputs: FM reaches all seven, and the detune spread follows the modulated f as in PB), sum / 7, then SC HPF's 2nd-order Butterworth at the unmodulated carrier. Detune comes in on the existing 7th input ("regular" = (oscpw + 1) / 2: PB's SS Detune 0.5 = oscpw 0). wave 10: frand2 from the RGen per sample (WhiteNoise). wave 11: SC Dust2 at carrier x 2^(10 x oscpw) Hz then Decay2(0.0002, 0.004) x 3 (oscpw -0.97 = PB -9.7 oct); no FM, as PB. In the def: `oscErrOn` already excludes waves > 4 (PB converts pitch exactly) | 0 (oscwave grows; `oscpw` relabelled per wave in the window) |
| A2 | **FM index** (PB law, additive) | the FM depth fed to PolyCombOsc | depth Hz = fmamp + monoFm + fmlfo2 x u2 + 8 x of_i x clip(`fmindex` + mFM_i, 0, 2); ratio: `fmratio` = 12 log2(PB ratio). `fmindex` 0 = today | `fmindex` |
| A3 | **Box filter laws + Off** at both positions | new UGen `PolyCombBoxFilter.ar(in, freq, res, type)` | type -1: input passed (a copy; the UGen idles); 0..11 = PCFilter / PCFilterSlopes' types with SC's own coefficient code (LPF, HPF, BPF, BRF, BLowPass, BHiPass, BLowPass4, BHiPass4, the 4-one-pole BL4, XFade2's sine-table crossfade of type 0 / 1 by Res); 12..23 = ReaktorMulti4 types 0..11 (its existing code). In the def: `pretype` / `posttype` gain entries 6 "Off", 7..18 "Box ...", 19..30 "Box 1.7 ..."; the SVF4 gets `type.min(5)` (identical for 0..5), the Box UGen `type - 7` (-1 while an ensemble type is chosen). Box cutoff: pre = `precut` + `mPre` (MIDI); post = 20 + 100 x (cut + mCut) with the clip widened to -0.2 .. 1.15 under Box types only | 0 |
| A4 | **Comb output saturator level 1** | Loop 1.7 | `combpostsat` "Off:On:Classic": `Select.kr(combpostsat, [1e9, 2, 1])` as outLevel. With combtype 2, mixlaw 0, combextra 0, combdc 0: PCCombR exactly | 0 |
| A5 | **Sine shaper / no saturator** | the saturator after POST-CUT | `shaper` "Saturator:Sine shaper:Off": [x.clip(-4,4) x (1 - \|x\|/8), `XFade2.ar(x, sin(x x clip(drive + mDrive, 0, 30)), clip(shapermix,0,1) x 2 - 1)`, x] | `shaper`, `drive`, `shapermix` |
| A6 | **Box tremolo law** on the post tremolo | `tre` of the post tremolo | `tremlaw` 1: rate_i = (posttremrate + mTremRate_i) x (1 + U(-1,1)_i x `tremrand`), w = clip(SinOsc.kr(rate_i, U(0,2pi)) / clip(`tremround`, 0.01, 1), -1, 1), gain = 1 - ((w + 1)/2) x Lag(clip(posttrem + mTremDepth_i, 0, 1), 0.03); no 8.18 Hz one-pole; LFO 1 share still applies (0 in converted presets) | `tremlaw`, `tremrand`, `tremround` |
| A7 | **Box spread + output** | the pan and the final high-pass | `panlaw` 3 "Box spread": voice i (0..n-1) at p = 0.5 + (i/(n-1) - 0.5) x `stereo` + mPan_i (n = 1: 0.5); 2 outputs: gains sin((1 - q) pi/4), sin((1 + q) pi/4), q = clip(p,0,1) x 2 - 1 (Pan2's law, computed at control rate: no audio-rate cost); > 2 outputs: PanAz(width 2, ring) gains at control rate; x 1/sqrt(max(n / outputs, 1)) instead of / voices; the outputs through `LeakDC.ar(0.995)` instead of the 8.18 Hz one-pole (the per-voice LeakDC moved after the sum: linear, the pan gains move slowly) | 0 |
| A8 | **Per-voice targets FM, Pan, Trem Depth, Trem Rate** (+ reserve Drive, Comb Fb) | the modulation inputs | the node's target buses are one contiguous block (`targetBus` = block + t x 24), so all new targets read from one base: `mIn` on `\mbox` + k x 24 (k 0 FM, 1 Pan, 2 Trem Depth, 3 Trem Rate, 4 Drive, 5 Comb Fb); node: append to `Target` (saved matrices keep their indices), ranges 1, 1, 1, 20 Hz, 30, 2.2 | `mbox` |
| A9 | **`\modon` 3: voice V reads channel V - 1** | the modulation inputs | `modCh` = V - 1 when modon > 2.5; node: for converted PB sounds the modulation runs with `h.voices` = Voices (as PB), so phase spreads, Quantize / Modulo and the noise field (y = index x Noise Scale) give every voice exactly PB's LFO value | 0 |
| A10 | **Pitch motion laws** (pitch design step 5) | the pitch block | per set: glide = `Lag.kr(static pitch_i, max(t, 0.02))` (60 dB time) applied to law + detune + played note + transpose, before vibrato, LFO 2, DELTA and modulation (osc set = Glide, comb set = Comb Glide, each on its own: the comb does not follow the oscillator's glide, as PB); detune drawn once (latched on the first block only); vibrato law 1: rate x (1 + U(-1,1) x random), no one-pole; comb's own extra detune (PB Comb Detune: a second U(-1,1) per voice, once) | `pmot` (8 values: per set glide, vibrato law, vibrato random, osc: detune once / comb: own detune) |
| A11 | **Amp envelope shape** (gated PB sounds; not needed by SANTI_1) | `adsr` of the amp | `Env([0,1,s,0], [a x ka, d x kd, r x kr], [ca, cd, cr], 2)`, `\ampshape` default [1, 7, 7, 0, -7, -7] = today's (EnvGen turns a curve of 0 into its linear segment; the null test must confirm); PB: [1, 1, 1, -4, -4, -4] or its curves | `ampshape` |
| N1 | **Drone** | node | gate held at 1 on the synth and ModGate24 (`drone` 1), velocity 127; PB's `scDroneMode` migration (Env Mode 2) in the converter | 0 |
| N2 | **Played notes: extra voices "Last note"** | node | `\ext[16 + i]` = the i-th held note, the last one for i beyond the notes (PB's Pitch vector expansion) | 0 (DESIGN 1.5) |

What the converted presets set to neutral in Beta (all existing settings): `osckey` 0, `osclfo1` 0, `oscshape`
Direct, `ringamt` 0, `premod1/2` 0, `pretrem` 0, `combmixlfo1` 0, `combmixmod` 0, `combkey` 0 (Damp2), `postmod1/2`
0, `postenv` 0, `postrnd` Off, `presatlfo1` 0, `posttremlfo1` 0, `fmamp` / `fmlfo2` 0, mono LFO amounts 0 (`mono2amt`
defaults to 0.7 -> Post Cut), built-in LFO routes 0, `viba` / `detune` 0, `combvib` 0, `sublevel` 0, DELTA 0,
`ampcurve` 1.

### 3.3 Order of the stages after the additions (per voice)

```
PolyCombOsc (waves 0-8 as today | 9 SuperSaw | 10 White | 11 Dust; FM depth + 8 x f x index)
  x osclevel (x LFO1 share x key scaling: neutral for PB)
  -> RingMod (1.7; off)
  -> PRE-CUT: SVF4 (types 0-5) | Off | Box Classic / Box 1.7 (PolyCombBoxFilter)
  -> pre tremolo (off) -> comb (Comb2 | Color | Loop 1.7: post sat Off / On / Classic) -> Damp2 (off)
  -> POST-CUT: SVF4 | Off | Box filters
  -> LFO1 pre-sat share (off) -> Saturator | Sine shaper | Off
  -> post tremolo (ensemble law | Box law, per-voice depth and rate)
  -> pan: outputs / 1.7 stereo / Box spread (per-voice Pan)      -> + SubOSC -> Amp env -> outgain
  -> 8.18 Hz high-pass | LeakDC (Box spread)
```

### 3.4 Control names and packing

Today (working copy, pitch step 2): about 185 names (counted from the .scd: `f.(\x`, `OceanodeParameter*.kr(\x`,
`\x.kr(`, `mIn`). The pitch design's names: `pgeo`, `pset`, `pseq`, `ptab`, `ext` (in place), `pclk`, `pharm` (planned).

| Name | Kind | Collides with nothing in | Note |
|---|---|---|---|
| `fmindex` | float 0..2 | the .scd, PB keys, pitch arrays | modulation target base (A8 k 0) |
| `shaper` | dropdown Saturator / Sine shaper / Off | " | |
| `drive`, `shapermix` | float 0..30, 0..1 | " | `drive` is A8's Drive target base; STUDY2025 §8 item 10 (Sine Shaper after the comb) can reuse the stage |
| `tremlaw`, `tremrand`, `tremround` | dropdown, float, float | " | could be packed as `\tremshape` [law, rand, round] (-2 names) |
| `mbox` | bus base | " | new targets k x 24 from it |
| `pmot` | array 8 | the pitch arrays (of `\pset`'s five spare slots per set, 27-31, DESIGN §2.2 reserves two for Post Q and the 2025 harmonic offset; this needs four per set, so a separate array) | owned by the pitch block |
| `ampshape` | array 6 | " | later (gated sounds) |

Total **10** (8 if the tremolo trio is packed). Optional, frees 9: read `\mcut ... \mamp` as `\mpitch` + t x 24
(the node already sends one contiguous block; same samples), leaving one name for all targets.

The node: `gen_controls.py` picks the new controls up as usual; the window shows each Box control only when its law
is selected (as `pitchKeyUsed` hides unused pitch keys); an "Engine: PolyComb 10 / PolycombBox" chip in the node can
set all the stage laws at once (like the pitch design's Law chip), the per-stage switches staying the truth in the
SynthDef and the snapshot.

---

## 4. Converter: PolycombBox preset -> polycombBetaBox

A function `pb_to_beta(snapshot)` (Python twin + C++ in the node for loading a PB snapshot or patch node), reading the
snapshot through PB's own recall first (`pcmigration::controls`, Drone migration, control steps: the helper
`preset_null_helper.cpp` already does this).

| PB | Beta |
|---|---|
| Voices | `voices` (PB max 32: above 24 not possible) |
| Drone / Env Mode 2 | node Drone on; `velocity` 127 |
| Gated: velocity x Vel Sens law | node computes `velocity` = 127 x (gate level (1-vs) + velocity x vs) per note |
| Amp A/D/S/R + curves | `attack` / `decay` / `sustain` / `release` + `ampshape` [1,1,1,cA,cD,cR] (A11) |
| Master | `level` (`ampcurve` 1) |
| SuperSaw / White / Dust (one source) | `oscwave` 9 / 10 / 11; `osclevel` = level x Osc Amp; `oscpw` = 2 x SS Detune - 1 / Dust Density / 10; `oscshape` Direct |
| several sources mixed (4 sounds) | not possible (one source): open question |
| FM On, Amount, Ratio | `fmindex` = Amount (0 when FM off), `fmratio` = 12 log2(Ratio) |
| Filter On / Model / Type / Cutoff / Resonance | `pretype` = 7 + type (Classic) or 19 + type (1.7), 6 when off; `precut`, `preres` |
| Post Filter ... | `posttype` likewise (6 when off); `cut` = (Post Cutoff - 20) / 100; `postres` |
| Comb On / Feedback / Sat Level / Mix | `combtype` 2, `combpostsat` 2 (Classic), `mixlaw` 0, `combextra` 0, `combdc` 0, `combfb`, `combsat`, `combmix`; Comb off: `combmix` 0 (the dry path through the Classic output saturator at level 1 is then still there: add "comb off" = `combpostsat` 0 with mix 0, which passes x unchanged) |
| Comb Glide, Comb Detune | `pmot` comb glide / own detune |
| Shaper On / Drive / Mix | `shaper` 1, `drive`, `shapermix`; Shaper off: `shaper` 2 (no saturation at all) |
| Trem Depth / Rate / Random / Roundness | `tremlaw` 1, `posttrem`, `posttremrate`, `tremrand`, `tremround`, `posttremlfo1` 0, `pretrem` 0 |
| Placement Spread, Spread | `panlaw` 3, `stereo` = Spread (Center and the other placements: never used) |
| Pitch map / External / Transpose / Detune / Vib / Glide | the pitch map (DESIGN §1.7 converter; PB's map is the design's origin); Pitch External -> Played notes on both maps, extra voices "Last note"; Detune -> both sets' detune (same draw) + `pmot` detune once; Vib -> osc vibrato + `pmot` law 1, random; comb vibrato 0; Glide -> `pmot` osc glide |
| LFO 1..8, Envelopes, Exts, Delta controls | copied verbatim (same scModulation), `\modon` 3 (A9); without A9: Noise Scale x Voices / 24, Quantize / Modulo -> 24, Phase + 0.5 / Voices - 0.5 / 24, exact only for Voices dividing 24 |
| matrix cells (after PB's legacy-range rescale) | Pitch -> Pitch (x 1), Cutoff -> Pre Cut (x 1.35), Post Cut -> Cut (x 1.35), Comb Pitch, Comb Mix (x 1), FM Amt -> FM, Pan -> Pan, Drive -> Drive, Comb Fb -> Comb Fb (A8); bipolar flags copied; Reso, FM Ratio, Ring Mix, PW, Amp: no target yet (none in SANTI_1) |
| "Modulate with" on Trem Depth / Trem Rate (26 sounds) | matrix cells source -> Trem Depth (amount x 1) / Trem Rate (amount: the range is 20 Hz on both sides), unipolar; other keys: Beta's own "Modulate with" (one value for all voices) or not possible |
| Comp / EQ / Echo / Reverb keys | copied (the same keys and SynthDefs in Beta); Blur: none in use |
| level calibration | none needed: Master -> level, the spread compensation is in `panlaw` 3; Beta's `outgain` 0 |

What cannot be exact, and how it is compared:

* **Random draws inside the synths** (PB: Rand in each part's SynthDef; Beta: Rand / RGen in one synth, another order
  of draws): detune per voice, vibrato and tremolo rates and phases, SuperSaw start phases, Dust timing, White noise,
  CRUSTACIS's index scatter (Seed 0: fresh per load in PB too). Same distributions, different values: compare
  statistics over several seeds (§5).
* **LFO values**: exact with A9 and fixed LFO seeds on both sides (same ModLfoX, same seed function); Seed 0 draws a
  fresh field per load in both nodes, so a preset never repeats even on PB.
* **"Modulate with" on the tremolo**: PB writes it from C++ at the frame rate (steps); Beta reads the bus at control
  rate (smoother). Statistically equal.
* Control vs audio rate: comb pitch glide (PB `Lag.ar`), amp envelope (PB `EnvGen.ar`), Pan2's interpolated gains
  vs control-rate gains: sub-block detail, below the measures' resolution.

---

## 5. Verification

### 5.1 Already done: PolycombBox references (`ref_render.py`, `reference/*.json`)

Score: `preset_null_test.score()` (the node's groups, buses, creation arguments, the map helper), 45 s, 120 BPM, 2
channels, Master 0.8, server seeded (1234, 5678, 9012), with and without effects. Added to that harness: Pitch 60
then 55 at 25 s (maps recomputed and sent to PCPitch; MOVING SAWS: Pitch vector [48 55 60 63] then [46 53 58 62]),
and TREMOLO's "Modulate with" as ModRoute -> bus -> `/n_mapn` on PCAmp (checked: with it the level is 1.5 dB lower
and the envelope moves at 3 Hz, as a tremolo should). No scsynth problems. Dry, 3-24 s, seed 1234:

| Preset | Level dB (3 seeds) | Env std dB | AM peak / depth | Centroid st (mean +- std) | L-R std dB | Strongest pitches (MIDI) |
|---|---|---|---|---|---|---|
| Grisey | -14.88 +- 0.07 | 1.22 | 1.0 Hz / 0.15 | 76.9 +- 2.9 | 1.39 | 48, 60, 67, 79, 36, 72, 55, 69.7 |
| MOVING SAWS | -12.64 +- 0.02 | 1.39 | 2.7 Hz / 0.17 | 72.4 +- 4.0 | 1.65 | 55, 63, 60, 48, 67, 75, 72, 82 |
| CRUSTACIS | -34.33 +- 0.50 | 24.9 (silent gaps) | 1.35 Hz / 1.51 | 72.2 +- 3.3 | 20.6 | 73.5, 65.2, 70.7, 22.8, 60.1 ... (random index) |
| MOVING SAWS2 | -13.59 +- 0.02 | 1.46 | 1.7 Hz / 0.18 | 76.1 +- 3.7 | 1.61 | 64, 60, 72, 67, 79, 84, 76, 65 |
| MASS | -16.48 +- 0.02 | 1.64 | 2.7 Hz / 0.20 | 68.0 +- 7.6 | 2.24 | 48.25, 55.2, 64.1, 60.3, 36.35, 72.3 |
| TREMOLO | -12.29 +- 0.04 | 1.21 | 3.0 Hz / 0.16 | 82.0 +- 3.2 | 1.53 | 60, 64, 67, 76, 77, 79, 72, 84 |

With effects: +1.9 .. +2.4 dB (EQ + reverb), MASS unchanged (no effects). The seed spread is small because the LFO
fields are fixed by the harness (Seed 0 -> a fixed value); only in-synth draws vary. The JSON holds every measure,
every segment, both variants and the score's notes.

### 5.2 To do after the additions

1. **Null tests per SynthDef step** (`nulltest.py` + `seed.scd`, all bank presets; `pvmod_test.py`): 0 difference.
   For the UGen additions: the existing waves / UGens rendered with the old and the new OceanodeAnalog: 0 difference.
2. **Stage equivalence with deterministic input** (no randomness, so sample-close): a small test def per stage fed
   the same buffer (noise / saw recorded once): PolyCombBoxFilter type t vs PCFilter / PCFilterSlopes / PCFilterR
   (target: difference below -100 dB re signal; filters use SC's own coefficient code, so float noise only);
   Loop 1.7 + Classic sat vs PCCombR (same UGen: 0); the sine shaper vs PCShaper (0: same UGens); SuperSaw with its
   seven phases forced to 0 (a test input) vs PCOscSSaw with `Rand` replaced by 0 in a test build: sample-close;
   FM: depth law against PCFm + PCOscSaw with FM.
3. **Pitch laws**: `notes_test.py` (DESIGN 5.1) extended to the six SANTI_1 presets (static notes), and the probe build
   (`~pitchProbe`) for the motion: glide (time to 60 dB = Glide within one block), detune unchanged across two notes,
   vibrato rate distribution (rate x (1 +- r)), comb not following the oscillator glide.
4. **Whole presets** (`beta_render.py`, to write: the converter -> Beta score with the Box FX, the same scenario,
   `analyze.metrics`, 5 seeds; LFO seeds fixed to the same values on both sides; `\modon` 3) against
   `reference/*.json`:
   * level within 1 dB; octave bands within 1.5 dB where above -50 dB;
   * strongest 8 pitches equal within 0.1 st for the deterministic-pitch presets (all but CRUSTACIS); chroma
     correlation > 0.95;
   * envelope std within 0.5 dB; AM band fractions within 0.05, AM peak within 0.3 Hz; centroid mean within 0.5 st,
     std within 25 %; L-R std within 25 %, correlation within 0.1;
   * with A9 and fixed seeds the LFO-driven movement is the same signal on both sides: the centroid series of
     Grisey / MOVING SAWS / TREMOLO (LFO 2 -> cutoff) should correlate > 0.8 frame by frame, a strong check that the
     filters and targets are wired with the right units;
   * CRUSTACIS (random index, sparse dust): statistics only, over 10 seeds; MASS: pitches and band shape.
5. **In the app**: load SANTI_1 converted into a Beta bank, A/B against PB by ear (the user's call), CPU meter
   (expected: existing presets unchanged within 0.1 %; SuperSaw presets +2 % of a core).

---

## 6. Effort, risk, order

| Step | Content | Effort | Risk | Unlocks |
|---|---|---|---|---|
| 1 | N1 Drone (node) + A9 `\modon` 3 (def + node) | S | low (node only; one Select in the def, nulls) | all six; exact LFOs for every later comparison |
| 2 | A4 Classic comb sat + "Off" entries of `pretype` / `posttype` (sclang Select, before the UGen exists) + A5 shaper | S | low | the comb / shaper path of all six, checkable against PCCombR / PCShaper alone |
| 3 | A8 target block (`\mbox`, node `Target` append, matrix columns) + A2 FM index + A7 Box spread / LeakDC | S-M | low-medium (the node's matrix GUI and saved indices) | FM, pan motion |
| 4 | A6 Box tremolo law + Trem targets | S | low | Grisey, CRUSTACIS, TREMOLO |
| 5 | OceanodeAnalog: A1 PolyCombOsc waves 9-11 + A3 PolyCombBoxFilter (one rebuild, one install: app `Extensions/OceanodeAnalog` and `~/Library/.../Extensions`), then the `pretype` / `posttype` Box entries | M | medium (UGen C++ ported from SC's LFSaw / HPF / B-filters / Dust2 / Decay2; install and restart; nothing existing changes) | SuperSaw (4 presets, 42 sounds), White (MASS), Dust (CRUSTACIS), Classic LP (all), 1.7 post (MASS) |
| 6 | A10 pitch motion laws (`\pmot`) + N2 Last note — inside the pitch design's step 5 (the agent owning the pitch block) | S-M | low | glides of five presets, detune once, vibrato law, MOVING SAWS |
| 7 | Converter (`pb_to_beta`) + `beta_render.py` + §5.2 checks; SANTI_1 as a Beta bank | M | low | the bank |
| 8 | A11 amp shape, comb damp / own detune, mixed sources (if wanted) | S each | low | the 28 gated PB patch sounds |

MOVING SAWS needs steps 1-3, 5 (SuperSaw, Classic LP), 6, 7. TREMOLO needs 1-7. Step 5 can start in parallel with
steps 2-4 (different files); step 6 belongs to the pitch work. A sclang-only fallback for step 5 exists (SuperSaw +
Classic LP as always-running branches) at +2.7 % CPU for every preset; not recommended.

## 7. Open questions for the user

1. **UGen additions**: PolyCombOsc waves 9-11 and a new filter UGen in OceanodeAnalog (so the 352 presets keep their
   CPU), or sclang-only (simpler, +2.7 % of a core on every Beta instance)?
2. **Engine chip**: one "Engine: PolyComb 10 / PolycombBox" chip that sets the stage laws together (window), with the
   per-stage switches still saved, or only per-stage switches?
3. **Mixed sources** (4 patch sounds play SuperSaw + White together): worth a second source slot, or accept the
   loudest source only?
4. **Voices above 24**: PB allows 32; none of the 54 sounds uses more than 24 (SANTI_1 max 16): fine to cap?
5. **Exactness standard for PB presets**: statistics within the tolerances of §5.2 (random draws can never match), and
   frame-correlated LFO movement with fixed seeds: agreed?
6. **Drone**: the node's Drone switch also for ordinary Beta presets (the ensemble had none), or only shown for
   converted PB sounds?

---

## Decisions (the user, 2026-12-25: "Go with Recommended settings")
1. New audio parts (SuperSaw, per-voice White, Dust, PolycombBox's filter types) go into the OceanodeAnalog UGen plugin, near-free when idle.
2. One "Engine: PolyComb / PolycombBox" chip that sets all stage laws together, with the per-stage switches inside it.
3. A single source slot for now (no second source).
4. 24 voices maximum.
5. For random-LFO PolycombBox presets, "matching" = the report's §5.2 statistical tolerances (frame correlation where seeds allow).
6. Drone is offered for every polycombBetaBox preset.

---

## 8. Implemented (2026-12-25): steps 1 to 7

Installed in the app step by step, each after its proofs (backups `Supercollider/_backups/PolycombBetaBox-santi1-<n>/`,
`OceanodeAnalog-santi1-5`, `-santi1-7`). Not run in the app (the node needs a rebuild).

| Step | What | Where |
|---|---|---|
| 1 | `\modon 3` (voice V reads channel V - 1); node: **Drone** (gate held open on the synth and ModGate24), **Mod Voices** "One per voice" (the modulation runs Voices voices, rebuilt when that changes) | .scd modCh; scPolycombBetaBox.h |
| 2 | `combpostsat` "Classic" (+-1 out at +-2 in); Pre / Post Type "Off"; `shaper` Saturator / Sine shaper / Off, `drive`, `shapermix` | .scd |
| 3 | `\mbox` (default -1: reads nothing) = targets **FM, Pan, Trem Depth, Trem Rate** (node Target appended); `fmindex` (+ 8 x index x Hz); `panlaw` 3 "Box spread" (fixed places, Pan2 / PanAz gains at control rate, 1 / sqrt(max(n / outputs, 1)), LeakDC 0.995 as x - OnePole(x, 0.995) over 0.995) | .scd, node |
| 4 | `tremlaw` / `tremrand` / `tremround` (PolycombBox's tremolo from the same two draws per voice the ensemble's law uses: no draw order changed) | .scd |
| 5 | OceanodeAnalog: PolyCombOsc waves 9 SuperSaw / 10 White / 11 Dust (start phases drawn lazily), **PolyCombBoxFilter** (types -1 copy, 0..11 Classic, 12..23 1.7: bit-identical to PCFilter / PCFilterSlopes / PCFilterR), ReaktorSVF4 idles at type -1; Pre / Post Type entries "Box ..." (7..18) and "Box 1.7 ..." (19..30) | ugens/OceanodeAnalog, .scd |
| 6 | `\pmot`: per-voice glide of each set (Lag, 60 dB, >= 0.02 s, added as lagged - unlagged so 0 is exact), detune drawn once (also replaces the 1.7 laws' draw sequence), vibrato law 1 (same draws); map fields `Osc/Comb_Map_Voice_Glide`, `Osc/Comb_Map_Vib_Random`, `Pitch_Vibrato_Law`, `Pitch_Detune_Once`, `Pitch_Extra_Voices` (Repeat / Last note / Octave up, node's \ext) | .scd, scPolycombBetaPitch.h, node |
| 7 | CPU pass (shared terms hoisted out of the 24-voice loops, Drive / Comb Fb targets dropped, **PolyCombShaper** UGen so the sine shaper idles); converter `pb_to_beta.py` -> `banks/Santi.json`; `beta_render.py` | all |

GUI: **Engine** chip and **Drone** in the header (the chip sets Osc Wave, Pre / Post Type, Comb Type, Comb Post
Saturator, Mix Law, Shaper, Trem Law, Pan Law, Vibrato Law, Detune Once, Mod Voices together; each stays editable in its
popover); Sound tab shows Shaper / Drive / Shaper Mix, Trem Law / Random / Roundness, FM Index only when the engine or
their stage uses them; Pitch tab: Extra voices under Incoming pitches, a "Voice glide" Motion card.

Proofs (final, the original pre-step-1 build and plugin against the final ones, every slot of the installed banks
2018 / Classic / Factory / Selected, 359 presets, seeded): default, as the node with an empty matrix, and with clock
ticks + a second note: **0 difference**. pvmod_test: one value for all voices old vs new 0, per-voice pitch / level /
cut as designed. Existing OceanodeAnalog UGens (94 cases) old plugin vs new: 0. PolyCombShaper vs XFade2(x, sin(x d)): 0
(static drive), -118 dB while the drive moves.

CPU per instance (NRT, 2 outputs, one synth; existing preset Selected/0, 8 instances per render): original 8.80 %,
final 9.24 % of a core (+0.44: the per-voice control-rate parts of the new laws; the new audio parts idle). Converted
SANTI_1 presets, single instance: Grisey 8.7, MOVING SAWS 8.7, CRUSTACIS 7.5, MOVING SAWS2 8.7, MASS 9.3, TREMOLO 8.7 %
(PolycombBox ran these as 10-20 small synths).

The six presets on polycombBetaBox against PolycombBox (`beta_render.py`, dry, 3 seeds, 3-24 s; compare.json):

| Preset | Level diff dB | Worst band dB | Pitches | Chroma corr | Env std diff | AM worst | Centroid mean / std | Frame corr centroid (PB vs PB) |
|---|---|---|---|---|---|---|---|---|
| Grisey | -0.02 | 0.5 | equal (36 48 55 60 67 69.7 72 79) | 0.998 | +0.03 | 0.024 | +0.31 st / -2 % | 0.52 (0.57) |
| MOVING SAWS | +0.10 | 0.3 | equal | 1.000 | +0.03 | 0.048 | +0.08 / +7 % | 0.63 (0.73) |
| CRUSTACIS | +0.06 | 1.0 | random index (statistics) | (0.31) | -0.10 | 0.030 | -0.14 / -8 % | (random) |
| MOVING SAWS2 | -0.07 | 0.2 | equal | 0.999 | +0.12 | 0.074 | +0.13 / +8 % | 0.75 (0.76) |
| MASS | -0.02 | 0.3 | equal (36.35 48.2 55.2 60.2 ...) | 0.999 | 0.00 | 0.043 | +0.18 / -1 % | 0.97 (0.96) |
| TREMOLO | -0.01 | 0.2 | equal | 1.000 | 0.00 | 0.048 | +0.05 / -2 % | 0.73 (0.80) |

All within §5.2's tolerances except MOVING SAWS2's AM fractions (0.074 against 0.05: the 0.5-8 Hz split of beating
between voices of random detune) and the centroid frame correlation, which is below 0.8 wherever PolycombBox's own
renders with two seeds are too (in-synth draws: SuperSaw phases, detune, vibrato and tremolo rates): beta reaches that
ceiling (MASS, no such draws: 0.97). CRUSTACIS: Index Random as "each voice a random step over the range" (PolycombBox's
scatter is drawn by its node; Beta draws again when the pitch changes).

Left out: comb's own extra detune (Comb Detune), Comb Damp, mixed sources (until 2026-12-26: Source 2, below), amp curves and Vel Sens of gated
sounds (step 8); PolycombBox map geometry beyond Interval / Cycle Shift / Table / Harmonic base (the converter notes it).

### Mixed sources: Source 2 (2026-12-26)

PolycombBox adds its oscillators (each x its level, then x Osc Amp). None of SANTI_1 mixes sources; the four PolycombBox
sounds that do are nodes saved in patches (DEBUG 17, 27, 76, GENERATIVE_MUSIC 194: SuperSaw 0.48 + White 0.99).
polycombBetaBox has a second source per voice (\osc2on, \osc2wave, \osc2mix, \osc2pitch; PolyCombOsc.arMix passes the first source and idles while
off, so presets are bit-identical and pay nothing). `pb_to_beta.py` writes two sources as Osc Wave = the louder,
Source 2 = the other, Source Mix = l2 / (l1 + l2), Osc Level = (l1 + l2) x Osc Amp (exact: Beta mixes linearly; PW is
shared, from the source that reads it). The converter also writes the node's current formats now (version-1 map ->
mapbanks.migrate_slot, built-in LFO keys -> lfobanks.migrate): its SANTI_1 output equals the installed Santi bank key
for key.

Renders (DEBUG 17 and GENERATIVE_MUSIC 194, dry, 3 seeds, 3-24 s, against PolycombBox's render of the same sound):
before (the louder source only: White) level -7.75 / -6.71 dB, worst band 9.5 / 8.3 dB, AM worst 0.37 / 0.34, centroid
std +71 / +66 %; with Source 2 level +0.20 / +0.49 dB, worst band 0.5 / 0.7 dB, chroma 1.000, env std +0.05 / -0.18,
AM worst 0.051 / 0.019, centroid +0.13 / +0.17 st, std -1 / 0 %. Source 2's frequency, FM frequency and depth are the
first source's x its pitch ratio (Reaktor's pitch-to-frequency error is the first source's). CPU off: +0.0..0.15 % of a
core (four control-rate products per voice); on: +0.2..0.9 % (White), +0.9..2.1 % (SuperSaw) with 11..24 voices.
(Both sides read the LFO port's Modulation build:
the app's ModLfoX builds of 2026-12-26 need a UGen, OceanodeGraph, that is not installed.)

---

## 9. Every PolycombBox sound (2026-12-26): census, the last features, the match

The census now counts **58** PolycombBox sounds (6 SANTI_1, 3 `Presets/`, 49 nodes saved in patches; none in `Macros/`).
Read-only: `census.py`, `dump_presets.py`, PolycombBox's source (scPolyComb.cpp, its SynthDefs). What they use that
polycombBetaBox could not play before this step, and what was added (every addition at the ensemble's behaviour by default):

| PolycombBox (sounds) | polycombBetaBox now | Where it runs |
|---|---|---|
| Amp Env.adsr, curves -4 or changed (all 58; 4 change curves) | **Amp Law** "PolycombBox" + **Amp Attack / Decay / Release Curve** (`amplaw`, `ampca/cd/cr`): Env([0,1,S,0], [A, D, R], [cA, cD, cR], 2). Law 0 is the same EnvGen with curve 0 / -7 and times x 7 (EnvGen plays a curve of 0 as its straight line: the old samples) | Shared synth / single synth |
| the gate's level sets the note's level (31 gated sounds; Vel Sens has no audible effect in PolycombBox: its velocity is the level x 1) | **Gate Level** (`gatelevel`): the node sends the level as `\gate`, the envelope x the level held (Gate.kr, as ModGate's) | Shared synth + node |
| each voice its own gate and envelope (gated + Incoming pitches: chords from the timeline) | **Voice Gates** (`voicegates`): the node sends `\vgate` (each voice's lane of Gate) and lays Pitch out lane by lane (PolycombBox's expansion for "Octave up"); **PolycombBetaVoiceEnv**, made only while on, writes each voice's envelope over the shared synth's 1s (the voices pay one bus read) | parts + node (the generic synth has one gate) |
| Comb Damp (4) | **Comb Damp** (`combdamp`): ReaktorComb.arLegacy's loop low-pass (the plugin always had the input; the class passed 0) | voice |
| Comb Detune (5) | **Comb Own Detune** (`combowndet`): a second -1..1 draw per voice, once: the pre tremolo's rate draw, made anyway (no draw added: the random sequence of every preset unchanged) | voice |
| Sub (2) | **Sub Law** "PolycombBox" + Sub Transpose, Attack, Decay, Sustain, Env Release, three curves, Sub Vel Sens: the SubOSC's sine at the played note + transpose (0.02 s lag), its Env.adsr, Sub Level x Level x vel, placed as the voices (each voice adds its places at `\sbus + 1000`), after Amp and the high-pass (PolycombBox adds it after LeakDC). The 1.7 follower is zeroed while on | Shared + Out (+1 Out.kr per voice) |
| Follow Input (18 FUTURE_GARAGE sounds) | map field **Osc/Comb_Map_Follow_Input**: the node takes the held notes (PolycombBox's heldNotes), gives the following set a User table of their pitch classes from the lowest and sends the lowest as the played note (PolycombBox's root + followRoot come to exactly that), the table and note in one bundle | node (scPolycombBetaPitch.h applyFollow) |
| map geometry: Span, Scramble, the resonators' own map (2), First, Tones, Cycle Shift on harmonics (none left) | converter: **Custom offsets** from PolycombBox's own map code (preset_null_test's helper), Scale steps over Chromatic | converter only |
| Comb Pitch with played pitches (2: -38.91), comb never below 20 Hz | converter: the resonators' tuning; their Lowest note 20 Hz (PCCombR clips at 20 Hz) | converter |
| Saw without FM (3) | converter: PolycombBox's Saw.ar is half a +-1 ramp (renders: 6.0 dB): wave 0 at half level | converter |

Inaudible in PolycombBox itself (left out): Comb Tone (PCCombR ignores it), Filter_Env / Spread_Mode / Mod_* (DEBUG 15's old
keys, not migrated by the node), FM Ratio Snap (GUI only), Delta Mix B (no Delta route). Never used by any of the 58: FM
feedback, Key Track, Ring Mod, Blur, Placement / Spread Center, Pink, Sub vibrato, Comb Mode "fixed" with played pitches,
more than 24 voices.

CPU gain on the way: **PolyCombEnd** (OceanodeAnalog), the end stage as one unit computing only the chosen of Saturator /
sine shaper / nothing (before: the saturator's five audio operations, PolyCombShaper and a Select ran whatever Shaper was);
the dead Clip of the old resonator frequency removed. Both sample for sample.

Proofs (scratch `pbcompat/`): (a) all 522 presets (6 banks + the 128 library snapshots), parts and single synth, draws off
and on, new build + new plugin vs the installed: 2088 renders bit-identical; the pitch model (notes_cmp, 9396 note records,
4698 array lines): 0 bits differ; OceanodeAnalog's 94 UGen cases old vs new plugin: 0. (b)/(c) `r58.py` renders every
sound on PolycombBox and converted (parts, the node's synths, 2 seeds, 30 s; drones: a note change; gated: notes with
levels 1 / 0.55 / 0.8, chords with staggered lanes), `cmp58.py` / `featcmp.py`:

| # | Sound | | Uses (beyond the SANTI_1 set) | Level dB | Worst band dB | Chroma (PB-PB) | Env corr (PB-PB) | Converts |
|---|---|---|---|---|---|---|---|---|
| 0 | SANTI_1/Grisey | D | - | +0.08 | 1.1 | 0.994 (0.993) | 0.87 (0.91) | exact settings; statistics (random draws) |
| 1 | SANTI_1/MOVING SAWS | D | - | +0.13 | 0.6 | 0.994 (0.995) | 0.85 (0.86) | exact settings; statistics (random draws) |
| 2 | SANTI_1/CRUSTACIS | D | index random | -1.14 | 4.4 | 0.150 (-0.046) | 0.12 (-0.00) | statistics (index scatter drawn per note) |
| 3 | SANTI_1/MOVING SAWS2 | D | - | -0.10 | 0.4 | 0.982 (0.983) | 0.86 (0.86) | exact settings; statistics (random draws) |
| 4 | SANTI_1/MASS | D | - | -0.02 | 0.3 | 0.993 (0.994) | 0.93 (0.94) | exact settings; statistics (random draws) |
| 5 | SANTI_1/TREMOLO | D | - | +0.06 | 0.2 | 0.995 (0.999) | 0.92 (0.92) | exact settings; statistics (random draws) |
| 6 | Presets/sandglassdust MASS | D | comb damp, sub, comb pitch offset | +0.11 | 2.2 | 0.915 (0.962) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 7 | Presets/sandglassdust PolyComb A | D | comb damp, map geometry (span, scramble, comb map), Saw (no FM) | +0.05 | 1.0 | 0.998 (0.999) | 0.95 (0.97) | exact settings; statistics (random draws) |
| 8 | Presets/sandglassdust PolyComb B | D | comb damp, map geometry (span, scramble, comb map), Saw (no FM) | -0.09 | 0.6 | 1.000 (1.000) | 0.99 (1.00) | exact settings; statistics (random draws) |
| 9 | DEBUG/15--polycomb #1 | G | gated (amp law, gate level, voice gates), Saw (no FM) | +0.69 | 1.5 | 0.989 (1.000) | 1.00 (1.00) | exact settings; statistics (random draws); old keys of DEBUG/15 inaudible in PB too |
| 10 | DEBUG/16--allnewstuff #1 | G | gated (amp law, gate level, voice gates), comb detune | +0.01 | 0.6 | 0.979 (0.981) | 1.00 (1.00) | exact settings; statistics (random draws); Comb Tone inaudible in PB (PCCombR) |
| 11 | DEBUG/17--polycombtests #1 | D | - | -0.06 | 0.4 | 0.995 (0.985) | 0.79 (0.82) | exact settings; statistics (random draws) |
| 12 | DEBUG/17--polycombtests #2 | G | gated (amp law, gate level, voice gates), comb detune, two sources | -0.14 | 0.6 | 0.993 (0.985) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 13 | DEBUG/21--stmpipe #1 | D | - | +0.04 | 0.4 | 0.985 (0.974) | 0.94 (0.93) | exact settings; statistics (random draws) |
| 14 | DEBUG/23--polycommorph #1 | D | - | +0.05 | 0.5 | 0.997 (0.997) | 0.81 (0.88) | exact settings; statistics (random draws) |
| 15 | DEBUG/26--fmtsts #1 | D | - | +0.04 | 0.8 | 0.971 (0.991) | 0.83 (0.86) | exact settings; statistics (random draws) |
| 16 | DEBUG/27--globalpitch #1 | D | - | -0.12 | 0.3 | 0.998 (0.999) | 0.83 (0.83) | exact settings; statistics (random draws) |
| 17 | DEBUG/27--globalpitch #2 | D | comb detune, two sources | +0.14 | 0.3 | 0.998 (0.997) | 0.82 (0.84) | exact settings; statistics (random draws) |
| 18 | DEBUG/30--STEAMING_STONES_rndmBeat #1 | D | - | -0.09 | 0.7 | 0.991 (0.974) | 0.94 (0.93) | exact settings; statistics (random draws) |
| 19 | DEBUG/55--FUTURE_GARAGE_2step/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates) | -0.16 | 1.6 | 0.993 (0.984) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 20 | DEBUG/56--FUTURE_GARAGE_mute_track/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates) | -0.17 | 2.4 | 0.987 (0.984) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 21 | DEBUG/57--FUTURE_GARAGE_scifi/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates) | +0.13 | 2.2 | 0.987 (0.984) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 22 | DEBUG/58--FUTURE_GARAGE_follow/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates) | -0.12 | 1.3 | 0.977 (0.984) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 23 | DEBUG/59--FUTURE_GARAGE_303/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates) | -0.18 | 2.2 | 0.983 (0.984) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 24 | DEBUG/60--FUTURE_GARAGE_followcomb/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | -0.14 | 1.4 | 0.997 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 25 | DEBUG/61--FUTURE_GARAGE_rootsub/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.28 | 1.9 | 0.996 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 26 | DEBUG/62--FUTURE_GARAGE_newbass/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | -0.23 | 1.3 | 0.994 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 27 | DEBUG/63--FUTURE_GARAGE_punchbass/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | -0.27 | 1.5 | 0.996 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 28 | DEBUG/64--FUTURE_GARAGE_loudbass/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | -0.44 | 1.4 | 0.994 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 29 | DEBUG/65--FUTURE_GARAGE_bassfix/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.09 | 1.4 | 0.995 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 30 | DEBUG/66--FUTURE_GARAGE_longbass/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.19 | 2.1 | 0.989 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 31 | DEBUG/67--FUTURE_GARAGE_supersaw/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.30 | 1.9 | 0.995 (0.997) | 0.98 (0.99) | exact settings; statistics (random draws) |
| 32 | DEBUG/68--FUTURE_GARAGE_revfix/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.15 | 1.5 | 0.991 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 33 | DEBUG/69--FUTURE_GARAGE_fxtrack/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.23 | 1.3 | 0.992 (0.997) | 0.98 (0.99) | exact settings; statistics (random draws) |
| 34 | DEBUG/70--FUTURE_GARAGE_soloChance/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.28 | 2.6 | 0.995 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 35 | DEBUG/71--FUTURE_GARAGE_stutterbars/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.48 | 1.5 | 0.993 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 36 | DEBUG/72--FUTURE_GARAGE_barFx/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.10 | 1.2 | 0.998 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 37 | DEBUG/73--FUTURE_GARAGE_micromutes/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.26 | 1.2 | 0.991 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 38 | DEBUG/74--FUTURE_GARAGE_kicksub/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | -0.03 | 1.6 | 0.994 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 39 | DEBUG/75--FUTURE_GARAGE_micromutes_kicksub/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.14 | 1.8 | 0.997 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 40 | DEBUG/76--A_BOX_FULL_OF_BOXES_conversiontest #1 | D | - | +0.07 | 0.6 | 0.998 (0.999) | 0.81 (0.83) | exact settings; statistics (random draws) |
| 41 | DEBUG/76--A_BOX_FULL_OF_BOXES_conversiontest #2 | D | comb detune, two sources | +0.25 | 0.3 | 0.998 (0.997) | 0.85 (0.84) | exact settings; statistics (random draws) |
| 42 | DEBUG/88--JAZZ_NOIR_rideSamples/Macro_1 #1 | G | gated (amp law, gate level, voice gates), expand pitches | +0.34 | 0.8 | 0.986 (0.990) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 43 | DEBUG/90--JAZZ_NOIR_lineCliche/Macro_1 #1 | D | expand pitches | +0.06 | 0.5 | 0.996 (0.999) | 0.82 (0.84) | exact settings; statistics (random draws) |
| 44 | DEBUG/92--JAZZ_NOIR_lament/Macro_1 #1 | D | expand pitches | +0.07 | 0.5 | 0.997 (0.999) | 0.80 (0.83) | exact settings; statistics (random draws) |
| 45 | DEBUG/93--FUTGAR_x4/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.13 | 2.2 | 0.990 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 46 | GENERATIVE_MUSIC/194--A_BOX_FULL_OF_BOXES #1 | D | - | -0.03 | 0.5 | 0.996 (0.999) | 0.82 (0.83) | exact settings; statistics (random draws) |
| 47 | GENERATIVE_MUSIC/194--A_BOX_FULL_OF_BOXES #2 | D | comb detune, two sources | +0.27 | 0.6 | 1.000 (0.997) | 0.84 (0.84) | exact settings; statistics (random draws) |
| 48 | GENERATIVE_MUSIC/195--GRISEY #1 | D | - | -0.05 | 1.0 | 1.000 (0.996) | 0.77 (0.81) | exact settings; statistics (random draws) |
| 49 | GENERATIVE_MUSIC/198--STEAMING_STONES #1 | G | gated (amp law, gate level, voice gates) | +0.08 | 0.7 | 0.920 (0.922) | 1.00 (1.00) | exact settings; statistics (random draws) |
| 50 | GENERATIVE_MUSIC/200--TREMOLO_STRINGS #1 | D | - | -0.03 | 0.4 | 0.996 (0.997) | 0.80 (0.88) | exact settings; statistics (random draws) |
| 51 | GENERATIVE_MUSIC/201--BLOOBS #1 | D | - | +0.06 | 0.2 | 0.995 (0.997) | 0.90 (0.89) | exact settings; statistics (random draws) |
| 52 | GENERATIVE_MUSIC/202--TRANSCENDANCE #1 | G | gated (amp law, gate level, voice gates), amp curves | +0.18 | 0.8 | 0.992 (0.978) | 0.98 (0.98) | exact settings; statistics (random draws) |
| 53 | GENERATIVE_MUSIC/203--TRANSCENDANCE_DAW/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), amp curves | +0.13 | 0.5 | 0.997 (0.978) | 0.98 (0.98) | exact settings; statistics (random draws) |
| 54 | GENERATIVE_MUSIC/204--FUTGAR/Macro_1/Macro_2 #1 | G | gated (amp law, gate level, voice gates), follow input | +0.21 | 1.7 | 0.999 (0.997) | 0.99 (0.99) | exact settings; statistics (random draws) |
| 55 | GENERATIVE_MUSIC/205--SANDGLASSDUST/Macro_1/Macro_15 #1 | D | comb damp, sub, comb pitch offset | +0.07 | 1.6 | 0.854 (0.877) | 0.96 (0.96) | exact settings; statistics (random draws) |
| 56 | GENERATIVE_MUSIC/206--BOHREN/Macro_1 #1 | G | gated (amp law, gate level, voice gates), amp curves, expand pitches | -0.10 | 1.0 | 0.979 (0.981) | 0.99 (0.98) | exact settings; statistics (random draws) |
| 57 | TRANSCENDANCE/1--TRANSCENDANCE #1 | D | amp curves | -0.23 | 0.4 | 0.993 (0.990) | 0.95 (0.97) | exact settings; statistics (random draws) |

Per feature, before (the converter and builds before this step) and after (`featcmp.py`; worst over the sounds using it):

| Feature (sounds) | before: max abs level / worst band / min chroma | after |
|---|---|---|
| gated: Amp Law + Gate Level + Voice Gates (31) | 9.6 dB / 10.5 dB / 0.62 | 0.69 dB / 2.6 dB / 0.92 (PB-PB 0.92) |
| amp curves changed (4) | 3.7 / 7.0 / 0.84 | 0.23 / 1.0 / 0.98 |
| Comb Damp (4) | 14.5 / 17.5 / -0.23 | 0.11 / 2.2 / 0.85 (PB-PB 0.88) |
| Comb Own Detune (5) | 3.4 / 4.4 / 0.89 | 0.27 / 0.6 / 0.98 |
| Sub (2) and Comb Pitch with played pitches (2) | 14.5 / 14.4 / -0.23 | 0.11 / 2.2 / 0.85 |
| Follow Input (18) | 4.9 / 6.6 / 0.62 | 0.48 / 2.6 / 0.99 |
| map geometry -> Custom (2) | 11.7 / 17.5 / 0.01 | 0.09 / 1.0 / 1.00 |
| Saw without FM (3) | 11.7 / 17.5 / 0.01 | 0.69 / 1.5 / 0.99 |

(The worst bands after are bands 40 dB or less below the level where PolycombBox's two seeds differ as much; envelope
correlation of the gated sounds 0.98-1.00, as PolycombBox with itself.)

CPU (`cpu.py`, NRT, best of 5, % of a core, installed vs new): the node's voice synths (parts) Selected/0 +0.01, 2018/19
+0.05, Selected/57 +0.03, 2018/3 +0.06, Grisey +0.06, TREMOLO +0.04, MASS +0.02, where the installed build against itself
moves by up to 0.08: within measurement noise. The generic single synth (the "SC PolycombBetaBox*" node) +0.05 .. +0.16
(its new controls are one Control unit each, and its Sub sums the 24 voices' places). Converted sounds against
PolycombBox playing them (`cpu58.py`): Grisey -0.26, TREMOLO -0.35, sandglassdust MASS +0.10, PolyComb A +0.63,
FUTURE_GARAGE 2step +0.02, TRANSCENDANCE -0.04, BOHREN -0.01.

Not 100 %: random draws inside the synths (detune, vibrato and tremolo rates, SuperSaw phases, noise) are PolycombBox's
distributions, not its values (it draws them too, per load); CRUSTACIS's index scatter is drawn per note here; envelopes
run at control rate (PolycombBox's amp envelope is audio rate); Follow Input with several held notes and Voice Gates are
node code (rendered here through an emulation of the node, single notes for Follow Input), not yet run in the app; Voice
Gates only on the node's voice synths (the generic synth has one gate); the Sub follows the instrument's one gate.
