# PolyComb development and regression tools

The standalone `PolyComb` filter lives in
[`synthdefs/Effect/Filter/polyComb.scd`](../../synthdefs/Effect/Filter/polyComb.scd).
It follows `~synthCreator` conventions and uses the same `ReaktorComb` UGen as
PolyCombBox's `PCCombR`, with absolute MIDI pitch, transpose, detune, glide,
vibrato, signed feedback, saturation level in dB, send and the resonator's
internal mix. Its parameters expose the standard Oceanode audio inputs; it
needs no box-specific note or modulation buses. Sync compiles its metadata
and mono/stereo builds; other channel counts compile on demand.

For current snapshot/MacroMixer development, start with the
[consolidated morph reference](../../src/docs/polyCombMorphing.md).

```sh
python3 tools/polycomb/morph_regression.py                 # quick checks
python3 tools/polycomb/morph_regression.py --group audio   # compile + offline DSP
python3 tools/polycomb/morph_regression.py --group native  # fresh OF/MacroMixer build
python3 tools/polycomb/morph_regression.py --group all
```

Every run retains logs and a JSON report. Missing prerequisites and failures are
reported explicitly. Stable input pairs live in `fixtures/morph_reference.json`;
they are regression states, not an installed demo bank. Collection import and
earlier migration notes below are separate from the current morph contract.

## Preset null test: existing presets sound the same

`preset_null_test.py` proves that a new build of PolycombBox's SynthDefs leaves existing presets alone. It renders
every preset offline (scsynth -N) with the builds the app has installed and again with a candidate build, from the
same score, and reports the largest sample difference per preset: 0 is sample-identical.

```sh
python3 tools/polycomb/compile_candidate.py /tmp/pc-candidate            # the checkout's .scd, built in a folder of its own (~1 min)
python3 tools/polycomb/preset_null_test.py --candidate /tmp/pc-candidate/src/CompiledSynthdefs/PolyComb   # all presets, ~6 min
python3 tools/polycomb/preset_null_test.py --candidate DIR --every 5 --quiet    # every 5th; only what differs or fails
python3 tools/polycomb/preset_null_test.py --candidate DIR --name MOVING --dur 10
python3 tools/polycomb/preset_null_test.py --self-test                   # the harness itself, ~12 min
```

`compile_candidate.py` copies the three Defaults scripts and runs them with the app's bundled sclang in the given
folder: neither the checkout's `CompiledSynthdefs` cache nor the app's installed builds are touched. Any
`*.scsyndef` in the candidate folder replaces the installed build of that name on the candidate side; everything
else (Modulation, MixerPro, the PolyComb builds the folder does not hold) is the installed build on both sides.
The exit status is 1 when a preset differs or scsynth reported a problem (a missing SynthDef or UGen, a failed
command): those are printed, never skipped.

**Presets:** every filled slot of `bin/data/nodeSnapshots/PolyComb/banks/*.json` and every
`nodeSnapshots/PolyComb/Presets/*.json` of the app (`OCEANAUDIO_DATA` names another data folder). `--every N`,
`--offset`, `--name TEXT` select; `--list` lists them.

**What the score does** (read from `scPolyComb.cpp` / `scModulation.cpp`; the same groups, order, bus layout and
creation arguments as `createAll`):

- the snapshot through the node's own recall arithmetic, compiled from its headers (`preset_null_helper.cpp`):
  `pcmigration::controls`, the snapping of `scPolyCombControlSteps.h`, both pitch maps (`scPolyCombPitchMap.h`),
  Scramble's voice order (the same generator and seed);
- the voice: `ModGate`, `ModEnvAr`, `PCPitch`, `PCFm`, each oscillator in use, the filters (`PCFilter` /
  `PCFilterSlopes` / `PCFilterR` by model and type), the resonator (`PCCombR`, or `PCCombTwo` / `PCCombColor` by
  Resonator Model), `PCRingR`, `PCShaper`, `PCAmp` (tremolo), `PCSub`, the spreader (`PolyCombSpread` up to 16
  voices, `PCSpreadWide` above) with the pan placement;
- the shared modulation: the LFOs (`ModLfoX`: model, rates, shape, per-voice phases through a port of the phase
  indexer, Damp), the envelopes (`ModEnv`), every routing cell in use (`ModRoute`: amount rescaled from older
  ranges, polarity), `PCDelta`, the Voice source;
- the effect stages in use: `mixerProComp`, `mixerProEQ`, `PCBlur`, `mixerProEcho` or `PCEchoR`, `mixerProRvb`
  (`--no-fx` leaves them out);
- one note: the snapshot's Voices (`--voices` for a preset that saves none), Pitch 60 (`--note`), every gate
  opened at 0.2 s and closed 2 s before the end (`--release`), 6 s (`--dur`), 120 BPM, 2 channels, Master 0.8.

**Not covered** (stated per run where it applies): controls moved through "Modulate with" stay at their saved
base value (the node moves them from C++); Extra Voices (the pool allocator) renders without the pool; Ramp and
transport-locked LFOs render as free-running LFOs; what the node draws at random (an LFO's seed 0, its Shuffle /
Random phase orders) is a fixed draw here; Ext sources, Global Pitch, audio-rate Gate / Pitch cables, snapshot
morphs and voice-count morphs are not rendered. A preset that is silent in the window (Osc Amp 0 and no Sub, a
long attack) proves nothing and is counted as such. This is a build-against-build test of the SynthDefs: it does
not prove that the score equals what the running app sends, and it does not test the C++.

**Repeatable renders:** scsynth seeds its random generator from the clock, so two runs of the same score differ
(`--no-seed` shows it: most presets no longer null against themselves). A one-block SynthDef seeds it at time 0
(`RandSeed.kr(Impulse.kr(0), seed); FreeSelf.kr(Impulse.kr(0))`) and the instrument is created at 0.05 s.

**`--self-test`** proves the harness: (1) the installed builds against themselves must give 0 on every preset;
(2) a build of `PCCombR` with its output x 0.999 (-0.009 dB), compiled on the spot, must change every audible
preset that feeds the comb. Presets with Osc Amp 0 (only their Sub sounds, which bypasses the comb) are listed
apart: no change in the comb can be heard there.

## Resonator Model: Comb2 and Color

PolycombBox's **Resonator Model** (Resonator tab, Comb section) chooses the comb: `Classic` (PCCombR, PolyComb
1.7's loop, the default and what every older preset keeps), `Comb2` (PCCombTwo) and `Color` (PCCombColor), the two
resonators of the later ensembles as PolycombBetaBox has them (`ReaktorComb2.arExact`, `ReaktorColorComb.arSat`).
Feedback, Mix, Sat Level (Color), the pitch controls and the modulation targets are the existing ones; **Comb
Color** (0..127, the ensemble's knob) and **Comb Shelf** (dB, Comb2) are new. Both models end in the ensemble's
voice Saturator (+-2 out at +-4 in). `resonator_model_test.py` (python3.14, numpy) compares them with
PolycombBetaBox: the SynthDefs against Beta's resonator lines on the same signal, and the two instruments' ring-out
(tooth frequencies, decay per tooth, level) at matching settings:

```sh
python3.14 tools/polycomb/resonator_model_test.py [--candidate DIR]
```

## Pitch editor update

The pitch tab has oscillator and resonator map panels, each with three columns:
scale/sequence, index geometry, and tuning/vibrato. The tuning column groups
Transpose, Fine Tune, Note Snap, Detune and vibrato rate/randomness/amplitude;
the oscillator column also includes Glide. Sound tuning stays editable with
incoming pitches or an inherited resonator map. The generated-note piano roll
remains beneath each map, with MIDI/note labels and the actual range. Windows
narrower than 1320 scaled pixels stack the two map panels.

The Oscillators and Resonator tabs omit the duplicate pitch displays and
Transpose widgets. Existing saved transpose parameters remain compatible.
The resonator has independent per-voice vibrato, defaulting to zero amplitude
for older patches and snapshots. Recompile/reload the `PCCombR1..32` SynthDefs
to use it. The post-filter offers the same independent model, type, cutoff,
resonance and key tracking as the pre-filter. Older sounds inherit the previous
shared filter model and retain zero post-filter key tracking.

The shared Classic LFO morph waveform defines geometry with Skew, Roundness and
PW; shape menus and direction/pattern buttons have been removed. Skew -1 rises,
0 is symmetric, +1 falls; Roundness morphs straight edges through sine to pulse.
Num Waves samples periodic geometry across exactly the active voice count,
without including the next cycle endpoint (12 voices / 3 waves repeats every
4 voices). Cycle Shift adds a whole-index offset on each successive waveform
cycle before the remaining geometry and pitch mapping. It wraps in the active
voice range: 0 keeps exact repeats, +1 moves each repeat up one index, -1 moves
it down. It is publishable on both maps; existing snapshots default to 0.
New seed on gate is an independent, publishable option on each map. A rising
Oceanode/timeline Gate voice chooses a fresh Scatter seed once for that event,
shared across servers; held gates and releases keep it. Existing snapshots
default this option off. Audio-rate Gate cables do not regenerate the C++ map.
The index amplitude also uses the active count, so a one-wave ramp
advances one index per voice. Num Waves repeats geometry; Symmetry folds it; Comb, Group and Scatter alter it.
Pow acts last: normalize the actual final range, apply the logarithmic (+) or
exponential (-) curve, restore the range, then round to integer indices. Pow 0
is neutral. Mirrored shapes keep their symmetry. Only the final piano roll is
shown; mapped voices expand the first incoming pitch as a shared root.
Map Transpose snaps to whole semitones; Fine Tune (formerly Final Shift) is a
continuous -1..+1 semitone adjustment after mapping. Num Waves and Octave Jump
snap to 0.25, and Step to whole degrees, at parameter level for the editor,
published connections and snapshot recall. Older Offset values migrate into
coarse Transpose plus Fine Tune. Harmonic maps support these pitch adjustments too.
With Resonators: own map off, its grey source controls and preview follow the
oscillator map, while the resonator Transpose/Fine Tune stay active. The DSP
follows the oscillator note bus with those offsets, preserving live pitch/glide;
ringmod following Resonators map also follows this effective map.
The index domain is always 0..(active voices - 1), including Scatter. Start,
Symmetry and Group ranges follow the active voice count. The scale library selector is a
registered dropdown: right-click it to Publish to Node GUI. Published scale and
chord selections update the editable notes; manual edits synchronize the choice.
Octave jump independently sets the octave distance between repeats of the scale
in 0.25 steps. Step selects whole degrees; Num Waves moves in 0.25 steps.
Selecting User scale starts with Step 1 and Octave jump 1.
Groups start at index zero, so grouping cannot push the first note below the scale.
Snapshot recall retains saved spacing; missing Octave Jump and Num Waves default to 1.
Ringmod selects External pitch, Oscillators, or Resonators map, then applies
its own Transpose and Ratio. Older snapshots follow Oscillators. Its compact
pitch-vector view shows source bars and nominal carrier dots; hover a voice for
source/carrier note names, MIDI pitches, ratio and frequency. Oscillator sources
include the main transpose. The view adds no audio polling or OSC traffic.

Legacy Shape/Bend fields migrate to Skew/Roundness/PW/Pow on recall, without
rewriting saved files. Earlier curved/mirrored maps can sound different. The migration measurements below were
recorded for that earlier revision, not a guarantee for this integer geometry.

## Earlier model and pitch-map migration

PolyComb now uses only Reaktor's comb and ring modulator. The old model keys are
retained for file compatibility and fixed to 1; the selectors are removed.

User replaces Table: N distinct integer pitch classes (0–11), looked up by
scale degree. Every N degrees adds an octave, so a three-note scale fills
32 voices without adding sliders. Right-click a slider for exact entry; a
piano reference and final-map MIDI/note tooltips are included. User and
Harmonic series share the voice-index pipeline and its shaping controls.
See `tools/polycomb/pitch-map-macro.md` for the extracted reference.

PolyComb's LFO dropdown is Off / Classic / Noise / Random. Off is an exact
manual 0–1 output. Random holds one value per cycle, with Smooth in seconds.
This leaves other nodes' modulation interfaces unchanged. Legacy Smooth and
Jumps are approximations of Random; Jumps' old wrapped hybrid is retired.

All bundled banks are migrated. `model-migration-audit.json` records the
32-voice pitch differences for the 64 old Table maps: average absolute error
about 0.68 semitones, worst individual deviation 12 semitones. Ring modulation
that formerly used a fixed note now tracks the voice via a ratio matched at
MIDI 60. Exact equivalence under note changes cannot be preserved.
Previously saved render reports describe the earlier bank revision.

## Reaktor importer (second version, 2026-12-24)

`import_ensemble.py` was rebuilt on what the exact port of the ensemble (PolycombBetaBox,
`tools/polycombbeta`, `synthdefs/Source/Special/polycombbetabox.scd`) taught about it. Two steps, two modules:

| step | module | what it is |
| --- | --- | --- |
| what the ensemble **plays** | `ensemble_played.py` (+ `ensemble_pitch.py` for the voices' pitches) | Reaktor's fader quantisation, the neutral value of every control a snapshot does not store, the laws of the version of the ensemble that made the preset. It runs the PolycombBetaBox converter's own code and tables (`tools/polycombbeta/convert`), so the two importers agree by construction. |
| those values as **PolyCombBox controls** | `box_map.py` (+ `filter_fit.json`) | law by law, with a list per preset of what this instrument cannot express (`LIMITS`). The resonator is one function, `resonator()`, with one switch (`--resonator-model`). |

```sh
# a file's banks (every snapshot by the version that made it: PolyComb 1.7; 6; 7; 8 .. 10)
python3 tools/polycomb/import_ensemble.py /path/PolyComb_1.7.ens --out tools/polycomb/imported/PolyComb_1.7
python3 tools/polycomb/import_ensemble.py /path/PolyComb_10_espills_quad_24_cristalls.ens \
        --bank SELECTED --bank "Bank 2" --bank 2018 --out tools/polycomb/imported/PolyComb_10
# the same with the node's Resonator Model (Comb2 / Color) for the presets made with those loops
python3 tools/polycomb/import_ensemble.py /path/PolyComb_10_..._cristalls.ens --bank 2018 \
        --resonator-model ensemble --suffix " v2 ensemble" --out tools/polycomb/imported/PolyComb_10
# a live plugin state (REAPER: the track's Reaktor chunk saved as .vstpreset; the .ens gives the controls' names)
python3 tools/polycomb/import_ensemble.py /path/PolyComb_10_..._cristalls.ens \
        --state tools/sandglassdust/presets/13_fx1.vstpreset --name "sandglassdust track 13" --channels 4 \
        --out tools/polycomb/imported/live_states
python3 tools/polycomb/import_ensemble.py /path/PolyComb_16osc_mass.ens --state .../15_fx1.vstpreset \
        --name "MASS" --max-voices 16 --channels 4 --set combkeydraw=0 --out tools/polycomb/imported/live_states
```

Options: `--channels` / `--master` (the node's Channels and Master the levels are set for: its spreader's level
depends on the channel count; default 2 and 0.8), `--velocity` (96: where a preset with an Amp curve has the
ensemble's level), `--bpm` (80: the tempo the 1.7 delay's synced time is resolved for), `--staging post|osc`,
`--set name=value` (a played value for every preset of the run), `--era-d today`, `--suffix`, `--title`,
`--decode-cache DIR`. **Nothing is written over an existing file, and never into an application's `bin/data`**:
installing a bank is a separate decision. Each output folder gets the banks (a snapshot keeps its slot),
`native-controls.json` and `import-report<suffix>.json` (per preset: era, played values, the voices' pitches, level
staging, clipped values, limits, notes).

### What changed, law by law

- **Fader quantisation.** The first importer used the value a fader's position stands for. Reaktor plays the
  value snapped to the fader's step: older faders floor the grid-snapped value, newer ones round
  (`quant.py`, `fader_quant.json`, `fader_quant17.json`). A typical 1.7 preset has 7 .. 13 stored values moved by
  it: FM ratio -13.5 plays -24, BPM* 2.65 plays 2 (the LFO is slower than the knob says), a resonance 0.1157 plays 0.11.
- **Neutral values and versions.** The first importer took the ensemble file's last-saved value for a control a
  snapshot does not store, and read every preset with the structure of the file it came from. Now a missing
  control plays at the neutral value of the version that made the preset, and the laws are that version's: the
  210 presets made with PolyComb 1.7 (all of Bank 2, SELECTED 1-82) are read from the old ensemble's own values
  with the 1.7 laws even when imported from today's file; SELECTED 83-128 (PolyComb 6, 1.7 structure), 44 presets
  of bank 2018 (PolyComb 6 / 7) and the 52 of today's structure each by theirs.
- **A live state** is read record by record (`ensemble_played.state_records`): the same ids and encodings as a
  snapshot, but every control is there, so there is no neutral rule and no era.
- **Pitch.** The first importer froze a nearest-note approximation into a legacy map that the node's migration
  then refitted. Now `ensemble_pitch.notes()` gives every voice's pitch by the ensemble's own law (1.7: Manual /
  Scales / Harmonic with the Scale Fitter's measured tables; later: Mapping + sequencer tables, Scales&Chords 6,
  Sequence 7), and the node gets a pitch map only when its map engine reproduces those notes within 0.005 st
  (`pitchmap.py`); otherwise the notes are written out: Pitch External, Transpose per oscillator (0.25 st steps;
  a straight line of any step through the Voice source), Comb Pitch per resonator (continuous, following the
  oscillator, with the comb map's Transpose at 0: the node adds it to Comb Pitch).
- **Resonator.** Classic model: Feed -> Comb Feedback only for the 1.7 loop; Comb2 gets its LOOP GAIN (the Feed
  table x 0.9995: 0.994 at Feed 0.8) per voice with the loop shelf at the voice's fundamental and a Comb Damp for
  its loop low-pass; Color a Comb Damp. The ensemble's equal-power dry / wet is translated to the Box's linear
  one (`mix_linear`: position and the gain it costs). `--resonator-model ensemble` writes the node's Resonator
  Model instead (1 Comb2, 2 Color: `Comb_Feedback` = Feed, `Comb_Color`, `Comb_Shelf`, `Comb_Mix` as it is).
- **Level.** Osc Amp was "Level / 2". Now: the ensemble divides by the voices after its saturators and pans
  linearly; the Box scales by 1 / sqrt(voices / channels) and pans with equal power. Osc Amp keeps the Box's
  saturator where the ensemble's is (1/2 of the ensemble's level; 2/3 for the 1.7 loop's two saturators; 1 with
  the ensemble resonator models), with the oscillator's own level against the ensemble's (Saw 6.1 dB, Pulse 4.6
  dB under; measured) and per-voice key scaling / Damp2; the rest of the level is a gain after the voice: the EQ
  stage as a flat gain (high shelf at 20 Hz), or the compressor's threshold and make-up when the preset uses them.
- **Filters.** Post Filter Model was left on the plain filter; both are now the "Reaktor" model, and its ladder
  is fitted to the ensemble's Multi/LP 4-Pole (`filter_calibration.py` -> `filter_fit.json`: resonance, level per
  output, and the cutoff warp near the top: pitch 120 needs 128).
- **Envelopes.** The ADSR knobs are time constants: decay / release are 7 x that with curve -7, the attack a
  straight line (the first importer used the knob's seconds with the default curves); Amp curve folded into
  level, sustain and times.
- **LFOs.** Rates from the quantised BPM faders; Random two levels a cycle; the phase spread across the voices is
  Spread itself (the first importer multiplied it by voices / 80); routes are unipolar and in the targets' full
  spans ("@span"), Scale / Offset go into amount and resting value; smoothing and MONO LFO easing are the Box
  LFO's Smooth; LFO 1 on the level is an Amp route around the middle.
- **Effects.** The 1.7 reverb / delay / compressor / EQ / cabinet through `conv_fx17.py` (fitted to the Box's
  stages against Reaktor 1.7), Micro Space through `conv_legacy67.py`.

### Checks

```sh
python3 tools/polycomb/translation_test.py          # the laws, and every imported slot against its report
python3 tools/polycomb/validate_banks.py            # control types / ranges of the imported folders
python3 tools/polycomb/import_check.py --ens17 PolyComb_1.7.ens --ens10 PolyComb_10_..._cristalls.ens   # played values
python3.14 tools/polycomb/import_render_check.py SCRATCH --pair "NEW.json:SELECTED:OLD.json"            # renders
python3.14 tools/polycomb/filter_calibration.py SCRATCH                                                 # refit filter_fit.json
```

`import_check.py`: the 1.7 file as read here against the values the PolycombBetaBox converter was verified with
(39,270 values, 420 tables: 0 differences) and all 352 presets of today's file, played by era, against the
installed polycombBetaBox banks (63,128 values: 0 differences); then stored -> played -> PolyCombBox for a sample
of each version (`imported/import-check.txt`).

`import_render_check.py` renders the same note with PolycombBetaBox (the stand-in for Reaktor), the new import
and the first importer's bank (`box_render.py` emulates the node: its per-voice controls are sent for every
voice, which `validate_banks.render` did not do). Results of 2026-12-24 in `imported/render-check*.txt`:

| what (reference: PolycombBetaBox, same note) | presets | level off, median | within 3 dB | octave bands, median | 8 strongest pitches found |
| --- | ---: | ---: | ---: | ---: | ---: |
| new import, every 5th preset of SELECTED / Bank 2 / 2018 | 72 | 2.5 dB | 45 | 6.2 dB | 292 / 576 |
| first importer's installed banks, the same presets | 61 | 13.9 dB | 5 | 16.2 dB | 145 / 488 |
| new, made with PolyComb 1.7 (era A) | 43 | 1.4 dB | 32 | 5.3 dB | 206 / 344 |
| first importer, era A | 43 | 13.7 dB | 2 | 15.8 dB | 126 / 344 |
| new, SELECTED 83-128 (PolyComb 6, 1.7 structure) | 9 | 1.9 dB | 7 | 9.3 dB | 26 / 72 |
| new, bank 2018 made with PolyComb 6 / 7 | 10 | 3.2 / 2.9 dB | 5 | 6.1 / 6.6 dB | 24 / 80 |
| new, bank 2018, today's structure (era D) | 10 | 5.3 dB | 1 | 8.0 dB | 36 / 80 |
| first importer, era D | 8 | 25.2 dB | 0 | 20.5 dB | 11 / 64 |
| bank 2018 every 3rd, `--resonator-model ensemble` | 32 | 3.2 dB | 15 | 9.3 dB | 112 / 256 |
| bank 2018 every 3rd, classic | 32 | 5.7 dB | 10 | 9.8 dB | 108 / 256 |

Preset by preset the new import is closer in level in 51 of the 61 with an old import (the old one in 9), in
octave bands in 53 (6), in pitches in 42 (9). Beyond 6 dB with the new import: 14 of 72 (among them "harmonics":
silent, a Random LFO through Exp 49; "planck" +19 dB: Gated LFO 1; "riser", "shore2", "VERYLOW 1" +11 dB: sines /
noise into a resonator at Feed near 1, where the level hangs on the exact tuning and the noise's coherence).
Live states (4 channels, note 57 / 64; reference: the state's played values on PolycombBetaBox): track 13 -3.5 dB
(ensemble model -0.9 dB; first importer +22.8 dB), track 14 -10.1 dB (-8.8; first importer +26.4: its two random
LFOs open the filters and the level together), track 15 MASS +10.7 dB (first importer -14.4; its SubOSC level is an
estimate, and the PolyComb 9 modules of that file go through laws read from PolyComb 6 / 7, not verified).

### What PolyCombBox cannot express (the catalogue is `box_map.LIMITS`; counts per import in the report)

- **Voice**: the source's shaper (level translated, not the wave), one noise sequence for all voices, Geiger
  clicks with their regularity, "2 Saws"; RingMod before the filters (the Box's is after the resonator) with the
  oscillator's detune draw; LFO 1 / tremolo on the level BEFORE the resonator; the per-voice saturator after
  POST-CUT (the Box has one saturator, after the resonator's mix, at half the level); POST-CUT "rndm".
- **Resonator (Classic)**: Comb2's pitch-following 2-pole loop filter, shelf and input filter, the Color loop's
  2-pole filter (the ensemble models have them); in every model: the loop one sample longer (PolyComb 6 .. 8), LFO 1
  on the wet level / on the colour, the LFO shares of the mix as shares (they are routes), resonators below 20 Hz.
- **Level**: divide-by-voices (a unison against a spread set needs different levels: set for the preset's pitches
  at rest), the linear panner and its random places, velocity through the Amp curve.
- **Pitch**: oscillators between quarter tones or beyond +-48 st of the played note; pitches drawn at random on
  every note or clock tick, tables stepping with the clock, gliss, "gate trns", MONO LFO on Transpose / Interval
  before the scale, tables with repeated or fractional notes as a map; a voice's oscillator and resonator
  detuned by ONE draw with two amounts; detune drawn again on every note; one vibrato phase for all voices.
- **Modulators**: POLY LFO "AM per voice", Gated, Symmetry / "%" folds, rate random's law, restart by the note,
  the fixed random levels (and so a Random wave through a large Exp), MONO LFO to AM phase / subosc vol, DELTA's
  power and low-pass, FM depth in Hz (and its modulation per voice), SubOSC following the sound's peak.
- **Filters**: the Box's "Reaktor" model is a ladder: fitted, not equal (shape misfit 1 .. 5 dB with resonance).

The first importer's notes below describe the bundled collections of October (no longer in the repository).

## Reaktor collections — static approximations

PolyComb uses the Reaktor PolyComb 1.7 comb for every snapshot, including legacy snapshots.
The classic comb and its model selector have been retired. Saturation level, pitch,
feedback, tone and mix retain their saved values. The 2018 Comb2 remains an
approximation using this Reaktor comb.

296 recovered snapshots are available as 3 banks:

| Source | Banks | Snapshots |
| --- | ---: | ---: |
| PolyComb 1.7 | 2 | 210 |
| PolyComb 9 / 32 OSC, **2018** bank | 1 | 86 |

The POLYCOMB 2025 / 8ch collection is no longer translated or installed (its
Harmony instrument and resonator are not ported); the importer's `--profile 2025`
remains for reference.

These are **candidate translations, not audio-identical recreations**. The user
chose static pitch approximations instead of adding the later pitch-map and
harmony engines. Some source presets therefore become the same static sound;
`equivalent_translation_groups` in each translation audit lists these groups.
Sample-based sounds and other unsupported layers remain incomplete.

## Access

After rebuilding Oceanode, open PolyComb's top **Banks → Bundled collections**
menu. Entries are labelled **(approx.)**. Selecting a collection first saves the
current slots, including empty slots and the active selection, as a bank named
`Before collection - <timestamp>` in the existing bank directory. If the backup
fails, the active library is not replaced. The backup is available through the
normal Load bank menu. Startup does not install a collection or replace slots.

The node finds these read-only JSON files in the addon checkout or in deployed
`Supercollider/SynthdefSources/Defaults/PolyComb/ReaktorSnapshots` assets. The
existing `tools/deploy_synthdef_compiler.sh` copies those source assets for a
standalone deployment. A packaged copy can also live under
`Supercollider/Synthdefs/Defaults/polyComb/ReaktorSnapshots`.

Banks use the existing 128-slot format. Translated collections leave Voices,
Channels, Pitch, BPM and Master under the node's existing settings; native
snapshots can now retain voice counts. Translation assumes **16 voices, MIDI 60 and 120 BPM**;
the 32-voice source is sampled into the native 16 voices. Other voice counts use
the corresponding prefix of each prepared vector. Choose 8 output channels to
audition the 8ch material spatially. Start with a low Master: the measured
candidate banks contain peaks above full scale. No limiter or hidden per-preset
gain normalization has been inserted.

## Approved synth additions

- The original four filter Type indices and their compiled DSP remain intact.
  Appended choices add LP/HP 12/24 dB, 2/4-pole band-pass, asymmetric BL4
  (6 dB HP / 18 dB LP), and 4-pole notch in both filter stages. There is no
  Classic mode. BL4's resonance loop and the later source's 6 dB selections
  remain approximations.
- **Saturate feedback** adds a comb-loop saturation toggle and Sat Level. It
  reuses the existing AnalogFilter UGen's cubic, per-sample feedback comb,
  including positive/negative feedback. Its damping, DC removal, normalization
  and saturation differ from NI's original cell. No block-delay loop was added.
- **Compressor** reuses MixerPro's existing `mixerProComp` SynthDefs. Its Effects
  panel has the transfer curve, live gain-reduction meter, threshold, ratio,
  knee, makeup, auto makeup, attack/release, peak/RMS, detector HPF and mix.
  Controls support snapshots, publishing and timeline automation. Source ratio,
  exponential times and gain are translated; NI's headroom saturation and
  detector/ballistics/stereo-link behavior are not identical.

- **Independent Sub** adds a sine layer in the Oscillators tab, with input-relative
  tuning, level, its own editable ADSR/curves and live envelope display. It sums
  after the main amp and before spatialization/shared FX. Publishing, snapshots
  and automation use the normal node controls. NI uses an audio follower instead;
  this port uses gate ADSR, initialized from the main envelope and source follower
  release. Source 0..16 gain is normalized to 0..1 in the older banks. The later
  signed amplitude and pitch modulation are frozen at their midpoint (amplitude
  magnitude); tremolo, follower input dynamics and sine shaping still differ.

All four additions default off or preserve the original selection when an old
snapshot is recalled. The production recall/morph regression restores the real
MOVING_SAWS values, matrix, source counts and routes after a saturated,
compressed sound with the sub enabled. The original migration audit recorded
**272 compiled PolyComb definitions** byte-identical to its saved baseline.
Subsequent pitch smoothing and morph DSP changes intentionally update some
definitions; that historical hash audit is separate from current source checks.
The live MOVING_SAWS fixture is untouched.
Its SHA-256 is `0650ef23fe5868c2105f059a6b586222e95dc2418da87d6a5cc7176424b25652`.
This is state and DSP-identity verification, not a full live-app waveform null.

`polyCombOptions.scd` supplies the optional filter/comb definitions. Current
pitch, sub, resonator and morph processing also uses `polyCombParts.scd` and
`polyCombExtras.scd`; the audio regression group compiles both before rendering.
Use the matching OceanodeAnalog class and plugin. These source builds update
the addon's ignored cache, not the installed application.

## Fidelity and measurement data

Each version directory contains its bank manifest, native control schema,
source controls, recovered raw records, and translation audit. Recovery retains
**240,681 state records** in total, original names, table payloads where present,
saved global controls and source SHA-256 values. Snapshot IDs are scoped to
instruments; the later importer explicitly prioritizes the main PolyComb
instrument for overlapping IDs. Unsupported and unresolved state is preserved
for further investigation.

Pitch vectors freeze simplified interval/index grids. Dynamic chord/probability
chains, exact NI quantizers, transfer curves, gated/compound LFOs, randomization,
exact sub-follower dynamics, sample layers, cabinet/tube/limiter processing and source EQ/FX
algorithms are not fully recreated. The shared sources and routes approximate
only the supported controls. `clipped` records source values outside native
ranges; a valid native range does not establish sonic equivalence.

The sine/pulse morph-position error in the initial translator is corrected and
verified against rendered native LFO output. Clipped LFO endpoints and static
pitch/filter offsets are fitted explicitly. Asymmetric interior clipping and
power curves still differ.

`render-summary.json` summarizes all three collections. Per-version
`render-measurements.json` and `render-conditions.json` contain the offline
checks per collection. The test uses 16 voices, MIDI 60, full gates, Master 0.8
and 12 seconds per snapshot, measuring the full note/release window as well as
sustained RMS. It is a finite-audio/level check, **not a Reaktor A/B comparison**.
The sub layer is enabled in 98 translated snapshots. Ten presets with a muted
main layer now have an active sub. Seventeen later presets still have neither
main level nor a usable translated sub level; these retain an incomplete warning.
Source modulation/additive sends and unsupported layers may be necessary for
those sounds. Do not invent a base level for saved inactive layers.
Only snapshots with the sub enabled were re-rendered after this addition;
unchanged sub-off snapshots retain their previous measurements. Each version
records that verification scope in its render conditions.
Long pulses can also be silent during that window: lullaby produced audio in a
separate 60-second check. Level peaks and incomplete source layers remain
reasons to treat these collections as drafts.

## Install in OceanAudio

`python3 tools/polycomb/install_banks.py /path/to/OceanAudio/bin/data` installs
all 10 banks into both the regular Load bank menu and Bundled collections. It
also installs the 48 optional PolyComb SynthDefs and MixerPro compressor defs.
The installer verifies every copied file, leaves active snapshot files untouched,
saves a restore bank before the first change, and backs up replaced assets. Use
`--dry-run` to inspect pending changes. Rebuild OceanAudio for the new controls.

## Reproduce

From the addon root:

```sh
python3 tools/polycomb/import_ensemble.py /path/to/PolyComb_1.7.ens --out tools/polycomb/imported/PolyComb_1.7   # see "Reaktor importer" above
python3 tools/polycomb/validate_banks.py
python3 tools/polycomb/translation_test.py
python3 tools/polycomb/options_render_test.py
python3 tools/polycomb/compressor_render_test.py
python3 tools/polycomb/sub_render_test.py
python3 tools/polycomb/moving_saws_test.py
python3 tools/polycomb/bank_loading_test.py
python3 tools/polycomb/voice_rebuild_test.py
python3 tools/polycomb/resonator_vibrato_render_test.py
python3 tools/polycomb/post_filter_test.py
```

Import writes only the recovery directories. Temporary rendering files go under
the system temporary directory and no audio device is opened. Tests that compile
production sources also update the addon's ignored `CompiledSynthdefs` cache.
Tests never edit the installed app's preset library.
