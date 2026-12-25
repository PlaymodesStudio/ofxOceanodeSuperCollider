# sandglassdust, track 9 "rhythm": LiveBuffer's Filter Ramps, decoded and rebuilt

2026-12-25. Everything here was measured offline. Nothing was run in the app, and no preset, `bin/data` file or `gen.py` was edited.

- `gen_snippet.py` is the new body of `elif idx==9:` in `gen.py`.
- One more line, for the mute track, is at the end of the snippet.

This report replaces the first version, which had concluded "no filter". The user says the band-pass is on in the original, so this version decodes the filter and rebuilds it switched on.

## Short answer

The band-pass is **"Filter Ramps"**, one of the 9 effect instruments inside `LiveBuffer_espills.ens`. Its info text reads "Filter ramps / Rampes de filtrat".

**The preset that matches the user's description is the one on note 82.** Each of notes 76-83 recalls one of the instrument's 8 snapshots. Note 82:

- **Steps:** every 1/8 note at 80 BPM (0.375 s), the cutoff jumps to a new random value.
- **No glide:** the new band is reached about 3 ms after the grid.
- **Random source:** Reaktor's own 32-bit congruential random (seed 0).
- **Range:** P = 92.43 - 73.25·u, so from 19.2 to 92.4 (24 Hz to 3.2 kHz).
- **Filter:** the 2-pole band-pass output of a Reaktor `Multi/HP 4-Pole`, resonance 0.70.
- **Waveshaper:** a second instrument (#21383) on the same notes 76-83 soft-limits the band-pass peaks, then low-passes.
- **Latch:** once a note recalls the preset, the effect stays on after the note is released.

**Rebuilt with existing SynthDefs:**

TransportPulse (1/8) → `SC CongruentialRandom*` (the same LCG, seed 0) → `SC Mapper*` (-1..1 → 92.43..19.18) → audio cable into `SC CompensatedSVF*` Cutp (BP, Res 0.75) → `SC SoftSaturator*` (0.5621) → `SC Filter4Pole*` (LP, 118, Q 2).

- **Exact law:** driven with Reaktor's own step sequence, the model's per-step gain is within 0.2 dB of Reaktor (median, low level) and 0.3-0.5 dB rms (louder levels).
- **On the song input:** the filter stage's band levels are within ±1 dB from 20 Hz to 6.3 kHz (one band at -2.2 dB), and overall level 0.0 dB.
- **Cutoff steps:** 1 sample wide, on the 1/8 grid, through the audio cable (no parameter lag). Reaktor: instant, about 3 ms after the grid.

**Kept from the first pass, and still true with the filter in place:**
- blackholes switches 14 ms after the grid (`SC Delay*` 14 ms on its roll);
- note 3 keeps blackholes closed from 72.0 to 72.75 s (mute line);
- MSMax nulls against MSMAX at -107 dB.

**Compressor refit with the filter in:** ReaComp on Reaktor's filtered signal gives
- CompressorPro: Ratio 12.95, Knee 6.21, Attack 2.99 ms, Release 68 ms, Rms window 29.8, SC HPF 102.75, SC LPF 505.
- Threshold -23.35 and Makeup 8.84 at Reaktor's level. The model runs 4.72 dB hotter, so these become **-28.07 / 13.56**.

It is somewhat more aggressive than today's settings (ratio 13 against 6.7, faster attack and release). On the filtered signal:
- today's settings: residual -19.7 dB, level -0.24 dB;
- refit: residual -22.5 dB, level +0.10 dB.

**Full chain, against Reaktor LiveBuffer(82) → REAPER ReaComp → REAPER MSMAX on the same gated input:**

| Measure | New | Today |
|---|---|---|
| Overall level | -0.9 dB | -5.6 to -6.4 dB |
| Band shape | within about 2.5 dB up to 4 kHz | +6 to +14 dB too bright above 2.5 kHz |
| Hit 5 ms envelope, median | -3.6 dBFS (reference -2.8) | -9.3 to -10.6 dBFS |
| Hit rms p10 | -23.5 dB (reference -24.1) | -37.5 to -39.1 dB |

Today's chain was built with the wrong filter (a 4th-order band-pass at Q 0.65), the wrong range (20-120) and no waveshaper.

## Important: what turns Filter Ramps on, in the project as saved

There is no automation, routing or modulation on track 9's FX in the RPP. The track's only MIDI is note 3 at 72.0 s.

In REAPER, MIDI from the track reaches **only the first Reaktor FX (blackholes)**. Note 3 visibly closes blackholes, but nothing reaches LiveBuffer behind it.

I checked this with headless renders on copies of the project:
- **The original track as it is:** the LiveBuffer stage has the same band shape as with LiveBuffer bypassed (within 0.6 dB per band).
- **A copy with note 82 added to the track's item:** LiveBuffer is still unfiltered.
- **In VSTPlugin, sending note 82 to LiveBuffer directly:** it engages and latches.

So the saved project cannot switch Filter Ramps on by itself. As the user asked, the rebuild has it **always on**, with the decoded note-82 preset. If the user remembers another of the 8 presets, the measured behaviour of all 8 is in section 2.

## 1. LiveBuffer_espills.ens, structure

**Chain (decoded connections):** In → #7057 grain delay (notes 9-16) → #4024 RAMPS (84-91) → **#20857 Filter Ramps (76-83)** → #21079 RAMPS grain (92-99) → **#21383 waveshaper (76-83)** → #12326 step LFO → #13358 saturator ramps (17-24) → #4659 (68-75) → Pitch Retrigger (43-58) → #12678 reverb (1-8) → Out.

**What switches an instrument on:** each instrument's "presets" macro has 8 `Sel. Note Gate`s.
- A note sends its index 1-8 to an Order module. The Order recalls snapshot n of bank 1 (`Snapshot` module: Snp, Bnk = 1, Recl).
- A Compare (index > 0) opens the instrument's gate, which is ORed with its panel "ON" button.
- The gate value is not cleared on release, so **the instrument stays on after the note**: measured, the filter is still running 48 s after a note-off.
- The 9_fx3 state holds only a MIDI/OSC learn table, so panel values come from the .ens. There, Filter Ramps' ON button is 0.

### Filter Ramps (#20857 → macro "Filter", info "Filtre hp/lp en cascada de 2 pols")

**Filter.** Two `Multi/HP 4-Pole` modules (L/R).
- Their P input is the cutoff, Res comes from the Res fader (0..0.99), and In is the audio.
- Only their outputs 0/1/2 are used: **2-pole HP / 2-pole BP / 2-pole LP**.
- A Selector/Scanner picks the output by the Type fader (0/1/2). A Legacy Event Core Cell ("rndm") can pick it at random on every cutoff step (button). The choice is smoothed by a `HP/LP 1-Pole` with P unconnected (about 8 Hz).

**Cutoff.** P = From + (To - From)·ramp. A Scanner crossfades the From and To faders (20..120) by the ramp value, which arrives as events (A/E, control rate).

**Ramp source.** The ramp comes from the LFO macro, a "MultiWave LFO" Core cell (decoded):
- **Inputs:** Rate (Hz), Rst, W, AD.
- **Outputs:** Saw up, Saw down, Pulse, Tri, Sine, Rnd, brownian.
- **Rate** = Tempo Info (beats/s) × Mult / Div (faders 1..32): the ramp is tied to the host tempo but free-running.
- **Phase** is reset at the gate's rising edge (Rst = gate × Phase fader). Start/Stop is merged in.
- **Rnd** draws a new value at every cycle wrap and at the reset. The generator is the LCG `s = s·1103515245 + 12345`, output s·4.6567e-10 in [-1, 1).
- **Brwn** is Rnd passed through a "Martin Smoother" (linear event smoother, time from the Smooth fader).
- **Wave list:** a List module (Saw 0, SawI 1, Pls 2, Tri 3, Sin 4, Rnd 5, Brwn 6) selects the wave through a Scanner.
- **Shaping:** the wave is gated by the instrument gate, mapped to (w+1)/2, then raised to a power. The exponent is a Scanner between 0, 1 and 8 driven by the Curve fader; Curve 0 gives exponent 1.
- **Smoothing:** a 1-pole low-pass at P 60 (262 Hz, about 0.6 ms) smooths the result before the cutoff Scanner.

**Dry/wet.** An ADSR on the gate crossfades dry → filtered (Scanner#20971/72).

### Waveshaper (#21383, same notes 76-83)

- In Gain / Out Gain (-60..12 dB).
- A drawn transfer curve: Snap Value Array, filled by a "Fill" macro (Iteration + Sine), read by the "Reader Stereo" Core cell.
- "Filt": a low-pass with an audio smoother. "DC Filt": a DC blocker.
- A Relay switches dry/processed with the note gate.
- Its curve lives in the snapshot arrays. It was **measured**, not decoded (section 3).

## 2. The 8 Filter Ramps presets, measured alone

Setup: VSTPlugin, transport 80 BPM, white noise in, note held 30 s. Cutoff tracked per 11.6 ms; scripts `presets_an.py`, `track_an.py`, `steps82.py`.

| Note | What it does |
|---|---|
| 76 | Low-pass, slow sweep down then back up (ramp over many beats). High band: -0.9 → -39 dB over 6 s. |
| 77, 80, 81 | Band-pass, random cutoff changes faster than 1/8 or irregular (Rnd/Brwn at higher rates). |
| 78 | Band-pass, periodic sweep (about P 28 ↔ 112, about 12 s period). |
| 79 | Low-pass, random-ish (P 50-85). |
| **82** | **Band-pass, a new random cutoff exactly every 1/8 note** from the note-on (step interval 1.02 × 1/8, grid phase 0.98; cutoff 19-92). |
| 83 | Band-pass, random, about 1/8 but less regular. |

The snapshot values could only be partly tied to controls: the extractor's id mapping for this ensemble is "unresolved". The per-note behaviour above is therefore the measured truth.

### Preset 82 in detail

**Steps.** 78 steps measured. The cutoff sequence equals Reaktor's LCG from seed 0, offset by the draws made before the note (12 in that render).
- Correlation 0.998.
- Least-squares law over 53 reliable steps: **P = 92.43 - 73.25·u^0.99**, rms 0.5 semitone. In other words From ≈ 92.4, To ≈ 19.2, curve linear.
- The random sequence is deterministic: three renders gave the same steps.

**Step shape.** Energy in the new band reaches its settled level 3-4 ms after the grid. There is no glide.

**Filter shape.** Third-octave |H| per step: a band-pass with skirts of 6 dB/octave each side and a +12.2 dB peak.
- Q at -3 dB is about 2.0 for P ≥ 50.
- Below P 45 the peak is lower and the band wider (peak +6.5 to +10 dB, Q 1.0-1.7).
- Above 4.5 kHz there is an extra steep roll-off: -6 dB at 7.2 kHz, -21 dB at 11.4 kHz, -33 dB at 14.4 kHz.

**Level dependence.** Output against input level, white noise:

| Input (dBFS rms) | -20 | -8 | 0 |
|---|---|---|---|
| Gain (dB) | -6.9 | -8.7 | -12.1 |
| Output peak | 0.29 | 0.52 | 0.74 |

This is soft limiting of the band-pass peaks by the waveshaper.

## 3. The rebuild and how each piece was fitted

| Piece | Node | Fitted to Reaktor |
|---|---|---|
| Step clock | `SC TransportPulse*` Division 5 (1/8), the track's transport pins | on the 1/8 grid, 1-sample steps (Reaktor about +3 ms) |
| Random | `SC CongruentialRandom*` Seed 0 (same LCG, bit-exact recurrence) → `SC ChannelDuplicator*` | same distribution and sequence law (the start offset depends on when the synth starts) |
| Range | `SC Mapper*` -1..1 → 92.43..19.18 | rms 0.5 semitone over 53 steps |
| Band-pass | `SC CompensatedSVF*` Type 1, Res 0.75, Cutp by audio cable | shape within ±1 dB from 45 Hz to 4.5 kHz over 10 steps (best of Res 0.72-0.85) |
| Waveshaper curve | `SC SoftSaturator*` Amount 0.5621 | Reaktor ≈ 1.15·x / (1 + 1.3·\|x\|) on the band-pass output at Reaktor's level |
| Top roll-off | `SC Filter4Pole*` LP, Cutp 118, Q 2 (after the saturator, like the waveshaper's Filt) | within about 1 dB up to 14 kHz |
| Level | folded into CompressorPro (Threshold -4.72 dB, Makeup +4.72 dB) | filter stage 0.0 dB against Reaktor on the song input |

**Exact-sequence check (`exact82.py`).** I drove the linear model with Reaktor's step sequence and compared it with Reaktor on the same noise.

Per-step gain p10/50/90, linear model:

| Input level | Per-step gain p10 / p50 / p90 (dB) |
|---|---|
| -20 dBFS | -2.3 / -0.2 / +0.2 |
| -8 dBFS | -2.6 / -0.5 / +0.4 |
| 0 dBFS | -6.9 / -3.1 / -0.4 |

With the saturation law, the per-step rms error is 0.3 dB at -8 dBFS and 0.5 dB at 0 dBFS. At -20 dBFS it is 1.85 dB: that is the low-cutoff steps, discussed next.

**What remains:**
- Reaktor's band-pass loses about 2.3 dB more than CompensatedSVF for cutoffs below P 32, tapering to 0 at P 60.
- A cutoff-dependent resonance (cutoff → `SC Mapper*` → Res, 0.58..0.75 over P 30..60) fixes it at low level, but worsens the louder levels. It is left out, and `app.py` keeps it as an option (`resmap`).
- On the song input the stage is still within ±1 dB per band except 160 Hz (-2.2 dB).

**Cutoff modulation at audio rate (the user's suggestion).** It is in place.
- Every filter SynthDef that uses `OceanodeParameter(Lag).ar` bypasses the parameter lag on an audio cable (`_sel` 1, `_ar` mapped).
- Measured: the old band falls by 47 dB within 3 ms of a step, which is only the filter ringing. A plain parameter change takes 12-25 ms.

## 4. Proof (`proof82.py`, `proof82.txt`)

**Reference:** the app's sampled bar → Reaktor blackholes → Reaktor LiveBuffer with note 82 at 72 s (latched), rendered with VSTPlugin. Its LiveBuffer output then goes through REAPER's own ReaComp and MSMAX chunks (headless render of a copy), with the mute envelope.

**Compared chains:** the same blackholes output fed into today's chain and into the new one (app SynthDef builds, offline). Measured over the passages the mute leaves on.

| Chain | rms | hit peak p50 | env5 p50 | env5 p10 | hit rms p50 | hit rms p10 | crest p50 | attack p50 |
|---|---|---|---|---|---|---|---|---|
| Reaktor Filter Ramps + ReaComp + MSMAX | -12.0 | 0.0 | -2.8 | -10.2 | -15.0 | -24.1 | 14.8 | 9.1 |
| today (×3) | -17.6 / -17.8 / -18.4 | -3.7 to -4.3 | -9.3 to -10.6 | -23 to -25 | -23 to -24 | -37.5 to -39.1 | 18-21 | 2.5-3.4 |
| **new** | -13.0 | 0.0 | -3.6 | -9.9 | -15.7 | -23.5 | 15.7 | 11.1 |

**Band shape against the reference, 20 Hz…10 kHz (dB):**
- new: -0.2, -0.6, 0.3, 1.6, -0.4, 0.1, 0.0, -0.1, 1.1, 2.1, 1.4, 2.5, 4.0, 3.8
- today: +3 to +14 dB too bright above 1.6 kHz

**Filter stage alone (same input, Reaktor LiveBuffer(82) output against the model):**
- new, per band: 0.2, 0.4, 0.3, -0.2, -2.2, -0.7, -0.1, -1.0, -0.9, 0.7, -0.2, 0.2, -0.5, -6.7 dB; level 0.0 dB
- today: -10 to -16 dB below 400 Hz and +20 to +37 dB above 2.5 kHz

The random cutoff sequences of reference and model are not aligned in time (different start offsets), so these are statistics, not a null.

**The other stages:**
- **blackholes gate (REAPER, 5 renders):** edges at grid + 14.0 ms (median, 220 edges). With the Delay, the hit-attack statistics matched REAPER in the first pass: attack ratio 9.5 against 9.4. Without it: 14.4.
- **MSMax:** -107 dB residual against REAPER's MSMAX.

## Open points

- **Which preset:** the project never engages Filter Ramps (section "Important"). Note 82 is my choice because it is the band-pass that steps every 1/8, as the user described. The other band-pass presets are 77, 80, 81, 83 and 78, measured in section 2.
- **Where the random sequence starts:** Reaktor's sequence depends on how long its LFO ran before the note. The app's CongruentialRandom starts at seed 0 when its synth is created, and steps only while the transport plays. To pin a start, use its Reset / Seed.
- **Not run in the app.** CompensatedSVF needs `Extensions/OceanodePrimitives` (installed). Check that the Mapper → Cutp audio cable shows as connected.
- **Pop-ups:** REAPER was launched 4 times headless (`-newinst -nosplash -renderproject`), each on a copy in scratch, for 26-109 s each. It rendered and quit by itself. A REAPER window may have appeared briefly. I did not see or answer any dialog, and neither the user's open session nor the original .RPP was touched.
- **Large renders** were deleted from scratch.

## Re-running

```
./setup.sh <empty folder>; cd <folder>          # host defs + the app's SynthDef builds (incl. CompensatedSVF, Filter4Pole, SoftSaturator, CongruentialRandom, Mapper)
python3.14 rk_chain.py 60 216 chsong; python3.14 mkinputs.py
python3.14 rk_lb.py <noise.npy> 34 p82 "82:2.0:30.0"        # any preset alone (notes 76..83); presets_an.py / steps82.py / track_an.py analyse
python3.14 rk_bar.py vb82 "3:72.0:0.5625,82:72.0:24.0,82:120.0:24.0"   # sampled bar -> blackholes -> LiveBuffer(82)
python3.14 mkrpp2.py 82; REAPER -newinst -nosplash -renderproject "$PWD/rp/render_bar82.RPP"; python3.14 rp2npy.py f82_full_1 f82_full_2 f82_full_3 f82_bh_lb f82_comp f82_comp_msmax
python3.14 mkrpp3.py; REAPER ... rp/render_orig.RPP; python3.14 rp2npy.py o_orig o_full o_trk o_bh o_lb o_lbbyp   # the original track, stage by stage
python3.14 svffit.py; python3.14 lpfit.py; python3.14 exact82.py; python3.14 levtest2.py; python3.14 compfit82.py; python3.14 proof82.py
```

`filter_ramps_connections.txt` lists every connection inside Filter Ramps. The first-pass scripts (no filter: `compfit.py`, `songcmp.py`, `proof.py`, `gatean.py`, `lb_measure.py`) are kept, and the 14 ms gate finding comes from them.
