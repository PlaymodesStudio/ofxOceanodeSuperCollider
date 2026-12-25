# Library macros from the sandglassdust Arpegi track

`make_macros.py` writes two reusable macros into the app's library (it refuses to touch a folder that exists: `--force`):

| macro | folder | built from |
|---|---|---|
| **OHMBOYZ** (effect) | `Macros/AUDIO/EFFECTS/OHMBOYZ` | `ohmboyz_params` / `ohmboyz_graph` of `../gen.py` (read from gen.py at build time, not copied) |
| **PRISM** (instrument) | `Macros/AUDIO/SYNTH/PRISM` | `prism_design.py` (this folder) and the voice laws in `../prism/onelane/prism_onelane.json` |

The song preset keeps its own LOCAL track macro; these are copies. `make_moogbass.py` (MOOGBASS) is separate and untouched.
`prism_onelane_snippet.py` is the gen.py-ready `prism_track_onelane()` that puts a local copy of the PRISM design into the
song's Arpegi track with ONE note lane (how to paste it is at its top; not applied to gen.py). Nothing here has been run in the app.

Other files: `macrolib.py` (canvas writer, overlap check: every macro is checked for overlapping nodes before it is written),
`formula_check/` (the Formula node's own evaluator, extracted from `ofxSantiNodes/src/formula.h` into a command-line program:
`make_harness.py` writes `fe.cpp`, `clang++ -std=c++17 -O1 -o fe fe.cpp`; `prism_check.py` compares the PRISM formula run by it
with the numpy copy in `prism_design.arrays`: largest difference 2e-5 dB on the amplitudes, 3e-6 relative elsewhere).

---------------------------------------------------------------------------------------------------------------------------

## OHMBOYZ

Ohm Force OhmBoyz Infinity, patch "Simple Delay - LPF LFO": a mono echo of L + R, feedback, a resonant 2-pole low pass INSIDE
the loop swept by a triangle LFO, the plugin's limiter inside the loop, a pan LFO on the echo, dry added at unity
(`../ohmboyz/REPORT.md`, graph B). Stereo `In` (Router ScBus fed into the graph: an effect for the timeline's FX lookup) and `Out`.

| router | range | default | drives |
|---|---|---|---|
| Time | 0.0625 .. 1.33 beats | 0.75 | the echo time in beats of the patch tempo (Beat Transport node inside the macro). One Delay holds 1 s: Time x 60 / BPM must stay under 1 s |
| Feedback | 0 .. 1 | 0.499 | FeedbackNode gain (gain per repeat in the pass band) |
| Cutoff Low | 20 .. 20000 Hz | 465.78 | lowest cutoff of the sweep |
| Cutoff High | 20 .. 20000 Hz | 5778.94 | highest cutoff |
| Resonance | 0.5 .. 8 (Q) | 2.18325 | Q of the low pass (2.18 = +6.8 dB peak; with Feedback 0.5 the loop gain at the cutoff is above 1, only the sweep keeps it stable, as in the plugin) |
| LFO Beats | 0.25 .. 128 | 32.0286 | one triangle sweep every LFO Beats (Phasor, synced to the transport) |
| Pan Depth | 0 .. 1 | 0.5041 | pan LFO depth |
| Pan Beats | 0.25 .. 128 | 12 | pan LFO period |
| Wet | 0 .. 2 | 0.446 | echo level |
| Dry | 0 .. 2 | 1 | dry level (a LinearGain added on the dry path; at 1 it is exact) |
| Limiter | 0 .. 1 | 1 | CompressorPro Mix in the loop: 1 = the plugin's limiter, 0 = off (gain-neutral scaling stays, so off = a plain linear loop) |
| Block Size | 1 .. 2048 | 64 | the server's block size: the loop is its Delay + one block (FeedbackNode), so the Delay is a block shorter and a one-block Delay before the loop puts the first echo back |
| Sample Rate | 8000 .. 192000 | 44100 | the server's rate (block length in ms and the filter curves) |

A Formula node turns these into the nodes' values, as `ohmboyz_params` does: the two Delay times, the CompensatedSVF's Cutp
and Res curves (least squares over 2001 points of the triangle of the exact bilinear-biquad targets at the given cutoffs and Q,
with one refinement pass for float32), the pan LFO's Hz / Min / Max. The LFO phases (`Phoff`, pan `Offset`) are the song's
(REAPER's beat 80 at the timeline's 0) and are not routers.

**Block-size dependency** (also in the macro's description and comment): the loop length is the Delay time plus one server
block. If the server runs another block size or rate, set the two routers; a mismatch moves every repeat by the difference
(64 samples = 1.45 ms per repeat).

### Verified offline (`../ohmboyz/macro_verify/mverify*.py`; installed SynthDef builds, scsynth -N; the Formula run by its own evaluator)
- **Defaults = the track's graph**: every value equal to float32 precision (Cutp coefficients within 5e-6 semitone, Res within
  3e-7, delays within 1e-7 ms); pink noise through both: residual of the echo **-113.5 dB** (peak difference 7e-7).
- **Changed** (Time 0.5 beat = 375 ms at 80 BPM, Feedback 0.7, Cutoff 300 .. 3000 Hz, Resonance 1.5, LFO Beats 16):
  echoes 1, 2, 3 at 16537.83 / 33075.51 / 49613.18 samples after the dry (expected 16537.5 / 33075 / 49612.5; the 0.17-sample
  steps are the open 19 kHz filter's group delay); gain per repeat -3.098 dB (20 log10 0.7 = -3.098); single echoes over 34 s
  fitted as a 2-pole low pass (40 Hz .. 4 kHz, below the delay's interpolation loss): cutoff -7 cents from the expected sweep
  on average (sd 8, worst 31 at the turns), Q 1.49 (set 1.5), fit rms 0.03 dB, range 306 .. 2900 Hz sampled every 0.75 s.
- Not checked: the pan LFO and Wet / Dry with other values (they go through the same Formula, checked at defaults); in the app.

---------------------------------------------------------------------------------------------------------------------------

## PRISM

Reaktor Prism, snapshot "Farewell" as the song saved it, for ANY pitch, driven by ONE ordinary note lane: `Pitch`, `Gate`,
`Velocity` (6 values each: Prism's 6 voices; the timeline gives a library macro as many voices as its Gate router holds),
note lengths as played.

```
Pitch, Gate, Velocity ─► Formula ─► per voice x partial (6 x 18): frequency, decay, amplitude; per voice: trigger, burst time, HP / LP
EventADSR (burst) ─► Delay (Onset Delay) ─► Noise.Levels ─┐
                                        └► LinearGain 0.65 ┴► AudioMerge ─► HPF ─► LPF ─► CustomResonatorFreqs (6 x 18)
─► ChannelMapper (sum) ─► ChannelDuplicator (L = R) ─► MetaVerb (Lforate 1.046) ─► soft clip c - 4/27 c^3 ─► LinearGain (Level) ─► Out
```

| router | range | default | drives |
|---|---|---|---|
| Pitch | 0 .. 127 (x6) | 60 | MIDI pitch of each voice |
| Gate | 0 .. 1 (x6) | 0 | rise = a strike (burst); while up the partials hold, at the fall they decay |
| Velocity | 0 .. 1 (x6) | 1 (= 127, the song) | Prism's velocity: softer and darker (measured) |
| Level | 0 .. 4 | 1 | output gain after the soft clip (1 = Prism's output level) |
| Decay | 0.1 .. 10 | 1 | scales every decay time (held and released) |
| Brightness | -1 .. 1 | 0 | tilt of the partials, 6 dB per octave of partial ratio per unit |
| Reverb Mix | 0 .. 1 | 0.65 | MetaVerb Mix (the state's) |
| Reverb Size | 0 .. 1 | 0.73 | MetaVerb Size (the state's) |
| Onset Delay | 0 .. 100 ms | 20 | how long the burst waits after the note-on (see "why"); the Formula compensates the levels for it |

### Prism's voice as laws of pitch (measured; `../prism/onelane/`)
Strikes of Prism (state of track 11, reverb off), 48 per pitch at 24 pitches from 30 to 102, 24 held 2 s at 36 48 64 84 96,
24 at velocities 16 40 64 96 (pitch 61). The voice is the same machine at every pitch:
- partial ratios fixed: 1, 2.000, 3.000, 4.002, 5.017, 6.080, 7.266, 8.693, 10.46, 12.54, 14.69, 16.55, 17.84 and a cluster of
  five at 18.3 .. 19.0; the fundamental is stretched from -7.2 cents (30) to +8.4 cents (102) (cubic, 0.2 cent rms);
- release decay rate = 15.25 dB/s x 1.2040^(partial-1) x 1.0329^(pitch-61), residual 0.45 % rms over 24 pitches x 13 partials;
- **while the key is down the partials decay at 0.182 x their release rate** (sd 0.007 over 57 partials, 5 pitches);
- levels at the note-off: one cubic in pitch per partial (residual 0.5-0.8 dB = the noise of 48 random strikes); outside
  30 .. 102 the macro uses the levels of 30 / 102;
- velocity: dB on partial k = tilt_k x ((127 - v) / 111)^1.24, tilt from -3.3 dB (fundamental) to -22 dB (8th) at v = 16 (rms 0.21 dB).

### The design, and why
The task's three options, measured:

**(a) 6 voices retuned per note, chosen.** The note track allocates 6 slots exactly as Prism takes voices
(`computePianoVoicing`: the free slot that has been free longest, else the slot whose note started first, which ends there).
With the track's 93.75 ms notes every note ends as the next starts, so the slots go round: the 7th note takes the 1st note's
voice, the 8th the 2nd's — Prism's rule. CustomResonatorFreqs keeps what is ringing when its arrays change, so the taken voice
goes on at the new pitch: Prism's "boost" and the cut of notes 1-2 come out by themselves (no 'alive' lane, no per-pitch table).
The Formula computes, per voice and partial, frequency, decay (held decay while the gate is up, release after: the gate switches
it) and amplitude from the laws above, plus the exciter's HP / LP (0.8 x / 6 x the fundamental) and burst time constant
(20 ms x 2^(-0.3 octaves from note 60)). The burst is an EventADSR whose own gate stays up: the note's gate only triggers it, so
it decays on its own however long the key is held, as Prism's does (Prism: "the burst depends on the note's length through the
release only").

Two existing-SynthDef limits, and what the macro does about them:
- CustomResonatorFreqs' arrays glide over a fixed 1/30 s, HPF / LPF cutoffs over 50 ms. A burst that starts while a voice
  glides from its last pitch picks up the wrong spectrum: with the burst at once (Onset Delay 0), on pitch 61, a voice coming
  from an octave away gives the fundamental **+3.9 dB, the 2nd partial +2.8 dB**, from 5 semitones +1.1 dB, from 2 semitones
  +0.5 dB, and the strike-to-strike coherent part of the fundamental falls from 0.60 to 0.30-0.40. With the burst 15-20 ms
  late (the **Onset Delay**, a Delay node on the burst's envelope) every case is within the comparison's noise (fundamental
  -1.1 .. +0.1 dB for jumps of 2 / 5 / 12, coherent part 0.59-0.61). Cost: every note sounds 20 ms after its note-on
  (set Onset Delay to 0 to trade that back).
- the decay switch at the note-off glides too (1/30 s), and with the Onset Delay the release starts 20 ms earlier in the
  voice's life than in Prism. The Formula sets the amplitudes so the release (the bulk of a note's sound) is Prism's:
  + (release - held rate) x Onset Delay, - release rate x 8.2 ms. While a key is held the fastest partials then stand up to
  ~1 dB above Prism (gone within a few hundred ms).

**(b) one tuned channel per pitch** (pitch-to-channel gates through Index Router): no retuning at all, but no boost (a taken
voice can only be cut), Prism's voice-taking needs an extra per-channel 'alive' gain again, and the cost grows with the range:
voice chain (envelope, noise, filters, 18 resonators per channel) **1.16 % of one core for 6 channels, 2.81 % for 15 (the song's
two-lane graph), 11.5 % for 61 (notes 36..96)**, offline (scsynth -N, 120 s; measured while other renders ran: relative values).
**(c)** no existing modal / Klank SynthDef takes a pitch per voice together with pitch-dependent decays and levels
(`CustomResonator` takes a pitch per channel at audio rate but shares one decay and one level array over all channels;
the instrument resonators — bell, marimba, string... — are fixed models). The Formula + CustomResonatorFreqs pair is the only
existing route to Prism's per-pitch laws.

### Verified offline against Prism (`../prism/onelane/`: `m1_strikes.py`, `cmp1.py`, `hold1.py`, `vel1.py`, `steal1.py`, `cmp_lanes.py`, `lag1.py`, `cpu.py`)
The graph rendered with the installed / first-use builds of the SynthDefs, driven as the app drives it (voice allocation as the
timeline, the Formula's outputs sent at note-on / note-off; analysis moved 20 ms earlier for the Onset Delay). Prism is random per
strike: compared on means of many strikes.

- **48 strikes at 20 pitches** (30 36 48, the song's 14, 84 96 102), 13 partials each (fewer where they pass Nyquist):
  frequencies within 2.5 cents (worst, pitch 30; within 1.2 cents from 36 up), decay rates within 1.3 %, level at the note-off
  graph - Prism mean -0.06 dB (sd 0.86 = the noise of two 48-strike means), fundamental +0.12 dB (sd 0.51), partials 2-13 between
  -0.23 and +0.16 dB; energy over the note +0.2 dB (fundamental) .. +1.3 dB (13th: the held excess above).
- **held 2 s** (36 48 64 84 96): held decay rates within 3 % of Prism's, release within 3 %, levels at 0.15 s and at the
  note-off within -1.4 .. +1.6 dB for partials 1-6 (24 strikes; two outliers of 2-3 dB on partials 3 (96) and 8 (84)).
- **velocity** 16 / 40 / 64 / 96 at 61: every partial 1-8 within 0.5 dB of Prism's change from 127 (velocity 16: fundamental
  -3.5 vs -3.3, 4th -14.0 vs -14.0, 8th -21.5 vs -22.0).
- **voice taking** (96 runs of each kind of the track's run, partials 1-4 of each note 150 ms in, against single strikes):
  notes 1-6 within +-1.4 dB as Prism (no effect); run A note 7: +4.3 +2.3 +2.3 -0.2 dB (Prism +4.2 +2.9 +1.5 +1.2), note 8:
  +1.6 +1.6 -0.1 +0.4 (Prism +1.8 +2.3 +0.9 +0.3); run B note 7: +1.2 +3.4 +2.3 +1.2 (Prism +4.1 +1.9 +1.7 +1.6), note 8:
  +4.5 +1.1 +0.9 +0.7 (Prism +3.7 +2.2 +0.4 +0.9). The boost is no longer a fixed number of dB: it follows the taken note, as in Prism.

### One lane against the song's current two-lane track (the track's 48 notes, `cmp_lanes.py`)
Six noise seeds per graph (reverb as saved; the two-lane graph with MetaVerb's LFO as before, the one-lane with Lforate 1.046),
Prism's own render of the track (one draw, 1.1 dB under Prism's average, see `../prism/REPORT.md` 4.7):

| | Prism (its track render) | two-lane | one-lane | one-lane at 60 fps |
|---|---|---|---|---|
| RMS L / R | -20.31 / -20.02 | -18.94 / -18.38 | -19.38 / -19.28 | -19.35 / -19.20 |
| bands 250 / 500 / 1k / 2k / 4k / 8k | -34.4 -22.9 -43.8 -51.4 -62.3 -74.7 | -34.2 -20.9 -43.6 -50.0 -61.9 -75.8 | -33.6 -22.4 -45.2 -51.3 -62.2 -75.1 | -33.7 -22.1 -44.9 -51.0 -62.1 -74.8 |
| level 0-0.75 / 0.75-2 / 2-4 / 4-8 s after each run | -12.4 -15.8 -32.6 -59.7 | -11.5 -13.7 -29.6 -55.9 | -11.4 -15.2 -31.3 -57.9 | -11.5 -14.9 -30.8 -57.2 |
| L/R correlation 0-0.2 / 0.2-1 / 1-3 / 3-6 s | 0.91 0.64 0.20 -0.03 | 0.89 0.57 0.09 -0.10 | 0.94 0.60 0.14 0.06 | 0.93 0.59 0.12 0.05 |
| run 1..6 RMS | -22.4 -21.1 -17.8 -21.1 -19.2 -21.0 | -18.9 -18.0 -20.3 -18.6 -18.3 -19.5 | -18.3 -19.0 -19.6 -21.1 -19.8 -19.2 | -18.7 -18.6 -20.0 -19.3 -20.0 -20.1 |

(single runs scatter by 1-2 dB from seed to seed on every side: sd per run 0.7-2.2 dB.)
**Cut of notes 1 / 2** (their fundamental after the 7th / 8th note-on minus before, reverb off, runs 1..6):
Prism -32 -32 -39 -30 -20 -33 / -21 -22 -12 -23 -12 -20 dB; two-lane -30 -20 -28 -24 -27 -29 / -17 -25 -21 -16 -15 -17;
one-lane -32 -29 -28 -31 -29 -24 / -22 -22 -24 -22 -23 -22.
The one-lane version is as close to Prism as the two-lane one or closer on most measures here (not the 1 kHz band: -45.2 against Prism's -43.8, two-lane -43.6); it is quieter than the two-lane by
0.4 / 0.9 dB (L / R), nearer Prism's average draws (-19.2 / -18.9, `../prism/REPORT.md`), and its late tail is 1.7-2 dB nearer
Prism (MetaVerb's LFO at Prism's rate). On the app's 60 fps frame grid the notes move by up to 17 ms; the levels do not change.

### What is not verified / known limits
- **Nothing was run in the app**: the Formula node's ports and cables, the routers' pins, the timeline finding Pitch / Gate /
  Velocity (by the router names) and giving 6 voices (from the Gate router's 6 values), `Router f` into MetaVerb's float Mix / Size.
- **Timing**: a library macro's notes reach the graph through the Formula, which takes no timestamped events, so notes land on
  the app's frames (up to ~17 ms late at 60 fps, varying) plus the 20 ms Onset Delay. The song's two-lane version had its gates
  timestamped. A gate cabled straight to the EventADSR would be timestamped but would then arrive before the Formula's arrays
  (on the frame) and strike the wrong pitch: not done.
- SynthDef builds compiled on first use (offline renders used exactly these compiles): `EventADSR6`, `AudioMerge6_2`,
  `CustomResonatorFreqs6_18`, `ChannelMapper6`. The rest are installed.
- Only velocity at one pitch, held notes at 5 pitches, levels inside 30 .. 102 were measured; Brightness and Decay scale are
  plain math on the measured laws (no Prism counterpart); the burst's pitch law (2^(-0.3 octaves)) is the report's inferred one.
- What a new SynthDef would add: a modal voice taking pitch per voice (scheduled / audio rate, no array lag) with these laws
  inside — no Onset Delay, timestamped notes, no Formula; and a resonator bank whose decay switches with a per-voice gate
  without a glide. Neither is built.

### Rebuilding the measurements
Make a working folder with `../prism/setup.sh <scratch>`, copy `../prism/onelane/*.py`, `compile2.sh` and `tab/*` into it (paths
inside some scripts point to the scratch folder used here: edit `W`/`FX` at their top), render Prism's strikes with `r_strikes.py`
(+ `hold.py`, `vel.py`), then `law.py`, `amps.py`, `combine.py` (writes `prism_onelane.json`).
