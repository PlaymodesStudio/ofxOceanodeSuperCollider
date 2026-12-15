# SuperCollider 3.15: what changes for this addon

Written 2026-12-15 from the 3.15.0 project board, the 489 pull requests merged
into `develop` since May 2025, and `develop` at commit 823e496. Checked against
this addon and the OceanAudio app's data folder. Nothing here was run on a 3.15
build: the items marked "needs a run" are open.

## Where 3.15 stands

- The meta issue (supercollider#7584) proposes code freeze at the end of July
  2027 and release in September 2027. That does not match "a few weeks".
- The board has 54 items done and 29 not done. Open ones include plugin API work
  (#6102, #5347) and "Possible changes to SynthDef format" (#7403).
- `SC_APIVersion.h` says the plugin API major version (8) is temporary and will
  go back to 4 before release.

So the formats can still move. The sensible preparation is a test set-up
against `develop` and code that tolerates either version, not a port.

## Where we are today

| Part | Version in use |
|---|---|
| scsynth shipped in OceanAudio (`data/Supercollider/Scsynth`) | 3.14.1 with 3.13.0 UGens since 2026-12-15 (was 3.13.0) |
| scsynth fallback (`/Applications/SuperCollider.app`) | 3.14.0 on this machine |
| bundled sclang (`sclang/osx`) | 3.14.0-dev (4f6ba9951) |
| plugin binaries in `data/Supercollider/Extensions` | 571 `.scx` in 45 folders, built for API 3 (plus the server's own 52) |
| compiled SynthDefs in the app | 12,895 files, format version 2 |

The server jump is 3.13 to 3.15, not 3.14 to 3.15.

## The main constraint: everything switches together

1. **Plugins.** A 3.15 server refuses any plugin built for another major API
   version. All 571 extension `.scx` need a 3.15 build, or their UGens do not exist.
   The server now prints a summary of what failed to load, which helps.
2. **SynthDef files.** 3.15 sclang writes format version 3. scsynth 3.13 and
   3.14 accept only versions 1 and 2 (read in their `SC_GraphDef.cpp`).
3. **Version 2 files on a 3.15 server** still load, except those that use
   `LocalBuf`: `MaxLocalBufs` is now an empty UGen that prints a warning, and
   `LocalBuf` prints an error and returns no buffer. 79 of our files mention
   `LocalBuf`, the Compatibility/Old copies included (FFT effects,
   vocoders, AdditiveBox, DrumKitBox, AliasingBox, BeatRepeatPro, the analysis
   defs). Their installed builds would be silent or broken.
4. **The compiler only builds what is missing.** There is no record of which
   sclang wrote a file, so stale version 2 builds would stay in place, on this
   machine and on every synced one. A `.scsyndef` carries its format version
   in its header (bytes 4 to 7), so stale builds can be found by reading it.

One thing loosens this: `develop` keeps a `SynthDefV2` class that still writes
version 2 files with `MaxLocalBufs`. A 3.15 sclang could therefore go in first
and keep feeding a 3.13 or 3.14 server. Not tried here.

## What breaks or changes, by area

### Server launch (`src/scStart.h`, `serverManager::renderNRT`)

- Options are now parsed by one shared parser. All the short options we pass
  (`-u -B -c -a -i -o -z -Z -b -n -d -m -w -r -l -s -D -U -S -N`) still exist.
- `-H <in> <out>` still works but prints a deprecation warning and goes away
  in 3.16. The replacements are `--indevice` and `--outdevice`.
- We pass an empty string as one of the two `-H` names to mean "default
  device". Whether the new parser accepts an empty token: needs a run.
- `-N` now requires exactly six arguments and its sample rate wins over `-S`.
  Our NRT call already has that shape.
- An open pull request (#7907) adds `--parent-pid`, which makes scsynth quit
  when the app dies. It would replace our leftover-scsynth clean-up by port.

### Server behaviour

- `/g_new` with a node ID already in use now always fails. `serverManager::
  initialize()` sends `/g_new 1 0 0` on every call; if it runs twice on one
  server the second now logs a failure (harmless, but new in the console).
  The NRT score and the voice groups use fresh IDs.
- `/quit` answers `/done` or `/fail`; `/d_free` and `/status` moved threads.
  No change expected for us.
- NRT: logical time no longer drifts, so a render can be one block shorter
  than today. Channel mismatches of an input file are padded, not adopted.
  The render tests that compare lengths or exact samples will need new
  references.
- Default sizes went up (memory, nodes, SynthDefs, wire buffers). We pass our
  own, so nothing changes.
- The log lines we parse are unchanged in `develop`: `late %.9f` and
  `*** ERROR: SynthDef %s not found`.

### Our own UGens (`ugens/`)

- All nine compile without errors against the 3.15 headers (syntax check
  only, not linked or loaded).
- Three read the server's global rate and were wrong inside a reblocked or
  resampled synth: FluteVoice and TwangerVoice (block size), PV_MaskFilter
  (sample rate). Fixed 2026-12-15 with `FULLBUFLENGTH` and `FULLRATE`, which
  mean the same as before on 3.13 and 3.14. Not loaded in a server since.
- Also fixed in `PV_MaskFilter.cpp` the same day: the frame period used
  `BUFLENGTH`, which is 1 for a control-rate UGen, so attack and release ran
  64 times longer than their values (at a block of 64). It now uses
  `FULLBUFLENGTH`. The four saved presets with the node have both at 0.
- The `build.sh` scripts need no change beyond pointing at a 3.15 checkout.

### Third-party plugins

This is likely the real blocker. Each of the 45 folders needs source and a
build recipe, or an upstream 3.15 release:

- sc3-plugins (our patched build): upstream must replace `localBufNum` in 35
  places; our three patches must be re-applied.
- VSTPlugin: same author as the API changes, likely ready early.
- FluCoMa, nn.ar, mi-UGens, PortedPlugins, OversamplingOscillators, DynGen:
  depend on their maintainers or on our own builds.
- About 25 single-UGen folders (DWG*, Karplus, MembraneV, Squine, XPlayBuf,
  IIRf, …): need an inventory of where each source is.
- The sc-extensions release used by the sync must become a 3.15 set.

### sclang and the class library

- `SynthDef:replaceUGen` and `UGen:initTopoSort` are identical in `develop`,
  so the two SystemOverwrites still apply as they are.
- `oceanodeShare.sc` depends on how scsynth shares wire buffers. 3.15 reworks
  touches buffer colouring and graph allocation, so `tools/synthdef_share/alias_test.py`
  must be run again before trusting the pass.
- `ugenExtensions.sc` adds `LocalBuf:numFrames` returning `inputs[0]`. In
  3.14 the inputs are [channels, frames, MaxLocalBufs]; in `develop` they are
  [buffer number, channels, frames]. So the method returns the channel count
  today and the buffer number in 3.15, never the frame count. The `fftSize`
  chain built on it is not called by any SynthDef source, so it is dead code
  that can be removed or corrected.
  (`develop`'s own `LocalBuf:numFrames` still reads `inputs[1]`, which now
  looks like the channel count: possibly an upstream slip to report.)
- `lincurve` and `curvelin` switch to a straight line below a curve of 0.001
  instead of 0.125. We call `lincurve` 115 times; any call with a fixed curve
  between those two values will sound slightly different (not counted).
- New lexer and parser, stricter rules: `^` inside `#{ }` is an error,
  duplicate variable names are an error, keywords cannot be variable names.
  A text search of our sources found none of these, but only compiling all
  743 sources with a 3.15 sclang proves it.
- `build_sclang.sh`: some CMake options were removed or renamed (`NO_GPL3`
  is gone, networking has a new switch). Needs a run.
- "Byte-identical to SuperCollider.app" can no longer be the test for the
  bundled sclang: the format changed. Compare graphs or rendered audio.

### Sound changes already in 3.14 (we skip from 3.13)

The first sample of Phasor, Sweep, Trig, Trig1, TDelay, ToggleFF, EnvGen,
Decay, Delay1, Delay2, the LF oscillators and VarSaw was corrected in 3.14.
FluCoMa builds for 3.13 do not load in 3.14. Any preset that must sound the
same needs the null test across this step too.

## What 3.15 gives us

- **Reblock and Resample**, per SynthDef, fixed or set by a synth argument at
  creation. Block size down to 1 sample for feedback (87 of our sources use
  `LocalIn`); oversampling by 2, 4, 8 for sync, FM, distortion and filters.
  Because the value is read when the synth is made, changing it means making
  the synth again, which the voice system already does.
  `~synthCreator` could offer both as standard options of every SynthDef.
- **Unit commands that keep the synth alive** (`DoAsyncUnitCommand`): the
  kind of lifetime problem behind the nn.ar free race can be fixed, once
  nn.ar itself adopts the new call.
- **Plugins can ship their own libraries beside the `.scx`.**
- **Minor API versions**: after 3.15, new API fields no longer force a rebuild
  of every plugin.
- Median crash fix, safer SynthDef parsing, aligned graph memory.

## Preparation, in order

1. Done 2026-12-15: OceanAudio runs scsynth 3.14.1 with the server's own
   UGens as built for 3.13.0 (`tools/install_scsynth.sh`, README "Installing
   scsynth"). With 3.14's UGens 536 of 804 SynthDef families gave different
   samples; with 3.13's 802 match 3.13 (208 of them silent with the test
   score). All 45 extension folders, FluCoMa included, load in 3.14.1; their
   UGens were not each exercised. This postpones the sound change, it does not
   avoid it: 3.15 loads neither UGen set, and its own UGens behave as 3.14's.
   `tools/scsynth_version_test/run.py` is the tool to measure that step.
   3.14.1 crashes on quit with live synths; the app now frees them first.
2. Done: the three UGens that read the global rate.
3. Read the format version of installed `.scsyndef` files and rebuild those
   the running server cannot use. Ask the server `/version` at boot and
   refuse to mix.
4. Inventory the 45 extension folders: source, build recipe, maintainer.
5. Build sclang and scsynth from `develop` beside the current ones and run:
   compile all 743 sources, `compiler_test.py`, `alias_test.py`, the NRT null
   tests against the installed builds, the `-H` empty-name launch.
6. Switch `-H` to `--indevice` / `--outdevice` when the server is 3.15.
7. Only then design the Reblock / Resample options.
