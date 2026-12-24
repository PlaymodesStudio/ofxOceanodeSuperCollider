# OhmBoyz Infinity on track 11 ("Arpegi HIRAJOSHI") as a graph of existing SynthDefs

Plugin: Ohm Force OhmBoyz Infinity 1.1.3 (VST3), second plugin of the track, after Reaktor Prism. Saved state:
`../presets/11_fx2.vstpreset`, patch "Simple Delay - LPF LFO" (folder Legacy, author 4damind).

Everything below was rendered offline (scsynth NRT, 44.1 kHz, block 64): the plugin through VSTPlugin with the saved
state and the host transport running at 80 BPM from beat 80 (= project 60 s), the graph with the app's **installed**
builds of the SynthDefs, both fed the same wav files. **Nothing was run in the app.** "Residual" = energy of
(graph - plugin) over energy of the plugin, after shifting the graph by the plugin's 4 samples of latency.

## Result in one table

Three ways to build it, same values everywhere (`gen_snippet.py`: `loop=True/False`, `limiter=True/False`):

| test (wet = echo alone, dry removed on both sides) | **B**: loop made of nodes, limiter inside | A+: FilteredFeedbackDelay, limiter after it | A: FilteredFeedbackDelay, no limiter |
|---|---|---|---|
| single echo (Feedback 0), pink noise, wet | -41.8 dB | -41.1 | -41.1 |
| full state, pink noise -26 dBFS, wet | -35.9 dB | -36.2 | -36.2 |
| full state, noise bursts, wet | -36.4 dB | -36.9 | -36.9 |
| full state, impulses, wet | -32.7 dB | -32.8 | -32.8 |
| 110 Hz bursts up to +9.5 dB (limiter), wet | -27.1 dB | -11.0 | +0.3 |
| **Prism with the track's notes, 60..216 s, wet** | **-33.4 dB** | -27.1 | -22.5 |
| **the same, whole output (dry + echo)** | **-39.6 dB** | -33.5 | -29.0 |
| the six phrases one by one, wet | -30.4 .. -39.7 | -23.2 .. -37.8 | -18.1 .. -35.9 |
| wet level, graph - plugin, per phrase | within 0.06 dB | within 0.31 dB | within 0.64 dB |

Levels per octave band (noise, wet): within 0.12 dB in every band from 31 Hz to 16 kHz for all three.
With the input 20 dB lower (Prism x 0.1, nothing reaches the limiter) graph A already gives -45.9 dB on the wet of
project 74..94 s: the linear part is essentially exact, and the whole difference between the columns is the plugin's limiter.

Recommended: **B**. It depends on the server's block size and sample rate (see "The graph"); A+ does not and is the fallback.

## What the plugin does with this state

### Read from the state (`state.json`; parameter names from VSTPlugin's scan cache, `names.json`)

| | |
|---|---|
| Taps | Tap 1 Gain In 1 (taps 2..8: 0), delay 0, filter mix 0, distortion 0: the input goes straight to the delays |
| Delay 1 | Tempo sync on, 0.75 beat (0.5625 s at 80 BPM); Fdbk 0.5; Volume 0.446; Dry vol 0; Pan 0; LowCut 16 Hz, HighCut 20480 Hz (= off); Filt type 1, Filt Freq 20, Reso 1.0, Filt Mix 1; distortion 0; reverb mix 0; Ducking 0 |
| Delay 2 | Volume 0: silent (0.5 beat, Fdbk 0.5) |
| Mod 1 | tempo synced, Period 32.0286 beats (24.02 s), Waveform 1, Gain in 0 |
| Mod 2 | tempo synced, Period 12 beats (9 s), Waveform 0, Gain in 0 |
| modulations | Mod 1 -> D1 Filt Freq, amount 0.5; Mod 2 -> D1 Stereo Pan, amount 0.424 |
| macros | 1 "Speed" 0; 2 "Reso" 0.598 -> D1 Filt Reso (0.604); 3 "Amp" 0.364 -> Mod 1 Gain in (1.0) and Mod 2 Gain in (0.4); 4 "Cutoff" 0.636 -> D1 Filt Freq (1.0); Speed -> Mod 1 Period / Smoothing (no effect at 0) |
| global | DRY 0.0, Dry/Wet mix 1.0, Feedback Delays 2, gains 1 |
| REAPER | no envelopes on the plugin (the track has none at all); pins: track channels 1/2 -> plugin in 1/2, plugin out 1/2 -> channels 1/2 (the plugin has one stereo bus) |

The state only gives raw values; what they do was measured.

### Measured (all with the saved state, one thing changed at a time by rewriting the state: `ob.patch`)

| what | value | how |
|---|---|---|
| dry | unity, both channels, 4 samples late, flat to 20 kHz | impulse trains, state with Delay 1 Volume 0 |
| echo input | L + R (mono); L and R in antiphase give no echo | L only, R only, both, antiphase |
| delay | 24806.25 samples = 562.5 ms after the dry, first echo and every repeat (first echo +0.05, repeats -0.03 samples) | phase slope of echo n against echo n-1 |
| feedback | x 0.5 per repeat in the pass band (-6.02 dB, sd 0.02 dB over 60 s), after the filter | impulses every 1.125 delays (`loop.py`) |
| filter | 2-pole resonant low pass, the response of a bilinear (trapezoidal) SVF with constant Q; resonance peak +6.9 dB (Q 2.2); applied to the delay's output, inside the loop: echo n has passed it n times, each time at the cutoff of that moment | spectra of single echoes, 0.2 dB rms from the model between 60 Hz and 12 kHz (`fit.py`) |
| cutoff LFO | triangle in pitch (rms 0.03 semitone from a straight triangle), period 32.0286 beats, lowest at host beats k x 32.0286, about 460 Hz .. 5.8 kHz (43.6 semitones) | cutoff of 300 single echoes over 64 s (`traj.py`); fit of the whole loop (`gfit.py`): 467 Hz .. 5.78 kHz |
| pan LFO | sine, 12 beats, zero at host beats k x 12, right first; gains L = g (1 - p) / 2, R = g (1 + p) / 2, p = 0.504 sin; g = 0.446 x (L + R). At the centre each side gets 0.223, at the extremes 0.335 / 0.111 | level of L and R of single echoes |
| LFO clock | the host's position: starting at beat 90 moves both LFOs by 10 beats; 120 BPM scales both periods; with the host stopped they run free from the moment the plugin opens | three renders (`fwd.py`) |
| level | linear from -46 dBFS to the limiter | impulses at 0.5 / 0.05 / 0.005 |
| **limiter** | on each input channel, and on the delay's filtered output inside the loop: gain = min(1, 1.067 / level), level = sqrt(2 x mean of x^2), one-pole mean of 10 ms. A steady sine is held at 1.067 peak (+0.56 dB); 3rd harmonic at -36 dB while limiting. No limiter on the output (dry + echo reaches 1.24 on this track) | 110 Hz at 0.05 .. 3 (`sigs.sat`, `sigs.lim`); the law fitted on the dry path (`limfit.py`, error -35 dB of what the limiter removes), its place by trying four places in the model (`sim2.py`) |
| silence | the block after exact digital silence at the input is faded in over the host's block (dry and echo); the echo tail is cut to exact zero around -80 dBFS | isolated impulses (`iso.py`) |
| self noise | none (silence in, exact zeros out) | |

Two findings matter for this track:

- **Resonance x feedback is above 1.** At the cutoff the loop gain is 0.5 x 2.2 = 1.1, so each repeat is louder there than the
  one before; only the moving cutoff (about 2 semitones per repeat) keeps it from ringing forever. With all modulation removed the
  plugin's echo grows 0.9 dB per repeat at the cutoff (measured). This is why a small error in Q or cutoff multiplies: the first
  graph, with the filter merely "close", gave -13 dB on noise; -20 dB with the filter exact but the constants from single echoes; -36 dB after fitting four constants on the whole loop.
- **The limiter works on this track.** Prism peaks at 0.95 / 1.00 per channel and L + R at 1.80; the loudest phrases (87, 159 s)
  push the loop over +0.56 dB. Plugin against itself with the input 20 dB lower (and its output 20 dB up): during the phrase at
  87 s the two differ by -22 .. -27 dB of the wet, second by second; during the quieter phrase at 75 s by -35 .. -40 dB.

Not relevant here: the wake-up fade (plugin with Prism's exact silences against Prism plus -160 dB noise: -116 dB), the
input limiters (no channel reaches 1.067), the tail cut.

## The graph

All nodes 2 channels; the echo runs on channel 1. `gen_snippet.py` builds exactly this (20 nodes, 24 cables; layout on a
460 x 430 grid, no node on another), `graph.py` renders the same nodes offline.

```
audio
 src ─► ChannelMapper ─► LinearGain ─► Delay ─► AudioMerge ─► Delay ─► CompensatedSVF ─► CompressorPro ─┬─► ChannelDuplicator ─► LinearGain ─► AudioMerge ─► out
        L+R on ch 1      1/1.067       1 block   ▲ In2        561.05 ms  low pass          limiter       │   ch 1 on both         Gain ◄ pan LFO  ▲ In2
                                                 └──────── FeedbackNode (Gain 0.499) ◄───────────────────┘                                        │
 src ────────────────────────────────────────────────────────────────────────────────── dry, unity ─────────────────────────────────────────── In1 ┘
modulation
 Phasor (32.0286 beats, Sync To Transport) ─► UnaryOps Abs = u ─► Mapper ──────────────────────────────► Arithmetic (+) ─► Cutp
                                                               └► UnaryOps Invert ─► UnaryOps Square ─┬► Mapper ─────────► (In2 of the sum)
                                                                                                      └► Mapper ─► Res
 OceanodeLFO (cosine, 12 beats, Sync To Transport, Offset per channel) ─► Gain of the last LinearGain
```

| node | values | where they come from |
|---|---|---|
| ChannelMapper | Mapping [1, 1], Gaincomp [0, 0] | the echo is fed L + R |
| LinearGain | 0.93721 = 1 / 1.067 | CompressorPro's threshold tops at 0 dB; the loop runs 0.56 dB lower and the pan gains give it back |
| Delay (before the loop) | 1.45125 ms = 64 samples, Mix 1 | the FeedbackNode adds one server block to the loop; the main Delay is a block shorter, this one puts the first echo back in place |
| AudioMerge | 2 inputs | input + feedback |
| FeedbackNode | Gain 0.499 | Fdbk 0.5; 0.499 from the fit of the loop |
| Delay (in the loop) | 561.04875 ms = 562.5 - 1.45125, Mix 1 | 0.75 beat at 80 BPM minus the block |
| CompensatedSVF | Type 2 (low pass); Cutp and Res by cable | see below |
| CompressorPro | Threshold 0, Ratio 100, Knee 0, Attack 0.1 ms, Release 5 ms (the lowest), Rms 1, Rmswindow 0 (its 10 ms one-pole RMS, the plugin's own detector), Schpf 20, Lookahead off, Mix 1 | the plugin's limiter; with the 1.067 scaling the threshold is +0.56 dB |
| ChannelDuplicator | Idx [0, 0] | the echo on both outputs |
| LinearGain (pan) | Gain by cable from the OceanodeLFO | |
| OceanodeLFO | Hz 0.11111 (12 beats), Roundness 0.5 (cosine), Offset [0.41667, 0.91667], Min 0.117995, Max 0.357887, Sync To Transport | L = g (1 - p sin) / 2, R = g (1 + p sin) / 2 with g = 0.446 x 1.067, p = 0.5041; offsets = 80 / 12 -/+ 0.25 (REAPER is at beat 80 when the timeline is at 0) |
| AudioMerge (out) | 2 inputs: src, echo | dry at unity |
| Phasor | Beats 32.02856688, Min -1, Max 1, Phoff 0.995257, Sync To Transport | ramp = 2 frac(REAPER beat / 32.0286) - 1; Phoff = 2 frac(80 / 32.0286 - 0.00014) |
| UnaryOps Abs | | u: 1 at the lowest cutoff, 0 at the highest (a triangle) |
| Mapper (Cutp) | 0..1 -> 113.8022 .. 69.7804 | a + b u |
| UnaryOps Invert, Square | | (1 - u)^2 |
| Mapper (Cutp correction) | 0..1 -> 0 .. -1.9518 | c (1 - u)^2, added by Arithmetic (Addition) |
| Mapper (Res) | 0..1 -> 0.777802 .. 0.828025 | e + f (1 - u)^2 |

**Why Cutp and Res are curves.** CompensatedSVF's low pass and the plugin's filter are the same kind of biquad (two poles, double zero
at Nyquist, unity at DC), so for every cutoff there is one (Cutp, Res) pair that makes them identical; but the pair is not
"cutoff, constant Res": at 5.8 kHz the node needs Cutp 1.95 semitones lower and Res 0.828 instead of 0.778 (`design.py`, closed
form). The two Mappers on (1 - u)^2 follow those curves within 0.10 semitone and 0.002. With a straight Cutp and a constant Res the
bands were off by up to 2 dB and the residual was -13 dB.

**Fitted constants** (`gfit.py`, coordinate descent on real renders of the graph against the plugin's wet, pink noise, 46 s):
cutoff 69.986 + 43.597 x triangle (MIDI), Q 2.183, Feedback 0.499, cutoff LFO 3.4 ms late. From single echoes alone: 69.75 +
43.73, Q 2.22, 0.5, 0. The fit moved the residual from -19.7 to -36.6 dB. Everything else is as measured (wet 0.446, pan 0.5041,
delay 562.5 ms, limiter 1.067 / 10 ms).

**What B depends on** (`ohmboyz_params(sr=44100, block=64)`): the loop is the Delay plus one server block, so both Delay times are
computed from the server's Block Size and sample rate. With other settings pass them; a mismatch shifts every repeat by the
difference (64 samples of error = each repeat 1.45 ms further off). In the app the FeedbackNode runs before the nodes it feeds
(scFeedbackNode.h stops the ordering at its input), which is the one-block delay rendered here. The Cutp / Res curves also use the sample rate.

**A / A+** (`loop=False`): `ChannelMapper -> LinearGain -> Delay (1 sample) -> FilteredFeedbackDelay (562.4773 ms, Feedback 0.499,
Type 2, Mix 1, Cutp / Res by cable) -> CompensatedSVF (same cables; the UGen's output is taken before its own filter) -> CompressorPro
-> ...`. The UGen's loop is its delay + 1 sample, hence the 1-sample Delay in front. No block size involved. The limiter is then
outside the loop: the repeats are fed back unlimited.

## Proof, stage by stage

Full output: `proof_B.txt`, `proof_A.txt`, `proof_A_nolim.txt` (`proof.py`). Numbers for B.

1. **Single echo** (plugin state with Fdbk 0, graph with FeedbackNode Gain 0), pink noise: residual -41.8 dB, level +0.01 dB,
   bands within 0.04 dB. Impulse every second for 62 s, each echo fitted the same way on both: cutoff graph / plugin -1.7 cents on
   average (sd 3.3, worst 8.5), Q +0.007 (worst 0.02), wet gain 0.000 dB (worst 0.005), pan within 0.003. So LFO rate, depth and
   shape of both LFOs are the plugin's.
2. **Echo times and feedback** (impulses every 1.125 delays, 64 s): gain from one echo to the next -5.964 dB in the plugin, -5.981
   in the graph (50..110 Hz); level of echo 7 graph - plugin -0.10 dB. Energy centre of echoes 1, 2, 3 after the dry impulse:
   plugin 24812.36 / 49626.56 / 74439.63 samples, graph 24812.38 / 49626.69 / 74439.81. Wet residual -32.7 dB (single-sample
   impulses: the hardest signal for a null).
3. **Full state**: pink noise wet -35.9 dB (bands within 0.12 dB, residual per band -56 dB at 31 Hz to -27 dB at 8..16 kHz);
   noise bursts wet -36.4 dB. Whole output -34.6 / -34.8 dB: here the limit is the plugin's dry path, which is 4.05 samples late,
   not 4 (only visible above 4 kHz).
4. **Levels** (110 Hz bursts, echo of L + R = amp): echo peak / amp, plugin | graph: 1.000 | 1.000 up to amp 1.0; 0.854 | 0.841 at
   1.25; 0.711 | 0.701 at 1.5; 0.533 | 0.526 at 2; 0.356 | 0.350 at 3 (the graph limits 0.13 dB lower). Residual over the bursts
   -27.1 dB with feedback.
5. **Real material**: `prism.py` renders Reaktor Prism (`11_fx1.vstpreset`, the track's 48 notes, project 60..216 s; phrases at 75,
   87, 123, 135, 147, 159 s) to a wav; the same wav goes through the plugin and the graph.

   | phrase (8 s from its start) | wet residual | whole output | wet level graph - plugin L / R | peak plugin / graph |
   |---|---|---|---|---|
   | 75 s | -39.7 dB | -44.5 dB | +0.01 / -0.03 dB | 0.798 / 0.798 |
   | 87 s | -33.0 | -39.7 | -0.03 / -0.01 | 1.198 / 1.198 |
   | 123 s | -33.8 | -39.1 | -0.05 / -0.03 | 0.988 / 0.988 |
   | 135 s | -37.9 | -44.0 | -0.03 / -0.00 | 1.048 / 1.048 |
   | 147 s | -34.4 | -39.6 | -0.03 / -0.06 | 0.915 / 0.916 |
   | 159 s | -30.4 | -37.1 | -0.05 / -0.04 | 1.242 / 1.242 |

   Whole 156 s: wet -33.4 dB, whole output -39.6 dB; band levels of the whole output within 0.01 dB from 125 Hz up (-0.20 dB in
   63..125 Hz, where the echo has 47 dB less than its total). Tail, project 100..120 s: plugin -77.3 dBFS, graph -77.7 dBFS.

## What still differs, and why

- **Limiter ballistics.** CompressorPro has the plugin's detector, but then smooths the gain (attack 0.1 ms, release 5 ms at their
  lowest) and high-passes its key at 20 Hz; it limits 0.13 dB more on a steady sine. This is what is left on the loud phrases
  (-30 .. -34 dB) against the quiet one (-39.7 dB).
- **Cutp curve**: 0.10 semitone at worst from the exact one; LFO timing fitted to 3.4 ms. Residual of the linear part: -36 dB on noise, -46 dB on Prism.
- **Above 8 kHz** the plugin loses a little more per repeat (-0.6 dB at 12 kHz, -1.7 dB at 16 kHz against a pure biquad); the
  graph does not. The echo has almost nothing there (the filter never opens beyond 5.8 kHz).
- Not reproduced on purpose: 4 samples of latency (dry and echo alike), the fade-in after digital silence and the tail cut near
  -80 dBFS (both tied to the host's block, inaudible here), the limiter on each input channel (needs a channel over +0.56 dB).
- The plugin's LFOs follow the host position; the graph's follow the timeline through Sync To Transport with the 80-beat offset
  written into Phoff / Offset. If T0 or the tempo in gen.py change, `OHM_BEAT0` / `OHM_BPM` must follow. With the transport
  stopped the graph's LFOs stand still (the plugin's run free).
- **Not checked in the app**: node JSON keys were taken from saved presets of the same node types (`Sync_To_Transport`,
  `Time_Source` from other SynthDef nodes; Phasor and OceanodeLFO have no saved example with them), and the transport anchors'
  timing in the app.

## What a new or changed SynthDef would add (none made in the repo)

1. **An echo with the limiter inside its loop** (FilteredFeedbackDelay plus `gain = min(1, T / sqrt(2 x onepole10ms(y^2)))` on the
   filtered signal before it is fed back and output). Measured with the sample-level model (`sim2.py`, the limiter exactly as
   fitted, no extra ballistics) against the plugin on Prism, project 74..94 s: **-37.9 dB** wet, against -34.6 dB for B, -29.7 dB
   for A+ and -25.3 dB for A on the same span. It would also replace seven nodes by one and remove the block-size dependency.
   Model only: not built as a UGen.
2. **A filter node with the plugin's law**: the `ZdfSVF` UGen exists (ugens/OceanodePrimitives) but only inside other SynthDefs.
   As a node (cutoff, Q) it needs a straight triangle and a constant Q: the five shaping nodes and the 0.10-semitone fit error go
   away. Gain not measured; from the numbers above at most a few dB on the linear part, which is already at -36 .. -46 dB.
3. **Two LFO bugs found on the way** (measured on the installed builds; sclang evaluates binary operators left to right):
   `OceanodeLFO` with Roundness below 0.5 outputs `(tri (1 - b) + cos) b`, which is 0 at Roundness 0 (no triangle at all);
   `LFO` with Shape Triangle gives 4 x (1 - x) on the rising half (0.36 at phase 0.1 instead of 0.2). With either fixed, the
   Phasor + Abs pair becomes one node. Also seen, not investigated: the installed `Compressor2` passed a +6 dB sine unchanged
   with Slopeabove 0.

## Files

| | |
|---|---|
| `gen_snippet.py` | `ohmboyz_params`, `ohmboyz_graph` for gen.py (not applied); run it to print every node's values and check the layout |
| `graph.py`, `scg.py`, `design.py` | the same graph offline with the installed builds (audio cables as `_sel` / `_ar` controls, Sync To Transport as one anchor) |
| `ob.py` | the plugin offline with the state; `patch()` writes a state with settings changed |
| `proof.py`, `compare.py`, `proof_*.txt` | all comparisons above |
| `sigs.py`, `fwd.py`, `loop.py`, `iso.py`, `prism.py`, `plugin_renders.py` | test signals, the Prism render, the plugin renders |
| `fit.py`, `traj.py`, `limfit.py`, `sim.py`, `sim2.py`, `simfit.py`, `gfit.py` | measurements, the sample-level model, the fits |
| `state.json`, `names.json`, `notes11.json`, `gfit_a.json` | the state's settings, the plugin's parameter names, the track's notes, the fitted constants |
| `setup.sh` | makes a working copy that can render (host SynthDefs, copies of the installed builds, patched states) |

To repeat: `./setup.sh <scratch folder>`, then there `python3.13 sigs.py; python3.13 prism.py; python3.13 plugin_renders.py;
python3.13 proof.py B` (numpy needed; about 15 minutes; `proof.py A` and `proof.py A nolim` for the other columns).
