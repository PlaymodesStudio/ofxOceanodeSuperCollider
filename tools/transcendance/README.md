# TRANSCENDANCE reconstruction

Generated package: `output/TRANSCENDANCE`.

The first preset uses the eight surviving channels. The second adds two
WaspBox parts fitted against dry renders from the original Windows engine.
The reconstruction is approximate. See WASP-host.md for the test conditions.

## Piano-roll octave variation

Keys, pad and WASP notes are editable in the existing timeline piano roll.
The pad uses **Rndm → Octave**, chance **2/3**, range **2**, direction **Up**.
This produces equal probabilities of the written pitch, +12 and +24 semitones.
Pitch deviation and mutation drift are off. One piano roll feeds all pad
channels, so each note gets one octave choice shared across channels. The
timeline makes fresh choices on subsequent passes.

Both FL projects store six simultaneous eight-beat notes per pad chord.
The seven chords start on beats 0, 8, 16, 24, 32, 40 and 48. Each note
keeps its octave for two bars. The FL arp time value of 1446 is retained
as a reference only. The piano roll follows the original note lengths.

## Sound and effects

Mixer Pro combines Waves, Keys and Pad, plus Growl and Bass in preset 2.
Use the six timeline Wave Track volume and solo controls for individual samples.
There are no MIDI player nodes. The MIDI exports are archival.
Solo Keys at beats 11 and 43.
The keys use one sine oscillator, raised one octave to match the FL insert.
Pan is set to 0.75 for audibility on both channels. The base cutoff is 36
and the envelope uses the current AnalogBox modulation range.

Crash, GOLEM, Track 53.6, Jovica and Hats use clips from the corresponding
isolated FL mixer exports, including their effects. Amunt uses the raw sample.
Pass --refs with the directory of FL-reference_*.wav exports to regenerate
the clips, or keep the existing waves directory when rebuilding.

The AnalogBox mapping does not yet reproduce independent oscillator phase
offsets and pan exactly. Stereo detune, filter curves, envelope tension and LFO
speed mappings need comparison with an isolated original render. AnalogBox's
voice limit can shorten overlapping long pad release tails.

Mixer Pro runs the tempo-synced echoes, reverbs, EQ, saturation and
compression. The WASP preset uses additional inserts for the recorded mixer automation.
One pad AnalogBox feeds ChorusPro directly. Each oscillator's Ch Detune
sets the full span in cents, distributed evenly around Fine across channels.
The pad uses −11 and +15 cents. A negative span reverses channel order.
Mono and zero detune use one voice bank. Mixer Pro controls levels.

## WaspBox and automation

WaspBox uses a native SuperCollider UGen per voice. The growl has four voices
and the FM bass has eight. Install the OceanodeWasp extension and WaspBox
definitions with a compatible OceanAudio and Timeline build. The optional
local panel reads Supercollider/WaspBox/Back.bmp. No artwork or DLL ships here.

In the piano roll, open Targets → Note handles → Add note handle and select
a writable numeric parameter. Select a handle to edit it in the velocity strip.
Use a vector parameter for independent values on overlapping notes. NoteCut
and NoteRes map FL Mod X and Y to offsets latched on attack. The mapping is
an approximation. The growl also has a free-running filter LFO and envelope.

WASP · Bass FX holds seven lanes for insert 13 across 64 beats. Filter cutoff,
EQ band 4 frequency and pan follow FL pattern events. Four step lanes recreate
the filter, overdrive, phaser and low EQ switches. Pan includes Balance bypass.
The main sweeps occur in the last eight beats. Frequency scales and effect
models differ from FL. External control links are omitted. The master Peak
Controller link to insert 10 EQ is unresolved and has no recorded output.
The insert 10 high-pass remains fixed. No synthetic sweep was added there.

The preview plays four seconds each of the dry growl and FM bass. The original
states are in source/wasp-recovered.json.

## Contents and loading

- `Presets/TRANSCENDANCE/1--TRANSCENDANCE`: surviving arrangement, WASPs omitted.
- `Presets/TRANSCENDANCE/2--TRANSCENDANCE WITH WASP`: recovered WASPs enabled.
- `samples`, `midi`, `patterns`: original samples and editable MIDI exports.
- `nodeSnapshots/AnalogBox/Presets`: keys and pad sound snapshots.
- `Supercollider`: compiled dependencies, metadata and source copies.

Preset asset paths currently point to this package's absolute location. Keep
the package in place when copying its presets into OceanAudio's data directory.
The running app must include the current AnalogBox envelope hold support.
Compiled dependencies belong in its `data/Supercollider/Synthdefs` hierarchy.
The draft has not yet been loaded and auditioned in the full OceanAudio app.

## Rebuild and checks

Use `extract.py` on the survivor ZIP, then `build.py` with the extracted legacy
FLP and an output path. `prepare.py` compiles the generic dependencies using
the bundled sclang and stages native Box dependencies. See each script's CLI.

`check_native.py` recalls generated sounds through production AnalogBox C++.
`check_dsp.py` checks envelope hold/release and preserves legacy ADSRs sample
for sample. `check_timeline.py` uses production timeline persistence and note
evaluation to check the generated chords and octave choices.
`check_detune.py` measures rendered frequencies across four channels,
reversed spread, zero detune and mono.

References: [original WASP manual](https://www.image-line.com/fl-studio-learning/fl-studio-online-manual/html/plugins/Wasp.htm),
[ReWasp](https://github.com/MickeyFLStudio/rewasp),
[PyFLP](https://github.com/demberto/PyFLP),
[DawVert](https://github.com/SatyrDiamond/DawVert).
