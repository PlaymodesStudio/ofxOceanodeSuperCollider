# TRANSCENDANCE reconstruction

Generated package: `output/TRANSCENDANCE`.

The first preset uses the eight surviving channels. The second adds four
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
and the FM bass has eight. WASP #3 and #4 share the growl's sound and FL
insert 10, each with its own phaser, high-pass and Mixer Pro strip. Both were
disabled in the saved channel rack. The MP3 is 15-20 dB stronger at 92.5 Hz
on #3's long F#1 notes (beats 10.5 and 42.5) than at the same beats of the
other bars, so #3 sounds. #4 is the growl around second 2 of the MP3 and sounds too. Install the OceanodeWasp extension and WaspBox
definitions with a compatible OceanAudio and Timeline build. The optional
local panel reads Supercollider/WaspBox/Back.bmp. No artwork or DLL ships here.

In the piano roll, open Targets → Note handles → Add note handle and select
a writable numeric parameter. Each handle gets its own strip above VEL.
Use a vector parameter for independent values on overlapping notes. NoteCut
and NoteRes map FL Mod X and Y to offsets latched on attack. The original
engine reports support for both voice levels and adds 512 cutoff steps per
unit of FCut, the same as WaspBox (probe host with FCut on a static state).
FL passes a note's Mod X and Mod Y as voice levels in -1..1 with 0 neutral,
so the FLP's byte is used as (value-128)/128: the project's own values at
full depth. The dry LFO depth already matched the engine, so Lfo 1 amount
stays at the recovered 26. The growl's PhaserPro sweep has not been compared with FL's phaser. The growl also has a free-running filter LFO and envelope.

WASP · Bass FX holds seven lanes for insert 13 across 64 beats. Filter cutoff,
EQ band 4 frequency and pan follow FL pattern events. Four step lanes recreate
the filter, overdrive, phaser and low EQ switches. Pan includes Balance bypass.
The main sweeps occur in the last eight beats. Frequency scales and effect
models differ from FL. External (MIDI) control links are omitted.

FL insert 10 carries WASP #2, #3 and #4: mda Combo (D.I. model, drive 0),
Predatohm "Light distortion", Fruity Phaser at 73 %, mda Combo, Fruity Filter
(high pass), Parametric EQ at 59 %, Compressor, Delay 2. MultibandDrive
stands in for Predatohm. The EQ's band 4 (+9.2 dB) frequency is linked to the
master Peak Controller "mostruo": peak follower plus a random LFO (base 0.21,
depth 0.75, about 0.42 s). WASP · Growl FX holds that random sweep as steps
on each part's PeakFilter. The follower part is not modelled. The pad's own
Peak Controller to Fruity Filter cutoff link (insert 17) is not built yet,
nor is "cut itself" (cut groups) on the four WASP channels.

The preview plays four seconds each of the dry growl and FM bass. The original
states are in source/wasp-recovered.json.

## Into an existing preset

integrate_202.py adds the growl, WASP #4 and the FM bass to a preset that is
already there (GENERATIVE_MUSIC/202--TRANSCENDANCE), keeping its own nodes.
The growl and #4 play one voice each, as FL's cut itself does. The Peak
Controller sweeps are nodes on the canvas: Phasor, Random Generator, Ranger,
then the filter's Cutp. Phasor Div is the period in beats and an estimate.
The bass is its notes only, without per-note cutoff or resonance handles,
stereo with its eight voices spread from left to right: the insert's effects and recorded automation are left out on request. The preset's own pad is not touched:
the FL pad's Peak Controller link to its filter is left out on purpose.
check_202.py loads the result through the timeline model.

macros_202.py then wraps each WASP part in a local macro with one audio
output: the WaspBox, its effects and, for the growl parts, their Phasor,
Random Generator and Ranger, which follow the transport with one value a
beat and share a seed. The root timeline reaches the WaspBox inside as
"Macro N::SC_WaspBox*_k/Pitch". It also adds FL channel 1 (Toxic2) as a
piano track on a SteamPipeBox left at its defaults.

add_wasp3_202.py adds WASP #3 as a fourth macro, track and strip, and sums
the bass to one centred channel. The growl macros have no phaser: it was
taken out on request.

WaspBox has two counts since then: N Chan is the piano voices, Channels the
outputs, with each voice's two dual voices on the even and the odd outputs
(WaspVoice has two outputs; their sum is what it was). stereo_202.py sets
Channels 2 in the macros and takes the NtoM nodes out. The bass, whose dual
voices are detuned, is wide that way; the growl sound's pair is in unison,
so its two outputs carry the same signal.

WASP #3 has four slide notes in the FLP (flag 8), seven once arranged, which
arrange() in build.py skips. Each glides the sounding note to its pitch and
Mod X over its length: F#1 to F1 on the long notes, and cutoff sweeps on three
notes of the last bar. The timeline piano roll has slide notes for this
(ofxOceanodeTimeline: a note's "slide", key G in the roll), WaspVoice follows
NoteCut and NoteRes while the key is down, and slides_202.py puts the FLP's
slides into the preset's rolls. check_slide.py tests the glide.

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
