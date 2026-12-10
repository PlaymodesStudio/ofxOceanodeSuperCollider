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
| `Oceanode/` | Shared prelude: `mainDefinitions.scd` (`~synthCreator`, `~useExactSynthCreator`) and the Oceanode pseudo-UGen classes (`oceanodeParameter.sc`, `ugenExtensions.sc`), which must also be in the SuperCollider extensions folder. |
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

## Voice SynthDefs

A `~synthCreator` SynthDef with a variable called `Voice` (dimension 3) and a
control of `"voice"` units gets a **Voice Mode** switch in its node's
inspector (`src/nodes/synthdefs/scSynthdefVoices.h`). The variable is not
shown as a parameter: the switch is it.

- **Off** (a new node, and every preset saved before): build `<Name><n>_1`,
  one synth with N Chan fixed slots, as any other SynthDef.
- **On**: build `<Name><n>_2` (PanAz) or `<Name><n>_3` (PanX). The node starts one synth for every lane of its
  Gate vector that rises, and each synth frees itself when its note is over:
  a new note never cuts the one before it, and the Gate / Pitch vectors can be
  any size. The node gains **Pan** (0..1 across the N Chan speakers) and
  **Width** (speakers the note spreads over), read per lane when the note
  starts and kept for that note, and in the inspector **Panner PanX** (off:
  PanAz, a ring where 1 is the first speaker again; on: PanX, a line where 1
  is the last speaker) and **Voices** (the most notes at once). Speaker k of
  n is Pan (k-1)/n with PanAz and (k-1)/(n-1) with PanX.

`Source/PhysicalModelling/oteypiano.scd` and `mdapiano.scd` are the examples.
Each build is a graph of its own, chosen at compile time from the variable
(`variables[0]`): scsynth computes every UGen of a graph whether it is used
or not, so nothing of the voices may be in build 1, and a voice has one
panner, not both behind a Select. Builds 2 and 3 must:

- declare `\voicefree.kr(0, spec: ControlSpec(0, 1, default: 0, units: "voice"))`
  (in both builds: the metadata is made from build 1);
- play one note and free itself (`FreeSelf`) when it is over. Not `Done.kr`
  of an envelope that has not started: that counts as done;
- read `\gate` as a level, the note's velocity: 0 releases the note, a value
  below 0 ends it in a few milliseconds (a stolen voice);
- pan its note over the n channels from `\voicepan.kr(0)` and
  `\voicewidth.kr(2)`, with PanAz (build 2: position `pan * 2`, orientation
  0) or PanX (build 3). These have no spec, so they are not parameters of
  the SynthDef;
- take values that arrive at the same instant as its creation as the note's.
  A UGen that reads its pitch once, when the gate rises, gets the gate one
  control block late (`DelayN.kr(gate, 0.1, ControlDur.ir)`);
- never hand a UGen a state it cannot start from. A voice is made with its
  gate still at 0 (the delay above), in memory other synths have just used.
  MdaPiano sets itself up only when a gate rises and took scsynth down when
  made with gate 0: `mdapiano.scd` gives it a silent first note whose gate
  is built on a constant, because what a UGen or a trigger control puts out
  while the synth is made differs between versions of scsynth. Check a new
  voice SynthDef with `tools/synthdef_voices_test/fresh_synth_test.py`, which
  runs both the installed scsynth and the one OceanAudio ships.

**Converting an existing SynthDef** (the user's rule, 2026-12-10: old presets
must sound exactly the same and cost the same; the two pianos are the agreed
exception): build 1 is the old graph with nothing added. Same parameter
names, defaults and ranges, parameters that take an audio cable keep taking
one, no gate delay. Prove it with a null test: render the previous build and
the new build 1 with the same notes and require a zero difference. A preset
migration script is the fallback only where a change cannot be avoided.

`OceanodeVoice` (`Oceanode/oceanodeParameter.sc`) does the conversion with
four edits to the source: the function takes `|numChannels, variables|` and
starts with `var voice = OceanodeVoice(numChannels, variables), n = voice.n;`,
the gate parameter goes through `voice.gate(...)`, the signal handed to
`Out.ar` through `voice.out(...)`, and the creator gets `variables: ["Voice"],
variableDimensions: [3]`. In build 1 both hand back what they are given and
only the `\voicefree` control is added; in builds 2 and 3 the SynthDef is
built for one channel, its gate arrives a control block late, and `out` pans
the note, frees the synth once it has stayed 60 dB under its own loudest
moment for half a second, and ends a stolen voice. An integer gate becomes a
float (`"vi"` to `"vf"`: the units are metadata, the graph of build 1 does
not change) and goes through `voice.gate(..., true)`: in Voice Mode the
SynthDef still gets 0 or 1 and the level the gate rose to is the note's
velocity, on top of the SynthDef's own `amp` or `levels`. Not for a SynthDef
that reads the gate's level itself (FMDrum). In fixed slots a gate between 0
and 1 is not a velocity: Kick808 switches its pitch sweep with it.
Converted so far (2026-12-10): Kickdrumb, Kick808, Kickdrumc, Tom808, Crash,
Cymbal, CymbalB, Cymbal808, OpenHihat808, Hat808, Hihat, Snare, Snare808,
RealisticSnare, Clap, Clap808, Rimshot808, Claves808, Cowbell808, Maracas808,
FMDrum, FMPerc, FMPercRnd, AbstractDrum, StoneModel, Tabla, SteelDrum,
GlassPercussion, GongAgeng, Celesta, Kalimba, Handpan, Gamelan, Rhodes,
KickBestia, FrameDrum, KickDrum, JunkPerc, PrayerBell, KarplusPluck, Pluck,
Sitar, WarDrums, MarimbaPro, Twanger, OneShotSampler, Click, BubbleA,
BubbleB, FMGrain, Wavelet. Each
build 1 was compared, at every
installed channel count, with the build installed in OceanAudio.

What the comparison found, for whoever does the next ones:
- An installed build can be older than the shared classes. Compiled with the
  `oceanodeParameter.sc` of its day (git 748016b before Global Pitch, 53cced7
  with its first version) the source of Tabla, SteelDrum, GlassPercussion,
  GongAgeng and FrameDrum gives the installed builds line for line: only the
  Global Pitch code of a pitch cable differs. The kicks, Rhodes and
  AbstractDrum are the same case (render difference of zero).
- Three sources had lost something the installed builds have, and were put
  right from the builds: Snare (rebuilt whole: its noise attack control, the
  third stage of the pitch sweep, the noise level; it compiled to a short
  blip): it now compiles to the installed builds exactly. Clap and Clap808
  had lost the curve of `amp`; the user chose linear for them too
  (2026-12-10), so they sound as before at full level and louder below it.
- Snare808's `hp` is newer than most of its installed builds, which filter at
  a fixed 1000 Hz: the same sound at the default.
- Celesta, Kalimba, Handpan and Gamelan lost their level curve in the source
  at some point (Handpan and Gamelan also renamed `amp` to `levels`); the 1
  and 2 channel builds followed on 2026-10-28, 3 to 16 channels still had the
  curve. The user chose linear (2026-12-10): all counts are now built from the
  source, so 3 to 16 channels are louder below full level than they were
  (about 12 dB at 0.5). Celesta and Gamelan keep a faint noise under their
  notes and free their voices at a higher floor.
- Two SynthDefs had a fault that every build had had, put right in every
  build on 2026-12-10 at the user's choice (so old presets of these two sound
  different, as their settings say they should):
  KickBestia's envelopes got audio-rate decay times and misread them (first
  hit silent, later hits a blip): they now get `A2K.kr` of them. FrameDrum's
  exciter envelope, triggered by a one-sample pulse, settles at 0.0004 and
  that noise kept the resonators ringing for good: the exciter is multiplied
  by `exciter > 0.001`. Rendering FrameDrum at 16 channels offline needs
  `-w 16384` (the app's setting), or the synth silently does not start.
- Cymbal's first hit after the synth is made is far louder in fixed slots than
  any later one (its resonators have not been given their frequencies yet). A
  voice does not do that. Its noise drivers never stop, so it frees itself at
  a higher floor (`voice.out(res, 0.5, 0.01)`).

The trigger-named ones and WarDrums (2026-12-10):
- KickDrum, JunkPerc, PrayerBell, KarplusPluck, Pluck and Sitar call their
  gate `trigger`, `trig` or `trigg`. They keep the name and stay integers (a
  bang into an integer input is a pulse), go through `voice.gate(...)`
  without `true`, and the node takes a control of one of those names as the
  gate when there is no `gate`. No velocity from the gate there: `levels`,
  `velocity` or `accent`, per note.
- WarDrums has a variable of its own: `Voice` goes last
  (`variables: ["MaxPlayers", "Voice"]`), which is where `OceanodeVoice`
  looks, and its builds are `WarDrums<n>_<players>_<voice>`. Its gate's level
  is the hit's, read by the drum itself, so no `true` either. It keeps a
  faint noise under its hits: `voice.out(sig, 0.5, 0.02)`.
- A voice's audio-rate gate rises over one control block, as a fixed slot's
  does when its value is set. PrayerBell takes its strike from the gate's
  first samples: with a gate that jumped to full, its voice was 36 dB louder
  than its fixed slot. At a low pitch its bell rings for a minute: so does
  its voice.
- KarplusPluck's 3 to 16 channel builds still had the dropped level curve:
  linear now, as the others.

MarimbaPro, Twanger and OneShotSampler (2026-12-10):
- MarimbaPro and Twanger read the gate's level in their own UGen, so their
  gate goes through `voice.gate(...)` without `true`. A voice is one note:
  MarimbaPro's second pipe, which lets a fixed slot's last note ring on, is
  simply not used. Twanger's output is mono whatever N Chan is in fixed
  slots (N Chan is its number of notes); as voices N Chan is the number of
  speakers the notes are placed on, so 1 keeps it mono for TwangerFX.
- OneShotSampler's `bufnum` is an ordinary integer parameter, so each voice
  takes its lane's buffer with no change to the node: overlapping one-shots,
  each from its own sample and at its own place.

Click, BubbleA, BubbleB, FMGrain and Wavelet (2026-12-10): all five compile
to their installed builds line for line.
- FMGrain's envelope buffer is a `"buffer"` parameter: the node now hands a
  voice its lane's buffer number, as any other value.
- Wavelet puts out Min, not 0, when it is not sounding: `voice.out(sig, 0.5,
  0.001, minVal)` measures the note against that. Its sweep runs from the
  moment the synth is made (a new node plays one wavelet by itself); a voice
  waits for its trigger.
- BubbleB charges its tube with noise until its first trigger, so the first
  hit of a fixed slot is far louder than its later ones. A voice has had one
  control block of that: somewhere in between, and it varies.

A sync installs build 1 for 1 and 2 channels; the voice builds are compiled
the first time a node asks for them, as any other missing build. PanX is an
extension UGen (JoshUGens), shipped with the app. In Voice Mode Gate and Pitch
take Oceanode values and timeline notes, not audio cables. The rules of which
note starts, stops and is stolen are `scVoiceEngine.h`, tested by
`tools/synthdef_voices_test/engine_test.cpp`; `voice_contract_test.py` beside
it renders the two pianos with the messages the node sends.

A file whose first line is `// @oceanode-no-autocompile` must not be rebuilt
for new channel counts (no source carries it now: `oteypiano.scd` did until
2026-12-10, when it was rewritten to match its shipped binaries).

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
