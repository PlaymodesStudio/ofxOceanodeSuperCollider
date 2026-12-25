# sandglassdust extras: MetaVerb's LFO rate, and a noise that follows the song position

Two additions, each an option: every existing preset sounds exactly as before (proved sample for sample below).
Built and installed 2026-12-25. Not yet run inside the app.

## 1. MetaVerb: `Lforate`

`synthdefs/Effect/Time/Reverb/metaVerb.scd` has a new control `\lforate` (shown as **Lforate**, 0..4, default 1). It
multiplies the rate of the reverb's 8-phase LFO: `LFSaw.ar(0.66 * (sr / 4) / 9700 * lforate)`. 1 is the old rate.
MetaVerb has 7 controls, nowhere near sclang's 255-name limit. AnimaBox (`Defaults/AnimaBox/animaBox.scd`,
`AnimaMetaVerb<n>`) has its own copy of the maths in another file: it is unchanged.

**The cell, read again** (AnimaMundi2_tips.ens, cell "Metaverb 2.7b", and Prism's copy of the cell that the prism session
had decoded, both read with `tools/ReaktorPatchExtractor/core_view.py`):

- `Engine 2.7b` feeds the LFO's `F` input with the constant **0.66**. Size only reaches the LFO's `A` (its depth). So
  **the rate does not depend on Size**, in either cell.
- The LFO's `Phase` adds `F / CR` on every tick of the `Control Clock`. That clock is `Clock Div` with `Div = SR / 9700`:
  it ticks every `floor(SR / 9700)` samples and puts out `CR = SR / Div = 9700`. Rate = `0.66 x (SR / floor(SR / 9700)) / 9700`:
  0.7502 Hz at 44.1 kHz, as the SynthDef has it (`sr / 4` holds for 38.8 to 48.5 kHz; at 88.2 / 96 kHz the cell ticks every
  9 samples and the SynthDef's LFO would run 2.25 times too fast: not changed, so old presets stay the same).
- The two cells are the same module for module except the sample-rate source (Prism: Reaktor 6 scoped SR bus; AnimaMundi:
  the "legacy R5 SR for AudioCell" bundle). Nothing in the structure gives Prism's 1.046: it is a measurement
  (prism/REPORT.md 4.4, 5.2), not something read in the file.

**Proofs**

- Old installed builds against the new builds at Lforate 1, `mv_nulltest.py` (results/mv_nulltest.txt): MetaVerb1 and
  MetaVerb2 on a seeded input (clicks, noise bursts, sine pings), parameter sets: the two presets that use MetaVerb
  (DEBUG/36 flutepro: Size 0.865, Locut 0.005, Hicut 0.8806, Mix 0.2537; GENERATIVE_MUSIC/206 Prism: 0.73 / 0.305 / 0.555 /
  0.65), the defaults, 5 seeded random sets (two of them moved twice during the render): **max |new - old| = 0 in all 16
  renders**. Lforate 1.046 does change the output (-4.5 dB residual). No macro in `data/Macros` uses MetaVerb.
  (Rebuilding the unchanged source first gave the installed builds byte for byte, so the comparison is against what was
  really installed.)
- Against Prism, `mv_prism.py` (results/mv_prism.txt; needs the prism working folder with its Prism renders), with the new
  build: Prism's dry pings at 0.5, 8.5, 16.5, 24.5, 32.5 s through one reverb, residual of the first 250 ms against Prism's
  reverb: **Lforate 1: -23.6, +2.2, +2.5, +2.4, +2.6 dB; Lforate 1.046: -20.2, -23.7, -15.0, -10.2, -0.6 dB** (first 1 s:
  -10.4, -8.7, -4.8, -2.0, +0.5). The track's passage through reverb + soft clip, graph - Prism: R level +0.71 -> +0.25 dB,
  late tail 2-4 s +1.56 -> +0.85 dB, 4-8 s +2.08 -> +1.36 dB, L/R correlation at 1-3 s 0.07 -> 0.14 (Prism 0.20). These are
  the prototype's numbers exactly (prism/results/proto_*.txt): the installed control is the prototype.
- The LFO's phase still starts when the synth is created (as before): the rate matches Prism's, the phase relative to the
  song is wherever the node started.

**Song lines**

- `tools/sandglassdust/gen.py`, `prism_graph`, the MetaVerb node (line 415):
  `rev = add('SC MetaVerb*', {"N_Chan": "2", "On": "1", "Size": r['size'], "Locut": r['locut'], "Hicut": r['hicut'], "Mix": r['mix'], "Lforate": 1.046}, pos(9, 0))`
- PRISM library macro (`macros/make_macros.py` builds it from `prism_design.py`, which is not in the repo yet; the macro is
  not installed in `data/Macros/AUDIO/SYNTH/` yet): add `"Lforate": 1.046` to the MetaVerb node's values, or, in an installed
  macro, `"Lforate": 1.046` in its `SC_MetaVerb*_1.json`.

## 2. RegisterNoise: Reaktor's noise at the song position

**The register.** Reaktor's Noise module (noise/REPORT.md 1): binary noise, `b[n] = b[n-19] ^ b[n-27] ^ b[n-32]`, +1 for a
set bit. In REAPER's stem its count is the stem's sample index; the stem starts at song 60 s = the timeline's beat 0.
Stepping back from the first note's state of the report gives the register at stem sample 0: **0x4154ABEB** (the next 32
bits, first on top). From it all ten note states of the report follow at their note-on samples (one a sample earlier,
as the report says): `rnmodel.py` self-test. The polynomial x^32 + x^13 + x^5 + 1 is not primitive (divisible by x + 1),
so jumps backwards use the inverse matrix, not the period.

**The UGen** `RegisterNoise` (in `ugens/OceanodePrimitives`, the same plugin as CompensatedSVF / EventADSRKernel):
`RegisterNoise.ar(position, fine, scale, resync, check, tolerance, mul, add)`. Position in samples
`p = (position + fine) x scale`, summed in double. It starts at `round(p)`; on a rising edge of `resync` it jumps there
(state = M^p state(0): precomputed M^(2^k) and M^-(2^k), at most 62 products of a 32x32 bit matrix, built once at plugin
load); on a rising edge of `check` it jumps only if it is more than `tolerance` samples off; otherwise one step per sample.

**The SynthDef** `RegisterNoise` (`synthdefs/Source/Noise/registernoise.scd`, category Source/Noise; builds 1 and 2):
controls **Levels** (per channel, audio cable welcome, as `Noise`), **Position** (samples), **Resync** (bang), and the
inspector switch **Sync To Transport** (it uses `OceanodeTransport`, so scSynthdef adds the switch and sends anchors):

- Sync on: `position = tposhi`, `fine = tposlo`, `scale = SampleRate x 60 / tbpm`, so
  **n = beat x 60 / bpm x sample rate, beat 0 = the timeline's beat 0**. For this song (80 BPM, 44.1 kHz):
  **n = beat x 33075 = (song seconds - 60) x 44100**, the stem's own sample index. It jumps on every hard anchor
  (`thard` changes: play, stop, seek, loop restart, a 1024-beat rebase, sync switched on); the drift corrections
  (`tanchor` while playing) move it only if it is more than 1024 samples off.
- Sync off: it starts at Position and jumps there on Resync.
- Every channel plays the same register (Reaktor's two Noise modules gave the same sequence); not marked for Voice Mode
  (a voice per note would each need the transport).
- Precision: `tposlo` is float32, so p is within 0.25 sample below 256 beats at 80 BPM, within about 2 samples near 1024
  beats; at another sample rate it is still the same noise at the same song time, but it is REAPER's only at 44.1 kHz.

**What "the same every playback" means in the app.** The transport's play-start anchor is a timed message: scsynth applies
it at the start of the 64-sample block it falls in, so the register runs k samples ahead of the song (k = 0..63, a
different k each time play is pressed, the same for the whole playback). The gates land on block starts too. So:

- when the play start lands on a block boundary (k = 0), the noise is REAPER's sample for sample and only the envelope's
  block timing differs;
- otherwise the noise is REAPER's stream shifted by k samples (< 1.45 ms). Sample for sample that is another noise (a null
  test sees +2 dB), but each burst is the same burst: its level per band is REAPER's within 0.01 .. 0.04 dB (mean), and
  from one playback to the next it moves 0.01 .. 0.03 dB, where the `Noise` node moves 0.16 .. 1.8 dB.

Removing k needs the anchor's position inside the block, which a UGen cannot see for a `/n_set` (scsynth keeps a bundle's
sample offset only for a synth created by it). That would be a C++ change in scSynthdef (e.g. send the play-start anchor as
a `/u_cmd` the UGen reads `mSampleOffset` in): not done.

**Proofs** (scsynth NRT, the app's scsynth and plugin folders)

- Old plugin against the rebuilt one, every older UGen of the plugin (CompensatedSVF HP/BP/LP, ZdfSVF LP/notch,
  FilteredFeedbackDelay, EventADSRKernel, AsymmetricFollower, CongruentialRandomKernel trig / sample) on a seeded input with
  moving parameters, block sizes 64 and 1: **max |new - old| = 0** (`prims_nulltest.py`, results/prims_nulltest.txt). The
  unchanged source also rebuilds to the installed `.scx` byte for byte.
- (a) `rn_ugen_test.py` (results/rn_ugen_test.txt): from position 0, **7 055 936 samples (160 s) all equal the recurrence**;
  17 jumps (the ten note positions, giving the report's ten states, 0, 1, 12345, -12345, 6 879 600, 72 524 094,
  3 224 973 929) exact from the block the jump lands in; a check 500 samples off with tolerance 1024 does not jump, one 5000
  off does; beats x samples-per-beat input jumps to the right sample. `rnmodel.py`: matrix jump = stepping at 9 positions
  up to 3.5 M.
- (b) `rn_chain_test.py` (results/rn_chain_test.txt): the installed chain (EventADSR1 -> RegisterNoise1 Levels by audio
  cable -> CompensatedSVF1 HP -> CompensatedSVF1 LP), RegisterNoise synced by an anchor at beat 0, REAPER-exact gates and
  per-note values as audio signals, against the exact model (noise/REPORT.md 3.1: register x EventADSRKernel law x two
  "2 Pole SV C", double precision; rebuilt here from the report's laws and note data since the report's scripts and the
  stem are gone): **-128.6 dB over the passage, -126.1 .. -130.8 dB per note**. The report had this model against the stem at
  -96.7 dB and the chain fed the register sequence at -96.8 dB.
- (c) same script, the app's drive (kr sets landing on blocks, gate and trigger at the note ending one block early, Peak and
  cutoffs 40 ms ahead, drift-correction anchors every 0.5 s), 8 playbacks with other block phases and start points (beats
  0, 22.5, 30, 47: seeks): **play start on a block boundary: -26.1 dB against the model (per note -20.2 .. -33.8 dB), the
  envelope-timing limit**; play start k = 1..63 samples into a block: -15 .. +3.6 dB sample for sample (k = 1 still nulls the
  low notes at -19 .. -28 dB, not the 5 kHz high-pass ones); per note and band level, **RegisterNoise - model: mean
  |diff| 0.01 overall, 0.00 .. 0.04 dB per band, largest 0.15 dB; Noise node: 0.55, 0.23 .. 2.34 dB, largest 8.6 dB**.
  Spread across playbacks: RegisterNoise 0.01 dB overall, 0.00 .. 0.03 per band; Noise 0.55, 0.16 .. 1.82.
- The SynthDef's modes, `rn_synthdef_test.py`: Position + Resync with sync off, an anchor at beat 2.25 = sample 74419,
  Levels per channel.

**Song line (NOISE track)**: only the source node and its position input change; the envelope still feeds Levels:

```python
# Reaktor's noise register at the song position (n = beat x 33075 at 80 BPM / 44.1 kHz): the same bursts on every playback.
# Sync To Transport is the inspector switch that makes it follow the timeline (play, seek, loop); "1" = on.
noi = mc.add('SC RegisterNoise*', 1, {"N_Chan": "1", "expanded": True, "Levels": [0.0], "Position": 0.0, "Sync_To_Transport": "1"}, X(1))
mc.cable(env, 'Out', noi, 'Levels')    # whatever gives the burst's amplitude (EventADSR now) into Levels, as with SC Noise
```

Level: +-1 like `Noise` Type Clip, so Peak 0.5 (the module's 0.5) stays where it is. There is no cable for the position:
the transport reaches the node by itself once Sync To Transport is on.

## Installed (backups under `data/Supercollider/_backups/`)

| what | where | backup |
|---|---|---|
| MetaVerb, MetaVerb1, MetaVerb2 (+ .txarcmeta with Lforate) | `data/Supercollider/Synthdefs/Effect/Time/Reverb/MetaVerb/` | `MetaVerb-20261225/Synthdefs/` |
| metaVerb.scd | `data/Supercollider/SynthdefSources/Effect/Time/Reverb/` | `MetaVerb-20261225/SynthdefSources/` |
| OceanodePrimitives.scx + .sc (with RegisterNoise) | `data/Supercollider/Extensions/OceanodePrimitives/` and `~/Library/Application Support/SuperCollider/Extensions/OceanodePrimitives/` (new folder) | `OceanodePrimitives-20261225/` |
| RegisterNoise, RegisterNoise1, RegisterNoise2 (+ .txarcmeta) | `data/Supercollider/Synthdefs/Source/Noise/RegisterNoise/` | new |
| registernoise.scd | `data/Supercollider/SynthdefSources/Source/Noise/` | new |

Restart OceanAudio (scsynth loads plugins and SynthDefs at start; the source index is cached). Nothing to build in Xcode.

## Redo

`./build_synthdef.sh <work> <out> <source.scd> "[[1,[]],[2,[]]]"` builds a source as the app's sync does and the test
SynthDefs into `<work>/helpers`; `bash ugens/OceanodePrimitives/build.sh` builds the plugin. Tests take the folders as
arguments; renders go to `$EXTRAS_SCRATCH` (default: this session's scratch folder, set it to `<work>`).

| file | |
|---|---|
| `mv_nulltest.py`, `mv_prism.py` | MetaVerb: old vs new; against Prism |
| `prims_nulltest.py` | old plugin vs new on the older UGens |
| `rnmodel.py` | the register (start state, jumps, sequence) and the NOISE chain's exact model |
| `rn_ugen_test.py`, `rn_chain_test.py`, `rn_synthdef_test.py` | (a), (b) + (c), the SynthDef's modes |
| `xlib.py`, `helpers.scd`, `rn_testdefs.scd`, `build_synthdef.sh` | NRT helpers, test-only SynthDefs, build |
| `results/` | the printed output of each test |
