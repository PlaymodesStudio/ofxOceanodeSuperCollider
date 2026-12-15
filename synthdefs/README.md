# SynthDef sources

This folder is the source of truth for every SynthDef used by
ofxOceanodeSuperCollider. It replaces `oceanodeSynthdefsNew/NEWEST`, which is
kept only as an archive.

Compiled `.scsyndef` files are not stored here: they live in the app's
`bin/data/Supercollider/Synthdefs/`. Running a script writes into a local
`CompiledSynthdefs/` folder, which is gitignored.

## Layout

| Folder | Contents |
|---|---|
| `Oceanode/` | Shared prelude: `mainDefinitions.scd` (`~synthCreator`, `~useExactSynthCreator`) and the Oceanode pseudo-UGen classes (`oceanodeParameter.sc`, `ugenExtensions.sc`, `oceanodeShare.sc`), which must also be in the SuperCollider extensions folder. |
| `Defaults/` | SynthDefs loaded by the server itself or by nodes with a C++ counterpart. One folder per node, plus `Core/` (output, info, buffer allocation), `Analysis/` (meters, scopes, trackers) and `Recorder/`. Every SynthDef a C++ node asks for by name must be built by a script here. |
| `Effect/` `InOut/` `Mixing/` `Modulation/` `Routing/` `Source/` `Spatial/` `Utilities/` `Compatibility/` | Generic `~synthCreator` synths, mirrored by the same folders under the app's `Synthdefs/`. |
| `OceanodeCode/` | Used by the SC Code node: `captureCode.scd` runs pasted code without a server and describes every SynthDef it builds (`classes/OceanodeCodeSandbox.sc` keeps it away from any real server; compiled only into those runs), `promote.scd` builds a promoted `~synthCreator` source, `examples/` are the node's bundled snippets. The node also runs any `~synthCreator` source here (its own `~synthCreator` builds one SynthDef for the node's N Chan and variables), and Promote writes a refined source back over its original file. |
| `Projects/` | `Projects/<Name>/`: `~synthCreator` synths made for one project (BLOOBS: `Projects/Bloobs/`). Compiled like the generic ones, but an app syncs only the projects ticked in the Sync dialog, listed in its `data/Supercollider/Config/SynthdefProjects.json` (`{"projects": ["Bloobs"]}`). Unticking one keeps what it installed. |
| `WIP/` | Experiments not yet in Oceanode, run from the SuperCollider IDE (see `WIP/README.md`). Not compiled on demand, not deployed. |

## Generic synths (`~synthCreator`)

Each file calls `~synthCreator.value("Name", {|n, vars| ... }, category: ...)`,
where `n` is the channel count. Builds are named `Name<n>.scsyndef`, or
`Name<n>_<v1>_<v2>.scsyndef` for synths that declare variables, and the
unnumbered `Name.scsyndef` + `Name.txarcmeta` carry the node metadata.

To build a single channel count headlessly:

```supercollider
"Oceanode/mainDefinitions.scd".load;   // defines d and the creators
d = "/path/to/output";
~useExactSynthCreator.(23);           // or .(78, [6]) for variables
"Effect/Filter/LPF.scd".load;          // writes LPF/LPF23.scsyndef
```

Oceanode does exactly this when a node asks for a channel count with no
`.scsyndef`: after the user confirms, `scSynthdefCompiler` runs the bundled
`sclang` (see `../sclang/`) on `Oceanode/compileExact.scd` and installs the
result next to the synth's other builds. For an app to do it outside this
checkout, deploy with `tools/deploy_synthdef_compiler.sh <app>/bin/data`.

Every file in these folders must load from a script, not only block by block
in the IDE: separate top-level `( ... )` blocks with `;`.

Name controls by what they are. Global Pitch transposes, quantizes and
detunes every `\pitch`, `\pitcharray` and `\carp` control as a note. A
filter's cutoff or centre frequency in MIDI is `\cutp` (shown as "Cutp"), never
`\pitch`. Control names must be lower case, because Oceanode lower-cases them
before sending. The filters renamed on 2026-10-27 are listed in
`../tools/migrate_filter_cutp.py`, which converts presets and macros.
A note control's audio cable gets Global Pitch inside the synth
(`OceanodeGlobalPitch` in `Oceanode/oceanodeParameter.sc`). Changing that file
changes every synth built with it, but the sync only rebuilds sources that
changed. After editing it, sync each app with "Compile everything again".

### A size of its own: variables

A synth whose size is not the channel count (bands of a filter bank, partials,
speakers) takes it from a variable instead of fixing it in its name:

    ~synthCreator.value("BandPassBank", {|n, variables|
        var numBands = variables[0];
        ...
    }, ..., variables: ["Bands"], variableDimensions: [2048]);

The node shows `Bands` (1..2048) and a count with no build is compiled when it
is asked for (`BandPassBank<n>_<bands>`). The families that had one source per
size became one of these (2026-12-14/15). At the old sizes they sound the
same, sample for sample, so the fixed ones were retired
(`Oceanode/retiredSynthdefs.txt`) and `tools/migrate_variable_size_synths.py`
moves presets to the new names with the size set; run it on a data folder
when its app syncs. Kept, because their installed builds (2025) do not match
the new synth: `BandPassBank32`, `64`, `128` and `MultibandPanaz`; and
`CustomResonator_64_`, which has a curve on levels and send.

| Variable synth | Variable | Replaces |
|---|---|---|
| `BandPassBank` | Bands 1..2048 | `BandPassBank1024` |
| `MonoBandPassBank` | Bands 1..2048 | `MonoBandPassBank6` ... `1200_` |
| `MonoBandPassBankPanX` | Bands 1..2048 | `MonoBandPassBank128PanX`, `256PanX` |
| `AdditiveBank` | Partials 1..2048 | `Additive32_` ... `1200_` |
| `CustomResonator` | Partials 1..1024 | `CustomResonator_8_`, `_16_`, `_32_` |
| `CustomResonatorFreqs` | Partials 1..1024 | `CustomResonator_128` |
| `CustomResonatorPan` | Partials 1..1024 | `CustomResonator256_`, `512_` |
| `CymbalBank` | Resonators 1..1000 | `Cymbal` (at 100) |
| `CymbalResonatorBank` | Resonators 1..1000 | `CymbalResonator` (at 100) |
| `spectralPanner` | Bands 1..256 | `spectralPanner32` |
| `SlinkFilterBank` | Bands 1..256 | `SlinkFilter` (at 32) |
| `MultibandPanazBank` | Bands 1..256 | `MultibandPanaz` (Bands = N Chan) |
| `SpectralDelay` | Bands 1..2048, 512 | `SpectralDelay512` |
| `MonoSpectralDelay` | Bands 1..2048, 512 | `MonoSpectralDelay512` |

#### A default for the variable

A variable starts a new node at 1 unless the synth names another value:

    }, ..., variables: ["Modes"], variableDimensions: [256], variableDefaults: [60]);

The node's parameter then starts at 60, the Sync's mono and stereo builds and
the metadata SynthDef are made at 60, and a preset saved before the synth had
the variable opens at 60 too. So a synth with a fixed count inside can take it
as a variable **without changing its name**, when the default is the count it
had. These did (2026-12-15); each builds the same graph as before at its
default (`tools/synthdef_share/same_at_size.py`):

| Synth | Variable | Default |
|---|---|---|
| `ChebyShaper` | Harmonics 1..256 | 64 |
| `SubharmonicShaper` | Dividers 1..32 | 8 |
| `Choose`, `MetroChoose` | MaxSize 1..256 | 24 |
| `MetroSequentialIndex`, `MetroSequentialPh` | MaxSteps 1..256 | 64 |
| `Quantizer` | MaxValues 1..256 | 32 |
| `FormsLegacy` | Oscillators 1..2048 | 1080 |
| `MetalResonator`, `MetalPercussion` | Modes 1..256 | 60 |
| `SpectralAnalyzer` | Bands 1..128 (also its output channels) | 100 |
| `BasicSampler` | Voices 1..128 | 32 |
| `FDNReverb` | Order 1..6 (2^Order delay lines) | 4 |
| `WoodBlock`, `Gamelan` | Modes 1..12 | 12 |

`tools/migrate_variable_size_synths.py` writes that size into the node files
of existing presets, so they do not depend on the default (an app built before
defaults existed starts the variable at 1). Two things to mind:

- a variable must not be called as one of the synth's controls is shown
  (`partials` shows as Partials: FormsLegacy's variable is Oscillators);
- a control whose name carries the old size keeps it (`harmonics_64`).

`MetalResonator` draws random numbers while it builds (`0.2.rand`), so every
build of it differs: a recompile changes how its presets sound when Harmony is
above 0, as it always did.

#### Multiband processors with any number of bands

The three- and five-band processors have named controls per band and channel
(`lowdrive`, `midgain`), so a version with a band count cannot be the same
synth. These are new, beside the old ones, with one value per band in vector
controls and the bands spread evenly in pitch between `lowfreq` and
`highfreq`:

| Synth | Bands | Same samples at the old size as |
|---|---|---|
| `MultibandDistortionBank` | 1..32, 3 | `MultibandDistortion` (type Tanh), `MultibandHardClip` (Hard) |
| `MultibandDriveBank` | 1..32, 3 | `MultibandDrive` |
| `MultibandCompressorBank` | 1..32, 5 | `MultiBandCompressor` (its crossovers set to the same spread; within rounding) |
| `MultibandSeparatorBank` | 1..32, 3 | `MultibandSeparator` (all bands on one output, 128 channels at most) |

`OTT` stays three bands: its bands have tuned constants of their own.

A variable of 1 must build too: a control of one value is not an array, so
index or reshape it through `.asArray`, and `(2..count)` counts down when
count is 1. Mind the name: a synth called `Additive` would
build `Additive32_2` for 32 channels and 2 partials, which is `Additive32_`'s
stereo build.

## Voice SynthDefs

A `~synthCreator` SynthDef whose source has the line

    OceanodeVoice.mark;

gets a **Voice Mode** switch in its node's inspector
(`src/nodes/synthdefs/scSynthdefVoices.h`). Nothing else changes in the
SynthDef: it has one build per channel count, and nothing of the voices is in
it.

- **Off** (a new node, and every preset saved before): one synth with N Chan
  fixed slots, as any other SynthDef.
- **On**: the node plays the SynthDef's 1-channel build once for every lane of
  its Gate vector that rises. A new note never cuts the one before it, and the
  Gate / Pitch vectors can be any size. The node gains **Pan** (0..1 across
  the N Chan speakers) and **Width** (speakers the note spreads over), read
  per lane when the note starts and kept for that note, and in the inspector
  **Panner PanX** (off: PanAz, a ring where 1 is the first speaker again; on:
  PanX, a line where 1 is the last speaker), **No Panner** (each note,
  unpanned, on the output channel of its lane, for a panner patched after the
  node), **Voices** (the most notes at once) and **Voice End dB** (how far
  under its loudest moment a note counts as over). Speaker k of n is Pan
  (k-1)/n with PanAz and (k-1)/(n-1) with PanX.

What plays the voices is outside the SynthDef. For each note the node sends
one bundle that makes a group: the instrument, playing into a private audio
bus, and after it one shared synth from `Defaults/VoiceOut`
(`OceanodeVoiceOutAz<n>`, `OceanodeVoiceOutX<n>`, `OceanodeVoiceOutNone`). That
synth feeds the instrument's gate through a control bus, a control block
after the note is made, so the gate rises inside the instrument as a fixed
slot's does; lets nothing of the instrument through before that; applies the
gate's level as velocity; places the note; and frees the group when the note
is over or 20 ms after the voice is stolen. The comments of
`Defaults/VoiceOut/voiceOut.scd` and of the node say why each piece is there.

`OceanodeVoice.mark` (`Oceanode/oceanodeParameter.sc`) takes three answers,
which the node reads from the metadata:

- `velocity` (true): the SynthDef only reads its gate as on / off, so as a
  voice it gets 0 or 1 and the gate's level is its velocity, applied after it.
  `false` for a SynthDef that uses the gate's level itself (FMDrum, WarDrums,
  MarimbaPro, Twanger, the pianos) or whose gate is an integer trigger.
- `floor` (0.001): the default of Voice End dB. Higher for a SynthDef that
  keeps a noise under its notes (Cymbal, Gamelan 0.01; Celesta, WarDrums
  0.02), or its voices never end.
- `rest`: the control whose value the SynthDef puts out when it is not
  sounding, if not 0 (Wavelet's `\min`).
- `envelope` (false): `true` for a SynthDef with no gate, a continuous sound
  (Analog). See "SynthDefs without a gate" below.

A SynthDef is fit for a mark when it has a gate (named `gate`, `trigger`,
`trig` or `trigg`), plays a note for it, falls silent afterwards, and can be
made with its gate at 0 (MdaPiano cannot: `mdapiano.scd` gives it a silent
first note). A continuous sound with no gate takes the `envelope` mark
instead. In Voice Mode Gate and Pitch take Oceanode values and timeline notes,
not audio cables.

**SynthDefs without a gate** (`OceanodeVoice.mark(envelope: true)`): with
Voice Mode on, the node itself has **Gate**, **Attack**, **Decay**,
**Sustain** and **Release** (vectors, a value per lane; named `Env ...` if the
SynthDef has a parameter of that name). A note is then three synths in its
group: the SynthDef's 1-channel build, `OceanodeVoiceEnv` (in
`Defaults/VoiceOut`: the envelope, on the instrument's private bus, reading
the gate bus in the instrument's place), and VoiceOut, which applies the
gate's level as velocity and frees the note once the release is over. The
envelope shapes the level only. A voice gets its lane's value of every
parameter, so a level parameter that defaults to 0 (Analog's Levels) has to be
turned up. The SynthDef's audio inputs read the first channel of what is
patched to them, or silence. Voice Mode off, nothing of this exists: the node
and the builds are what they were.
`tools/synthdef_voices_test/envelope_voice_test.py` plays these the way the
node does; with `--installed` it also compares each marked 1-channel build
with the one installed in the app.

Marked this way (2026-12-11, every Source SynthDef without a gate that a voice
can play): AliasingSynth, Analog, Blit, Bow, BowedCrystal, Brass, BrushedCymbal,
BuzzBass, Chaotic, CheapImpulse, CheapPulse, CheapSaw, CheapSin, CheapTri,
crax, CristalBaschet, CymbalPad, DualFeedback, DWGClarinet, DWGFlute, FbDrone,
FbDroneMod, FeedbackOsc, FFTStretch, FFTStretchRate, Flute, FluteB, FM2op,
FMFeedback, FMFormant, FMPulsar, Formants, Geiger, Gendy, GutterSynth,
HardSync, HardSyncBLPulse, HardSyncBLSaw, HardSyncPulse, IkedaBass, Kontour,
Lissajous, MorphOSC, Noise, PaulStretch, Perlin, PMod, PMOs, Pulsar, Pulsar_B,
PulseTrain, Recursive, SamplerStretch, SawOS, SigmoidOSC, SimpleImpulse,
SimplePulse, SimpleSaw, SimpleSine, SinOs, SinReset, SquareOS, Squine,
SuperPulse, SuperSaw, SyncSaw, TriOs, VectorSynth, VectorSynthB, Woodwind,
WTSynth.

Not marked, and why: the Additive family, DynKlang, FormsLegacy,
InterferenceRhythm and Vectory have array parameters (a value per partial or
step; a voice takes one value per lane); PhasorSampler only plays what an
audio phasor patched to it reads; Feedback is an effect; RadioStation is a
stream. The mark is read from a SynthDef's metadata (`Name.scsyndef` /
`.txarcmeta`), so marking one needs no build installed again: the builds old
presets play stay the files they were.

`tools/synthdef_voices_test/voice_out_test.py` plays every marked SynthDef
with the messages the node sends, on the app's own scsynth, and compares a
voice with a fixed slot's note; `engine_test.cpp` tests which note starts,
stops and is stolen (`scVoiceEngine.h`).

**Marking an existing SynthDef** (the user's rule, 2026-12-10: old presets
must sound exactly the same; the two pianos are the agreed exception): the
mark adds controls and nothing else, so the build is the old graph. An integer
gate may become a float (`"vi"` to `"vf"`: the units are metadata) so that its
level can be the velocity; an integer trigger stays one, because a bang into
an integer input is a pulse. Compare the new build with the one installed in
the app at every installed channel count before replacing it: an installed
build can be older than its source.

**Voice Allocator** (`src/nodes/sequencing/scVoiceAllocator.h`, node "Voice
Allocator" in SuperCollider/Sequencing) is the other way to voices, for a
patch of several nodes that plays its notes in fixed slots: a macro with an
oscillator, a filter and an envelope per channel. It takes Gate / Pitch / Pan
/ Aux of any number of lanes and puts them out on Voices slots (set it to the
patch's N Chan), each new note on the slot that has been free the longest, so
releases ring on. Nothing is freed: every slot keeps running.
`tools/synthdef_voices_test/allocator_test.cpp` tests its engine.

History: until 2026-12-10 each of these SynthDefs had three builds (fixed
slots, voices with PanAz, voices with PanX) chosen by a `Voice` variable, with
the panner and the note's end compiled into the voice builds. The user wanted
one build and a panner outside it, and a no-panner output for custom panners.

Marked so far (2026-12-10): Kickdrumb, Kick808, Kickdrumc, KickBestia,
KickDrum, Tom808, Crash, Cymbal, CymbalB, Cymbal808, OpenHihat808, Hat808,
Hihat, Snare, Snare808, RealisticSnare, Clap, Clap808, Rimshot808, Claves808,
Cowbell808, Maracas808, FMDrum, FMPerc, FMPercRnd, AbstractDrum, WarDrums,
FrameDrum, Tabla, JunkPerc, StoneModel, Rhodes, Celesta, Kalimba, SteelDrum,
Handpan, Gamelan, GongAgeng, GlassPercussion, PrayerBell, MarimbaPro, Twanger,
KarplusPluck, Pluck, Sitar, OneShotSampler, Click, BubbleA, BubbleB, FMGrain,
Wavelet, OteyPiano, MDAPiano.

Marked on 2026-12-11: TB303, Frumbo, ReeseBass, FlutePro, FartBox, Marimba,
Mallet, Membrane, MetalPlate, MetalPercussion, TempleBlock, WoodBlock,
GrainSampler.
- Marimba, Mallet, TempleBlock, WoodBlock, MetalPlate, MetalPercussion and
  Membrane also have an audio input and a drone: as voices only their
  triggered mode makes sense. A voice gets no input, and a drone never ends
  (it stays until its voice is stolen). Membrane's default Behavior is
  Continuous: choose Percussive for voices.
- TB303 and Marimba read their trigger as a level (`"vf"`, through
  `OceanodeLevelGate` in `Oceanode/oceanodeParameter.sc`): it scales TB303's
  output and the strength of Marimba's mallet. They used to take only a
  trigger above 0.5. A trigger of 1 plays on the same samples as before (null
  against the previous builds: 0 for Marimba, 6e-10 for TB303), because the
  helper sees any ramp half way up, as `> 0.5` saw a ramp to 1. Marimba's
  limiter still caps a loud hit, so at full Levels half a trigger is more
  than half as loud. TB303 is installed at all 16 channel counts (its older
  builds differed only in Global Pitch code); Marimba's 3 to 16 channel
  builds were a graph of March 2025 (`amp`, not `levels`) and were built
  again from the source on 2026-12-11 at the user's request, so old Marimba
  presets at those channel counts can sound different.
- Installed by hand in OceanAudio: the metadata and the 1 and 2 channel
  builds (what a sync builds), which differ from the ones before only in the
  Global Pitch code of a pitch cable. The 3 to 16 channel builds were left as
  they were: Voice Mode only plays the 1-channel build. Some of those are
  older than their sources: TempleBlock, MetalPercussion and MetalPlate at 3
  to 16 channels still have a control called `amp` where the source has
  `levels` (MetalPlate also lacks its input), so there the node's Levels does
  nothing until they are compiled again.
- Left unmarked on purpose: Bells (a drone, its gate only mutes),
  BasicSampler (32 players of its own behind a Poly switch: a voice of it
  would be 32 players; OneShotSampler is the one for voices), the looping
  samplers (SamplerJump, SamplerSync, CrossLooper, BreakSampler: no end),
  effects and modulation sources.

What comparing them with the builds installed in OceanAudio found, for
whoever marks the next ones:
- An installed build can be older than the shared classes. Compiled with the
  `oceanodeParameter.sc` of its day (git 748016b before Global Pitch, 53cced7
  with its first version) the source of Tabla, SteelDrum, GlassPercussion,
  GongAgeng, FrameDrum, PrayerBell, Pluck, Sitar and OneShotSampler gives the
  installed builds line for line: only the Global Pitch code of a pitch cable
  differs. The kicks, Rhodes and AbstractDrum are the same case (render
  difference of zero). In OceanAudio the 1 and 2 channel builds were from
  2026-10-28, 3 to 16 mostly from March 2025 or 2026-10-07.
- Snare's source had lost its noise attack control, the third stage of its
  pitch sweep and its noise level, and compiled to a short blip: it was
  rebuilt from the installed builds and compiles to them exactly.
- Level curves: Clap, Clap808, Celesta, Kalimba, Handpan, Gamelan and
  KarplusPluck had a curve on their level in older builds that the sources
  dropped (Handpan and Gamelan also renamed `amp` to `levels`). The user chose
  linear for all of them (2026-12-10): below full level they are louder than
  the builds of March 2025 were (about 12 dB at 0.5).
- Snare808's `hp` is newer than most of its installed builds, which filtered
  at a fixed 1000 Hz: the same sound at the default.
- Two faults every build had had were put right, at the user's choice also for
  old presets: KickBestia's envelopes got audio-rate decay times and misread
  them (first hit silent, later hits a blip): they get `A2K.kr` of them.
  FrameDrum's exciter envelope, triggered by a one-sample pulse, settles at
  0.0004 and that noise kept the resonators ringing for good: the exciter is
  multiplied by `exciter > 0.001`. Rendering FrameDrum at 16 channels offline
  needs `-w 16384` (the app's setting), or the synth silently does not start.
- What a SynthDef does when it is made, before any gate, differs between a
  long-lived fixed slot and a voice. Cymbal's and BubbleB's first hit after
  the synth is made is far louder than later ones (resonators not yet tuned;
  a tube charged with noise): voices land in between. Wavelet plays one
  wavelet by itself when made: VoiceOut lets nothing through before the gate.
- PrayerBell takes its strike from the gate's first samples: a voice whose
  gate is already up when it is made plays it about 36 dB too loud. That is
  why VoiceOut feeds the gate a block late. At a low pitch its bell rings for
  a minute, and so does its voice.
- Twanger's output is mono whatever N Chan is in fixed slots (N Chan is its
  number of notes); as voices N Chan is the number of speakers the notes are
  placed on, so 1 keeps it mono for TwangerFX.
- OneShotSampler's `bufnum` is an ordinary integer parameter and FMGrain's
  envelope buffer a `"buffer"` one: each voice takes its lane's value of
  either.

A file whose first line is `// @oceanode-no-autocompile` must not be rebuilt
for new channel counts (no source carries it now: `oteypiano.scd` did until
2026-12-10, when it was rewritten to match its shipped binaries).

## Sharing identical UGens (`OceanodeShare`)

sclang builds one UGen for every expression it meets. A product written inside
a loop over channels or bands becomes one multiplier per turn of the loop, all
fed the same inputs and all putting out the same signal: the server stores and
runs every copy. A SynthDef whose source has the line

    OceanodeShare.mark;

is cleaned once it is built (`Oceanode/oceanodeShare.sc`): UGens of the same
kind, rate and inputs become one, and UGens nothing reads are dropped. Only
UGens whose output depends on nothing but their inputs take part (arithmetic,
filters, delays, plain oscillators: the list is in the class), never a random
one, one that reads or writes a bus or a buffer, or a demand-rate one. The
output is the same, sample for sample; the build is smaller and cheaper to run
(PhysicalBoxSpace16: 10788 UGens to 1393).

- `~synthCreator` runs the pass on every build of a marked source. Put the
  line last in the function, before `}, description:`.
- A Defaults script calls it on the SynthDef itself:
  `SynthDef(...).oceanodeShare(true).writeDefFile(dir)`. Without `true` it
  only acts when something in the graph marked it (`OceanodeMicroSpace` does).
- The mark changes nothing in the controls, so presets and metadata stay as
  they are. An unmarked source builds byte for byte as before.
- Hoisting by hand what does not depend on the loop (`cymbalResonator.scd`,
  `wavescope3.scd`, `metroChoose.scd`) also makes sclang
  build faster; the mark is for sources where that would cost their clarity.
- The pass can decline. scsynth gives a UGen's output the buffer of an input
  that this UGen is the last to read, and a few UGens read an input again
  after they began writing: `EnvGen.ar` with audio-rate inputs, and
  `BLowPass`, `BHiPass`, `BBandPass`, `BAllPass`, `BPeakEQ`, `BLowShelf`,
  `BHiShelf` with audio-rate parameters. Sharing a signal changes who reads it
  last, so such a UGen could sound different. The pass therefore works out,
  for every audio UGen it does not merge, which inputs die at it before and
  after; if any differs it leaves the build exactly as sclang made it and
  posts `OceanodeShare: <name> left as built`. This holds for every channel
  count, the ones compiled on demand included. (`woodblock.scd`,
  `cymbal808.scd`, `hat808.scd`, `openhihat808.scd` and the RhythmBox tracks
  are declined at every size, so they carry no mark.)
- The classes the pass merges each gave the same samples whichever input
  their output shared a buffer with (`tools/synthdef_share/alias_test.py`;
  its notes list the few input slots it could not set up). Run it before
  adding a class to the list: that is how the B* filters were kept out.
- `tools/synthdef_share/equivalence.py` checks a source from outside: it
  builds it from git HEAD and from the working tree and proves the two graphs
  equal (same random, bus, buffer and demand-rate UGens in the same order
  with the same inputs, same buffer sharing for the UGens that are not
  merged). `nulltest.py` renders two builds in `scsynth -N` and compares the
  samples.
- Marking a source makes the next sync rebuild it with today's prelude. Where
  the installed build is older than a change in `oceanodeParameter.sc`, a
  build of the unmarked source may already differ from the installed one
  (`nulltest.py <installed> <base build>` tells). ChannelRouter, Crossover,
  PhaserC, HardSyncBLSaw, HardSyncBLPulse, ShimmerReverb and
  ShimmerReverb_Feed were in that case on 2026-12-14 (installed builds of
  2025); they were marked that day once it was accepted that they change.
- A source that calls `.rand` and the like while it builds makes a different
  SynthDef every time (`metalResonator.scd`): leave it alone, or seed it.
- To run a marked source from the SuperCollider IDE, `oceanodeShare.sc` must
  be in the extensions folder with the other Oceanode classes.

## Faster builds (`Oceanode/SystemOverwrites`)

Two methods of sclang's class library took time that grows with the square of
a SynthDef's size. The files in `Oceanode/SystemOverwrites/` replace them with
versions that write the same SynthDef, byte for byte:

- `fastTopoSort.sc` (`UGen:initTopoSort`): every UGen was made to wait for
  every FFT, IFFT, PackFFT or LocalBuf made before it; waiting for the last
  one is enough. SpectralMorph for 16 channels: 130 s to 17 s.
- `fastReplaceUGen.sc` (`SynthDef:replaceUGen`): each `a * b + c` turned into
  a MulAdd walked every UGen of the SynthDef to find who read the product; an
  index of who reads what is kept instead. MetalResonator: 14 s to 1.7 s.

All 462 `~synthCreator` sources, three builds each: 355 s to 114 s, 1770
files identical. `tools/synthdef_share/compiler_test.py` runs that comparison
(with a check, inside the faster `replaceUGen`, that its index missed
nothing): run it after touching those files or changing the bundled sclang.
They are for the class library bundled in `../sclang/` (3.14-dev); with
another sclang, run the test first.

## Syncing an app ("Sync with SynthDefs Git")

The SuperCollider menu's **Sync with SynthDefs Git...** (`src/synthdefs/scSynthdefSync.*`)
brings an app's `data/Supercollider/` up to date with a branch of this
repository on GitHub, or with this checkout. No git or GitHub account is needed.
It downloads what changed of `synthdefs/` (into `SynthdefSources/`), `sclang/`
and our own UGens in `ugens/` (into `Extensions/`), plus the third-party UGens
published with `tools/publish_sc_extensions.py`. Then it compiles, with the
bundled sclang and `Oceanode/syncCompile.scd`, only what the app does not
have: sources it downloaded (new or changed) and synths whose SynthDefs are
missing. "Compile everything again" rebuilds all of them:

- `~synthCreator` synths: the metadata SynthDef plus the mono and stereo builds. When a
  synth changed, its other installed builds are retired; any channel count is
  compiled on demand when a node asks for it.
- `Defaults/` scripts: run whole. A `~synthCreator` source under `Defaults/`
  (FM7) builds every channel count of `mainDefinitions.scd`.

Defaults are installed in the app's `Synthdefs/Defaults/<source folder>/`; any
other copy of the same file, and anything under `Synthdefs/Defaults/` that no
source builds, moves to `data/Supercollider/_retired_synthdefs/`. What it did is
recorded in `data/Supercollider/Config/SynthdefSync.json`.

The same sync installs the shared presets and snapshot banks of `../presets/`
(see `presets/README.md`).

A synth that is removed or renamed goes in `Oceanode/retiredSynthdefs.txt`:
the sync then retires its installed builds too. Presets using a renamed synth
are migrated with a script (`tools/migrate_synth_renames.py` for the renames
of 2026-10-20: Pulsar2, CircularBufferFFT2, RLPF4, RHPF4).

So a Defaults script must run on its own: choose its output folder with the
`nowExecutingPath` header (`d = <script folder>/CompiledSynthdefs`) and write
into a subfolder of `d`; a single `( var ... )` block has no `;` after it.

## Rebuilding default SynthDefs

The simplest way is the sync above, from "This addon checkout". By hand: run
the script in SuperCollider; it writes `.scsyndef` files under a nearby
`CompiledSynthdefs/` folder. Copy the resulting SynthDef folders into the app's
`bin/data/Supercollider/Synthdefs/Defaults/` and reload the server. In particular,
changes to `Recorder/recbuffhold.scd`, `Recorder/multirecbuf.scd`,
`Core/bufalloc.scd`, and `Analysis/beattracker.scd` require new binaries; C++
changes alone do not update the server's loaded definitions.

## Rebuilt sources

`Analysis/pitchtracker.scd`, `Analysis/bufferscope.scd` (`bufferscopeSpread1_*`),
`Core/info.scd` (`Info1`..`Info100`) and `Recorder/recbuf.scd` were rebuilt in
October 2026 from the shipped binaries, whose sources were lost; they compile to
the same bytes. Older versions of the output SynthDef are in
`WIP/Core/outputVariants.scd`.

## Mutable Instruments (mi-UGens)

`Source/Mutable/` (MiPlaits, MiBraids, MiElements, MiOmi), `Effect/Mutable/`
(MiClouds, MiVerb, MiMu, MiWarps) and `Modulation/Mutable/` (MiTides, MiGrids)
wrap Volker Böhm's mi-UGens (github.com/v7b1/mi-UGens, third-party: every
machine needs them in its SuperCollider Extensions). MiRings is older, in
`Effect/Resonators/`. MiRipples is not wrapped: the installed package has its
class but no `MiRipples.scx`.

- Sources take a Gate as a level (velocity) and are Voice Mode marked. Plaits'
  own LPG strike needs its Level input unpatched, which a SynthDef control never
  is, so the envelope that opens the LPG is made in the SynthDef (LPG Mode
  Strike / Gate / Drone). Braids has no envelope: Env Mode does the same.
- Stereo UGens (Elements, Omi, Clouds, Verb) give channel k their output k % 2.
- Tides and Grids are one instance each, their outputs going round the channels
  (Grids: 1-3 kick / snare / hi-hat gates, 4-6 accents).
- MiWarps puts out NaNs and spikes in its first 2 ms; the SynthDef mutes them.

`tools/mutable/render_test.py` compiles and renders each at 1 and 4 channels;
`tools/mutable/make_demo_preset.py` writes an OceanAudio preset with all of them
into one SC Mixer Pro.
