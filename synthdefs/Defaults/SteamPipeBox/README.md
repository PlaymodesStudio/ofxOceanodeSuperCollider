# SteamPipeBox

`steampipeBox` is a dedicated Defaults instrument reconstructed from the supplied
`steampipe_santi.ens` with **Reaktor Patch Extractor**. It starts with **1 Flute**,
six voices, stereo output and Master 1. Gate and Pitch accept vectors,
audio cables and scheduled timeline notes. Auto/Gated/Drone follows the other boxes.

**Gate is a float vector (0..1)**: 0 releases a voice and a positive level
carries normalized MIDI velocity. For example, Gate 0.25
supplies velocity 0.25 to the Steam envelope, noise velocity tracking, the
Velocity modulation source and shared envelopes' velocity tracking. MIDI
keyboard bindings write key velocity directly into Gate. There is no separate
Velocity input. This
follows the [Box note-input convention](../../../src/nodes/boxSynths/CONVENTIONS.md#note-gates-and-velocity).

The window supplies the shared snapshot bar and manager, right-click value entry,
publishing, timelines and modulation, a draggable Steam ADSR, dynamic envelopes,
LFOs, external modulation inputs, a routing matrix and the optional MixerPro
saturation/EQ/echo inserts and MicroSpace reverb. Added modulation sources and insert effects
start disabled. The original-effects stage (post-mix gain/saturation, tempo
delay and R66) and its Original FX panel have been removed. Imported delay/R66
settings are ignored; voice controls and snapshots remain available.
**Panning** follows the box-series speaker editor: Spread with Center, one voice
per Channel, or Manual positions (drag a voice; Shift snaps it onto a speaker).
The view shows base rings and live Pan modulation dots. More than two outputs
can form a Ring or Line. All controls support right-click publication, timelines
and snapshots; the Manual Pan vector also routes to the native Pan target.
**Original** is the default placement mode for recovered and older snapshots,
using their original Width and Random controls without changing their placement.
The outlined rings show manual base positions; filled dots show each voice's
actual position after its corresponding Pan modulation. Run
`tools/steampipebox/panning_render_test.py` for an offline test of the actual
panner, telemetry and independently phased LFO indices. The test accepts
`--synthdefs` to check the app's installed definitions.


BPM follows Oceanode transport through the usual `setBpm` path. Snapshot recall
preserves connected controls; A/B morphing blends continuous values and routes,
while polarity and switches change discretely.

## Installation

The universal, signed **OceanodeSteamPipe.scx** is committed with its source.
Use the usual SynthDefs Git sync to install `ugens/OceanodeSteamPipe` into the
app's `Supercollider/Extensions/OceanodeSteamPipe` and restart the server.
For standalone SuperCollider, install that folder's `.sc` and `.scx` in its
Extensions folder. The class also ships with the bundled headless compiler.

Evaluate `steampipeBox.scd` after loading the class. It writes `SteamPipeBoxVoice`,
`SteamPipeBoxGate1..16` and `SteamPipeBoxSpread1..16` into
`CompiledSynthdefs/SteamPipeBox`. Compile the shared Defaults `Modulation`,
`MixerPro/mixerpro.scd` if needed. Rebuild Oceanode
for the registered C++ node; manually maintained source lists must include
`src/nodes/boxSynths/steamPipeBox/scSteamPipeBox.cpp`.

## DSP and fidelity

Each voice contains its own noise generator, steam envelope, tuned fractional
delay, optional allpass delay, asymmetric saturation, MW HP/LP filters and
feedback damping. Its output continues to ring after the steam envelope closes.
The spreader feeds the optional saturation, EQ, echo and MicroSpace inserts.
No original-effects synth is created after voice mixing.

The acoustic feedback loops execute **per sample** in native C++ UGens.
There is no LocalIn/LocalOut or audio-bus feedback inside a physical loop, and
no DynGen/JIT dependency. Identical direct-kernel renders at block sizes 1,
64 and 256 are required by the render test.

This is a structural reconstruction, **not a verified audio-identical clone**.
Recovered voice parameter ranges and snapshot values are retained. The pipe's
internal delay LFO feeds pitch before P2D, as wired in the Primary graph.

The default **Original ADSR** uses Reaktor's linear attack, exponential decay and
release, velocity peak, continuation on retrigger, and pitch-dependent time
scaling. Decay/release controls are time constants; the graph shows five time
constants. Switch Original ADSR off to use the added finite curve editor.
The shared modulation envelopes remain independently editable.

Primary HP/LP uses the original float32 Euler recurrence, 0.99 coefficient cap,
and HP output taken before integrating LP. Multi 2-Pole uses the original 11x11
cutoff/resonance coefficient grid and state-variable recurrence. Pitch/time
conversion follows the interpolated exponential table. Delay interpolation is
linear; Diffuser Delay retains its additional sample of state delay. Feedback
keytracking is `(pitch - 60) * amount`: the stored -60 Constant was renamed
"0" in the ensemble, so the numeric field, rather than its display label, must
be decoded. The feedback time conversion has no 0.1 Hz floor. Voice
outputs are summed through the speaker distributor with no voice-count normalization.

Gate, velocity, pitch and native parameters use an unsmoothed control-to-audio
converter. A rising gate therefore latches the requested velocity immediately,
instead of a small fraction at the start of a K2A ramp. Positive changes of the
manual gate level deliver a new gate event, so dragging the slider upward does
not retain the tiny velocity from the first mouse movement. Audio-cable gate
levels remain latched at onset.

`primary_test.py` checks all 60,000 ADSR samples at pitches 36/60/84 against hashes
captured from the installed Reaktor 6.5 engine, plus 20 filter coefficient pairs:
all match exactly. This verifies those primitives and note sequences, not the
entire SteamPipe output. Full ensemble A/B recordings remain unverified;
panning uses a deterministic per-voice spread rather than Reaktor's randomizer state. The old `Source/PhysicalModelling/steamPipe`
and lowercase compatibility SynthDef are retired; `steampipeBox` is the sole
SteamPipe instrument.

## Optional SteamPipe 2 features

The Sound tab's **SteamPipe 2** switch enables four-point cubic Hermite reads
for the pipe and diffusion delays, plus the source patch's filter-phase tuning
compensation. The phase macros use ArcTan in cycles: HP coefficient
`0.3330000042915344`, LP coefficient `-0.5`. The original delay/interpolation
path remains the default. Switching modes retains the delay buffers.

## Perfect Tuning

The pipe's pitch is not set by its delay alone. The delay read is interpolated,
the diffusion allpass and the HP / LP formant filters sit inside the same
feedback loop, and each adds its own phase at the note; the blown, saturating
pipe then settles on a period none of its partials has alone. The original
answers with three correction knobs (Tune, Fine, Sample Correction) set by ear
against A440, and the factory states are typically 50 to 140 cents from the
played note, by a different amount on every key and at every sample rate.
SteamPipe 2's phase macros (`0.333` / `-0.5` x arctan) only reduce it.

The Sound tab's **Perfect Tuning** switch (`perfect_tuning`, off by default,
`ugens/OceanodeSteamPipe/PerfectTuning.h`) replaces the corrections:

1. *Register.* Tune + Fine and the allpass decide, as ratios that are the same
   on every key, where the resonances of delay + allpass + polarity fall.
   Without the allpass the fundamental is taken (an inverted pipe sounds an
   octave down unless Tune brings it back, as in the factory states). With the
   allpass the pipe is inharmonic: the lowest resonance near an octave of the
   note is taken. Up to three semitones from an octave counts as the
   original's mistuning (factory states carry up to 2.65) and goes to that
   octave; further away is meant, and goes to the nearest semitone. So Tune
   around +12 is an octave up, +5 a fourth up, and +1 or +2 nothing.
2. *Solve.* The exact phase of every element of the loop (both interpolators,
   the allpass with its own interpolated read, the forward-Euler HP and LP with
   their 0.99 cap) is evaluated at the first five partials of the note. The
   delay each partial needs is averaged, weighted by how long the loop sustains
   that partial, so a high-pass near the note does not pull the audible
   partials flat to tune a fundamental that is hardly there.
3. *Trim.* The first four partials of the pipe's output are compared with
   references at the note (I / Q, two one-pole lowpasses), weighted by their
   power, and the delay is trimmed (at most a tenth of a period, time constant
   about 65 ms at C4) until the loudest of them agree. This is what removes
   the shift of the blown pipe, which no formula for the free resonance has.

The note is pitch + bend + wheel x Tune MW + vibrato + Tune modulation. Fine and
Sample Correction do nothing in this mode; the Tune knob only chooses the
register as above, its modulation (`tune_mod`) still bends the note. Allpass Tune, Fine and
Sample Correction keep shaping the allpass, and so the spectrum.

Measured by `tools/steampipebox/tuning_test.py` on the 259 factory states at
C2, C3, C4, A4 and C6, counting the notes that have a pitch (they repeat):

| | median error | within 5 cents | within 10 cents |
| --- | --- | --- | --- |
| original, allpass off | 59 cents | 6 % | 8 % |
| solve alone (no trim), allpass off | 3.8 cents | 63 % | 90 % |
| Perfect Tuning, allpass off | 0.8 cents | 79 % | 85 % |
| original, allpass on | 62 cents | 1 % | 2 % |
| Perfect Tuning, allpass on | 0.9 cents | 68 % | 80 % |

The error is to the nearest octave of the note (a pipe an octave down is in
tune, one a fifth up is not). The figures are the same within a few points at
44.1 and 96 kHz and with SteamPipe 2's interpolation. A note on a new voice is
a median 4 cents off (worst 15) in its first 120 ms and settled by 300 ms; the
trim stays with the voice for its next note. What stays off: sounds that jump
to another resonance (a fifth or an octave up, as they do in the original; the
trim cannot follow them, which is why it lowers the 10-cent column a little),
inverted plucks whose partials are spread by 30 cents (the loudest are
centred, not all), and strongly diffused bells, where one resonance is in tune
and the rest stay where the allpass puts them. Cost: about 0.4 % of a core
more per voice while it is on.

With the switch off nothing changes: the 172 original voice renders stay
bit-identical (`v2_test.py`). Snapshots stored before the switch existed leave
it as it is set.

**Env -> cutoff** in the Steam section adds the Steam envelope to noise-filter
pitch, after keyboard/velocity tracking (0..120 semitones, default 0).
**Legato** on the Steam envelope card suppresses retriggers from positive gate
level changes; a fresh gate after zero always retriggers. It defaults off.
Both controls are publishable, modulatable and stored in snapshots.

The existing 172 factory states are unchanged. A captured 32,000-sample render
for every original state remains bit-identical with the new features off.
The additional **Reaktor SteamPipe 2 - Bank 1** contains all 87 native V2
instrument presets, in original slot order, and enables SteamPipe 2 mode.

These are translations of the supported synthesis controls: Space Master
Deluxe settings are retained as import data; the source voice modes, glide and arp
remain unimplemented. Original Space Master and voice settings are retained
in `steampipe2-source.json` for future work. V2 noise filters, envelope and
saturator retain this port's existing implementations; the switch is not a
complete V2 engine replacement. The removed original-effects settings remain
only in the source capture for reference.

## Snapshots and regeneration

The native **Instrument — Bank 1** is the default, with all 65 original slots:
**1 Flute**, **2 Pan**, **3 The Pipe**, ... **55 tarrega**. Its sound values are
unchanged. The 107 extracted ensemble instrument states are in four separate
banks: **Bank 1**, **select**, **Bank 3**, and **AlgoMus**. Each bank keeps the
original UUID-based slot numbers; the six AlgoMus containers with no extractable
panel state remain empty slots rather than invented sounds.

The THRILLER names belong to ensemble containers. Their inner instrument state
retains the name Flute; the first three have identical instrument parameters.
An ensemble snapshot also stores context such as transport tempo (120 BPM for
THRILLER). It is not an additional instrument preset. That tempo is retained
in the audit; playback tempo continues to follow Oceanode transport.

Six banks are bundled under `presets/nodeSnapshots/SteamPipeBox/banks` and seeded
without overwriting existing files. Upgrading an active old mixed bank backs up
its working library and both old banks in `Legacy bank layout - <timestamp>`
before switching to the instrument bank. Factory collection combines the scoped
collections; use the individual banks for the complete native numbering.
`factory.json` retains source scope, inner names, native slots and ensemble tempo.
`controls.json` records module paths and
ranges; `graph-constants.json` audits every stored DSP constant;
`reaktor-snapshots.json` preserves every raw state, unresolved records
and the ensemble SHA-256. `steampipe2-source.json` separately audits the V2 instrument snapshots and source SHA-256.

```sh
# Optional: refresh the V2 source capture before rebuilding the combined banks.
python3 tools/steampipebox/steampipe2_presets.py /path/to/SteamPipe2_forms.ens
python3 tools/steampipebox/import_ensemble.py /path/to/steampipe_santi.ens
bash ugens/OceanodeSteamPipe/build.sh /path/to/SuperCollider/source
python3 tools/steampipebox/primary_test.py
python3 tools/steampipebox/retrigger_test.py
python3 tools/steampipebox/resonance_test.py
python3 tools/steampipebox/render_test.py
```

The build translates the two audited `.eel2` kernels to C++ and regenerates the
SC classes. The translator supports only the expressions used here; unsupported
syntax fails the build. Runtime units reject an incompatible old SynthDef.
The test renders every factory snapshot, checks finite audible output, checks
block-size equivalence and exercises shared modulation/spreading with 1/6/16
voices and 1/2/16 speakers. A cable-gate regression begins a note 48 samples
into a block at full velocity sensitivity. Results go to `/tmp/steampipebox-render`.
The retrigger regression retains the same voices through preset recalls, checks
216 notes and six manual slider drags at block sizes 1/64/256, verifies exact
onset gate/velocity and immediate pitch changes, and checks Tarrega/PVC excitation.

OceanAudio Release is the requested installation target; OceanodeScroller was
also built during the initial port. Its existing manual-Cocoa
macro dialog unit required compilation without ARC; that source was not changed.
Restart OceanAudio and its SC server after installation to load the new
node and native plugin. `validation.json` records the measured results.

The dry resonance regression closes a 100 ms gate on Tarrega and Coolharp,
then measures tail energy and fundamental periodicity after 500 ms with no
original effects or extra inserts. Both must retain a tonal resonator tail.
