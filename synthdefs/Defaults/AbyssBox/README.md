# AbyssBox

The sound engine of [ABYSS](https://github.com/Tentacletunes/abyss), the
experimental noise synth firmware for the M-VAVE FM-1 by Tentacletunes, as a
Box synth (`src/nodes/boxSynths/abyssBox`). Only the synthesis is ported: no
MIDI clock, settings or device functions.

**Licence.** ABYSS is GPL-3.0-only. The port of its DSP
(`ugens/OceanodeAbyss`), these SynthDefs and the converted factory sounds
(`scAbyssBoxData.h`) derive from it and carry the same licence.

## What is ABYSS's and what is the Boxes'

| ABYSS | Here |
| --- | --- |
| Three oscillators, sub, FM 2 > 1, cross mod 1 <> 3, ring, sync, chaos, six noises, the saturating filter | `AbyssVoice` (UGen), a floating-point port of `abyss_dsp.c`, one per voice |
| DRIVE (six types, tone, mix) and the output clipper | `AbyssDrive` in each voice. ABYSS drives the sum of its voices; here each voice has its own, so chords lack the drive's intermodulation |
| DELAY 1 / 2 (series or parallel, cross feedback, wobble, feedback to 110 %) | `AbyssDelays` (UGen) in `AbyssBoxDelays<C>`, after the spreader |
| Envelope, ENV > FILTER, ENV MOD | Env 1 of the shared modulation, routed to Amp (the VCA), Cutoff and the ENV MOD target |
| LFO 1, LFO 2, RANDOM | LFOs of the shared modulation and routes of the matrix |
| REVERB (size to FREEZE, tone, mod, SHIMMER) | `AbyssReverb` (UGen) in `AbyssBoxReverb<C>`; also on its own as the ~synthCreator effect `Effect/Time/Reverb/abyssreverb.scd` |
| FX ORDER, WIDTH | The order is fixed (drive, delays, EQ, reverb); the Box's spreader places the voices |
| VOICES 1..4, shared noise and modulators | 1..16 voices, each with its own noise and chaos. Poly Gain holds ABYSS's 1 / sqrt(VOICES) |

Cutoff is the filter's real corner as a note. ABYSS's screen shows twice the
frequency its filter has (20 Hz .. 18 kHz for 10 Hz .. 8.8 kHz).

## Rebuilding

```bash
ugens/OceanodeAbyss/build.sh
python3.14 tools/abyssbox/make_data.py <clone of ABYSS>      # the controls and the 21 factory sounds
python3.14 tools/abyssbox/render_test.py <clone of ABYSS>    # compiles the SynthDefs, compares with the original engine
```

Then copy `ugens/OceanodeAbyss/OceanodeAbyss.{scx,sc}` into the app's
`data/Supercollider/Extensions/OceanodeAbyss/`, the compiled defs
(`CompiledSynthdefs/AbyssBox/`) into `data/Supercollider/Synthdefs/Defaults/AbyssBox/`
and restart the app.

`render_test.py` checks the voice (sample for sample on the sounds without
chaotic feedback), the voice with its drive in scsynth, the delays and the
reverb, each against the original engine with its modulation off.
`tools/abyssbox/node_test.py` builds the real node on the native test host and
applies the 21 factory sounds (controls, LFO count, routes and their polarity).
Neither renders the snapshots' LFOs and envelopes, nor runs the node in the app.
