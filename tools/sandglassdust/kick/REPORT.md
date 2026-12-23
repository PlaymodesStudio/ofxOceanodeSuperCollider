# KICK (REAPER track 2): `kick_bestia_espills.ens` → SynthDef `KickBestia`, Model "Ensemble"

Everything here is in `/private/tmp/claude-501/s/082639364471/scratchpad/sgd/kick/` (called KICK below).
Nothing was changed in the addon repo, in the app's data, or in git. Not run in the app: all proofs are offline renders (scsynth -N).

**Result in one line.** One existing SynthDef, `KickBestia`, with a new `Model` switch set to `Ensemble`, plays the track's 21 notes with a residual of **-35.6 dB** against Reaktor, which is exactly what two Reaktor renders leave against each other (**-35.6 dB**, Reaktor alone vs REAPER's stem): the ensemble has free-running noise in its first 50 ms. With the noise averaged out of Reaktor the SynthDef's fixed part sits at **-49.9 dB**. At the new controls' defaults (`Model` = Classic) the new build gives the **same samples** as the old one (max |difference| 0).

Marked "(inferred)" = not measured.

---

## 1. What the ensemble does

Decoded with the extractor (`KICK/kick.json`, readable tree `KICK/tree.txt`), then every stage measured on Reaktor renders (the track's state patched one control at a time; scripts `p1.py` … `p11.py`, fits `fit*.py`, the resulting numerical model `ens.py`).

Monophonic: a new note restarts everything and cuts the one before (measured: -46.6 dB against a restart model, -4 dB against a polyphonic one). The note's length does nothing (20 ms, 375 ms and 2.5 s notes differ only by their noise). Velocity is only a gain on the output, exactly linear (waveform / velocity identical at 8, 32, 64, 96, 127).

Signal flow (Instrument → `ch1` / `Kick 2` → `Destroy` → `Filter` → `Delay` → Stereo Amp/Mixer):

| Stage | Module(s) | What it does (measured unless noted) |
|---|---|---|
| Pitch | Note Pitch + 12 × fader 91 − 60 + fader 92 + fine + (MIDI controller − 50)/10 | note + **0.2000** semitones (measured on 13 notes to 5 decimals). 12·5 − 60 = 0, fader 92 = +3, the stored controller (state id 86 = 22/127) gives −2.8 (inferred from id 86; the sum is measured). The "fine" fader's 0.0079 is not there. |
| Pitch envelope | `D` (tune, p decay) into the oscillators' **F** (linear Hz) input | f(t) = midicps(note + 0.2) + tune · e^(−t/τ), tune 300 Hz, τ **27.54 ms** (fader formula 10^(28.819/20) = 27.60 ms). Not scaled by velocity. |
| Body | `Tri Sync` (A = harm = 4, synced by the gate) → Core cell `Parabol Sat` (L = 2.1) | triangle of amplitude 4, restarted at every note (1.3 samples into its cycle on the first sample), through y = x·(1 − \|x\|/8.4), \|x\| ≤ 4.2 |
| Body envelope | `HR` (A = fader 82, H = "decay", R = fader 83) | level 0.7, held **149.7 ms** (formula 148.99), then e^(−t/τ) with τ **595.3 ms** (formula 601.9; the tail is a pure exponential, 595.2–595.6 ms on three notes). Ignores note off and velocity. |
| Low noise | `Noise` → 1-pole LP at pitch 40 (82 Hz) × 0.025, added to the body before the envelope | −75 dB under full scale in the result; the Noise module is 1.55 dB under ±1 uniform noise |
| High-pass | `HP/LP 1-Pole` at the note's pitch | one-pole, corner = the note's frequency (measured corner / note = 0.9996) |
| Click | `Pulse Sync` (same P and F, W = 0.6, synced) × `HR` (A = 12 × pulse, H = Log(100/(tune + f)), R open) | pulse with no DC: −0.4 for the cycle, +1.6 for the fifth of it that ends at mid-cycle; its edges are averaged over one sample. Amplitude 12 × 0.4646 = 5.575, held 100/(300 + f) ms = a tenth of the first cycle (0.30 ms), then τ 1.00 ms. |
| Clipper | `Mod. Clipper`, M = 1 | body + click clipped at ±1 (the body alone reaches 1.47, so the kick is clipped for its first ~380 ms: computed from the model) |
| Noise burst | `D` (A = `Random` at pitch 140, D = 24) × `Noise` → 1-pole LP at pitch 88 (1397 Hz), added **after** the clipper | white noise × random steps, τ 15.9 ms, −32 dB in the first 10 ms of the result. This is the part that differs between any two renders. |
| eq | `HP/LP 1-Pole` LP at pitch 127 − eq | at eq 0 it does almost nothing (coefficient 0.993). Law measured at eq 30 / 60: the one-pole moves 2πf/sr of the way per sample (0.3164 and 0.0559). |
| Low shelf | `Low Shelf EQ` P = 48, +3 dB | first order, pole 110 Hz / zero 153–155 Hz (= 130.8 Hz ∓ half the boost), DC gain 1.40–1.41 |
| × velocity | `Separator` of the gate | × velocity/127 |
| Destroy | amount 0, switched on | a plain gain. Its mixer says +1 dB (1.122); the whole chain's measured gain is **1.0758** (one constant: I did not find where the 0.36 dB goes). |
| Filter | `Multi 2-Pole` LP, cutoff P = 120 (+ up to 0.945 semitone from its envelope), resonance 0 | wide open: behaves as two one-poles that each move 0.80 of the way per sample (fitted on the click's edges and on the noise's spectrum; the envelope's 0.945 semitone is not modelled) |
| Delay | position fader 0 | dry (bypassed) |
| Output | Stereo Amp/Mixer, −6.856 dB, pan +0.008 | × 0.4542, L = R exactly (max L − R = 0) |

Inferred, not measured: the modules' port orders (they are the ones that make every measurement above come out); that the LFO (amount 0) and the unconnected `ADR` do nothing.

**The track's state** (`presets/2_fx1.vstpreset`, read with `pcstate.state_records`; it equals the ensemble's saved values):

| id | control | value |
|---|---|---|
| 69 | tune | 1.0 → 300 Hz |
| 72 | p decay | 0.10236 → 28.819 → 27.60 ms (measured 27.54) |
| 71 | decay (hold) | 0.33858 → 43.465 → 148.99 ms (measured 149.71) |
| 83 | release | 0.88976 → 55.591 → 601.9 ms (measured 595.3) |
| 82 | body level | 1.0 → 0.7 |
| 73 | pulse | 0.4646 |
| 74 | harm | 0.0 → 4 |
| 75 | eq | 0 |
| 70, 91, 92, 86 | fine, octave, semitone, controller | → note + 0.2 |
| 79 | LFO amount | 0 (off) |
| 87, 88 | Destroy amount, on/off | 0, on |
| 37, 38, 39, 44 | Filter resonance, mode, cutoff, envelope amount | 0, LP, 120, 0.945 |
| 67 | Delay position | 0 (dry) |
| 23, 21 | master level, pan | −6.8556 dB, +0.008 |

**The track's notes** (60..216 s): 21 notes, all velocity 96, all 0.375 s long, never closer than 3 s: pitch 25 × 16, 23 × 4, 30 × 1. Each note: phase reset, 335 Hz falling to 35.05 Hz (31.23, 46.79), click in the first 1.5 ms, noise burst over the first ~50 ms, full level for 150 ms, then a 595 ms exponential (still −39 dB at 2.85 s, cut by the next note).

---

## 2. The replacement: one node

`SC KickBestia*` with the proposed SynthDef (section 3). No other SynthDef is needed.

| Node parameter | Value | From |
|---|---|---|
| Model | 1 (Ensemble) | new switch; 0 = Classic = today's sound |
| Pitch | note **+ 12** (37, 35, 42) | see Fine |
| Fine | **−11.8** | +0.2 semitones (above) − 12. The node clamps Pitch to its range 24..60 (`applyInRange` in `scSynthdef.cpp`), and the track has note 23: so the notes go in an octave up and Fine brings them back. Measured the same as Pitch = note, Fine 0.2 (−92.8 dB). |
| Gate | 96/127 = 0.7559 while the note is held | the gate's level is the velocity (Ensemble only; Classic still ignores the level) |
| Hitune | 300 | tune, Hz (the SynthDef's default) |
| Harmonics | 4 | harm = 4 + 36 × id 74 |
| Sweep | 27.54 | ms; formula 10^((28 + 8 × id 72)/20) = 27.60, measured 27.54 |
| Hold | 149.71 | ms; formula 10^((35 + 25 × id 71)/20) = 148.99, measured 149.71 |
| Release | 595.34 | ms; formula 10^((20 + 40 × id 83)/20) = 601.9, measured 595.3 |
| Drive | 0.7 | 0.3 + 0.4 × id 82 |
| Click | 0.4646 | id 73 |
| Eq | 0 | 127 × id 75 |
| Amp | **0.8081** | the master fader through Amp's curve: g = 10^(−6.8556/20) = 0.4542, Amp = ln(1 + g·(e⁴ − 1))/4 |
| Pitchcurve, Ampcurve, Pitchdecay, Ampdecay | unused in Ensemble | |

Sweep, Hold, Release, Drive, Click and Eq default to these values, so only Model, Fine, Harmonics, Amp (and the notes) really have to be set.

With these, each output channel is Reaktor's left (= right) output. The track fader (1.3788) stays where it is for the Reaktor version.
If the timeline writes the gate as 1 instead of the velocity, use Amp = ln(1 + g·(96/127)·(e⁴ − 1))/4 = **0.7413** (measured identical, −138 dB).

Channels: Reaktor's two outputs are identical. `N_Chan` 1 gives that exactly (one voice, to be sent to both sides). `N_Chan` 2 plays two voices with the same fixed part (max difference 0 with the noise off) but each its own noise burst: L − R is −26 dB under the hit in its first 50 ms, nothing after.

---

## 3. The proposed change to `synthdefs/Source/Percussion/kickbestia.scd`

- Diff (applies with `patch -p1` in the addon; checked on a copy): `KICK/kickbestia.diff`
- The whole proposed file: `KICK/kickbestia_proposed.scd`
- Compiled with the app's bundled sclang, 1 / 2 / 4 channels + metadata: `KICK/sc/new/KickBestia/` (old source built the same way: `KICK/sc/old/KickBestia/`; a test-only build with the noise off: `KICK/sc/quiet/KickBestia/`). Build: `KICK/sc/compile.sh runall.scd`.

What it adds: eight controls, all with defaults that leave today's sound: `model` (dropdown Classic:Ensemble, 0), `fine` (0), `sweep` (27.54), `hold` (149.7), `release` (595.3), `drive` (0.7), `click` (0.4646), `eq` (0). Classic's own lines are untouched except that `pitch = X.midicps` is written in two lines so the Ensemble can read the note. The Ensemble is built from stock UGens only (Phasor, Sweep, OnePole, Latch, WhiteNoise, LFNoise0, Select …) and `OceanodeLevelGate`, which the prelude already has. No new SynthDef, no new UGen.

**Null test, old vs new at the defaults** (`KICK/nulltest.py`, `KICK/extra.py`, log `KICK/log_null.txt`): random gates (levels 1 / 0.6 / 0.3), pitches, and random settings of all seven old controls, 10 s each:

| build | scores | max \|new − old\| |
|---|---|---|
| 1 channel | 10 | 0 |
| 2 channels | 8 | 0 |
| 4 channels | 4 | 0 |

The old source built here also equals the build installed in OceanAudio (max difference 0, 1 and 2 channels).

One trap on the way, worth knowing before anyone edits this file again: my first version read `gate` in the Ensemble too, and Classic changed completely (max difference 2.0). Classic's amplitude `EnvGen.ar` is the last reader of the gate's audio buffer, so scsynth writes that envelope into the gate's buffer and the envelope hears itself as its gate (the trap described in `Oceanode/oceanodeShare.sc`). Today's Classic sound depends on that. The Ensemble therefore reads the gate through its own `K2A`/`Select`; the comment in the source says so.

Cost: Classic and Ensemble both run whatever Model says. UGens 116 → 293 (1 ch), 168 → 514 (2 ch), 272 → 956 (4 ch); offline render time about 1.3–2.9 × the old build (noisy measure: other renders were running).

No node file named `*KickBestia*` exists under `apps/Playmodes/*/bin/data/Presets` or `.../Macros` (find), so no saved preset there plays this SynthDef today.

Two details of the Ensemble worth knowing:
- **Pitch without the glide.** `\pitch` reaches the synth lagged (1/30 s). Reaktor takes the note at once, and the click's timing depends on it. The Ensemble works out where the lagged control is going from its first step and uses that for the note (exact from the note's second block). Measured: notes whose pitch changes in the same message as the gate match the model as well as the others (−81 dB vs −84 dB).
- **A note starts on scsynth's block** (64 samples, ≤ 1.45 ms after its message), as for any SynthDef driven by values. In the proofs each SynthDef hit was moved back by its 1..63 samples to sit on Reaktor's sample.

---

## 4. Proof

Renders: Reaktor alone with the track's notes and state, `KICK/rk_song.wav` (two renders of it null exactly); the SynthDef, `KICK/sc_song.wav`; REAPER's stem `ref2/sgd_02_KICK.wav` with its fader (1.3788) divided out. Scripts `KICK/proof.py` (song) and `KICK/proof2.py` (64 hits per note), logs `KICK/log_song.txt`, `KICK/log_hits.txt`. The SynthDef's noise is random, so the last digit moves between runs.

To listen (song 71.5..100 s, nine hits): `KICK/ab_reaktor.wav`, `KICK/ab_synthdef.wav`, `KICK/ab_reaper_stem.wav`, `KICK/ab_difference_synthdef_minus_reaktor.wav`.

**Whole song, 21 hits, no gain or time fitting**

| pair | level | residual | correlation |
|---|---|---|---|
| SynthDef vs Reaktor alone | +0.000 dB | **−35.6 dB** | 0.99986 |
| SynthDef vs REAPER stem | +0.000 dB | **−35.6 dB** | 0.99986 |
| Reaktor alone vs REAPER stem (two renders of the same thing) | −0.000 dB | **−35.6 dB** | 0.99986 |

**Level per band, dB**

| band Hz | 20–60 | 60–120 | 120–250 | 250–500 | 500–1k | 1k–2k | 2k–4k | 4k–8k | 8k–16k |
|---|---|---|---|---|---|---|---|---|---|
| SynthDef − Reaktor | −0.00 | +0.01 | +0.01 | +0.01 | −0.01 | −0.04 | +0.12 | +0.23 | +0.40 |
| SynthDef − REAPER | −0.00 | +0.01 | +0.01 | −0.02 | −0.02 | −0.19 | +0.04 | −0.03 | +0.55 |
| Reaktor − REAPER | 0.00 | −0.00 | −0.00 | −0.03 | −0.01 | −0.15 | −0.07 | −0.26 | +0.15 |
| the band's level in Reaktor, re total | −0.7 | −10.9 | −12.9 | −18.5 | −26.3 | −36.1 | −37.3 | −42.3 | −48.4 |

**Per hit** (all 21 in `log_song.txt`): peak SynthDef − Reaktor +0.006 dB on average, 0.008 dB at most (0.5175 / 0.5171 on note 25, 0.5190 / 0.5186 on 23, 0.5113 / 0.5111 on 30); rms within 0.015 dB; residual −34.5 to −36.9 dB (mean −35.6); by stretch of the hit: −18 to −21 dB in 0–10 ms, −29 to −31 dB in 10–50 ms, −50 to −52 dB in 50–500 ms, −51 to −54 dB in 0.5–2.9 s.

**Is that the noise, or the model?** 64 Reaktor hits per note, 3 s apart as in the song (`KICK/rk_hits.npy`):

| | note 25 | note 23 | note 30 |
|---|---|---|---|
| one SynthDef hit vs one Reaktor hit, residual | −35.7 dB | −35.8 | −35.5 |
| one Reaktor hit vs another Reaktor hit | −35.7 dB | −35.8 | −35.6 |
| … in 0–10 ms: SynthDef / Reaktor-vs-Reaktor | −20.0 / −19.9 | −20.0 / −19.8 | −19.8 / −19.8 |
| … in 10–50 ms | −30.2 / −30.3 | −30.3 / −30.4 | −30.2 / −30.2 |
| **SynthDef with its noise off vs the mean of 64 Reaktor hits** | **−49.9 dB** | **−49.9** | **−48.8** |
| … 0–2 ms / 2–10 ms / 10–50 ms / 50–500 ms / 0.5–2.9 s | −35.4 / −38.1 / −45.6 / −52.5 / −53.5 | −35.9 / −38.0 / −46.3 / −52.0 / −54.5 | −32.0 / −37.8 / −45.5 / −51.8 / −51.1 |
| envelope, rms per 50 ms over 2.9 s, largest difference | 0.010 dB | 0.012 | 0.017 |
| tail time constant, SynthDef / Reaktor | 595.25 / 595.27 ms | 595.23 / 595.23 | 595.61 / 595.63 |

(The mean of 64 still holds Reaktor's noise at −41 dB in its first 10 ms, so the 2–10 ms figure is near that floor.)

**Pitch sweep**, frequency of each cycle between rising zero crossings, note 25:

| t ms | 2.0 | 4.9 | 8.6 | 12.8 | 17.6 | 23.2 | 29.8 | 37.9 | 48.0 | 60.8 | 77.1 | 97.4 | 121.3 | 147.7 | 175.4 | 203.6 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Reaktor Hz | 428.91 | 291.90 | 255.93 | 224.63 | 194.45 | 165.33 | 137.76 | 112.10 | 89.12 | 69.64 | 54.67 | 44.72 | 39.21 | 36.69 | 35.65 | 35.27 |
| SynthDef Hz | 430.78 | 291.78 | 255.84 | 224.52 | 194.32 | 165.29 | 137.72 | 112.09 | 89.10 | 69.63 | 54.67 | 44.72 | 39.21 | 36.69 | 35.65 | 35.27 |

The first value is the half-millisecond "cycle" the click makes (its crossing sits 0.4 sample apart); from the second on they agree within 0.13 Hz, and cycle start times within 0.39 samples (0.63 on note 23, 0.27 on note 30).

**The noise itself** (hit − mean of hits), note 25, rms per 10 ms in dB:

| | 0–10 | 10–20 | 20–30 | 30–40 | 40–50 | 50–60 | 60–70 | 70–80 ms |
|---|---|---|---|---|---|---|---|---|
| Reaktor | −32.27 | −37.50 | −43.11 | −48.51 | −54.03 | −59.35 | −64.63 | −69.41 |
| SynthDef | −32.28 | −37.77 | −43.35 | −48.67 | −54.29 | −59.67 | −64.64 | −69.66 |

Burst spectrum SynthDef − Reaktor, eight bands 0–22 kHz: −0.3 −0.4 −0.8 −0.4 +0.1 −0.0 +0.2 +0.6 dB. Noise under the note, 200–600 ms: Reaktor −75.4 dB, SynthDef −75.8 dB (the note is at −11.8 dB there).

**SynthDef vs my numerical model of the ensemble** (`ens.py`, noise off, `t1.py`): −84.3 / −81.4 / −84.2 dB on notes 25 / 23 / 30, i.e. the SynthDef computes what the model says.

### What still differs, and why

1. **The noise burst cannot null**: Reaktor's Noise and Random modules run free, so two Reaktor renders differ by the same −35.6 dB (−20 dB in a hit's first 10 ms). The SynthDef's burst matches in level (0.3 dB), decay and spectrum (0.8 dB), not in its samples.
2. **The fixed part is at −49.9 dB, not lower.** What is left is in the first 2 ms (−32 to −36 dB there): the exact shape of Reaktor's oscillator edges (I average each edge over 1.07 samples; Reaktor's own anti-aliasing is not known) and the open Filter macro, which I replaced by a fit (two one-poles) and whose 0.945-semitone envelope I left out. It shows as +0.2 dB at 4–8 kHz and +0.4 dB at 8–16 kHz, in bands 42 and 48 dB under the kick. From 50 ms on the residual is −52 dB.
3. **Measured constants that I cannot derive from the faders**: hold 149.71 ms (formula 148.99), release 595.3 ms (601.9), sweep 27.54 ms (27.60), gain 1.0758 (Destroy says 1.122), oscillator lead 1.315 samples, Noise 1.55 dB under full scale. They are in the SynthDef as measured.
4. **Only this state is proven.** Checked away from it: velocity (linear), three notes, Eq at 30 and 60 (the one-pole's law), a retrigger at 0.3 s. Not checked: Hitune, Harmonics, Drive, Click, Sweep, Hold, Release away from the track's values in the SynthDef against Reaktor (the model follows the decoded structure there), and nothing of the ensemble's LFO, Filter (closed or resonant), Delay or Destroy above 0, which the SynthDef does not have.
5. **Not measured**: any sample rate but 44.1 kHz (the lead and edge constants are in samples); the app itself (node, timeline, Voice Mode, mixer). In the app a note starts on a 64-sample block.

---

## 5. Node JSON for the generator (not applied anywhere)

Parameter names as the node shows them. `Model` is a dropdown (saved as an integer, like `Filtertype` in existing presets); the vector controls take one value for all channels. The timeline part follows the MONARK branch of `gen.py` (pitch + gate bindings, no velocity binding): that the piano roll then writes the note's velocity as the gate's level is **inferred** from that branch, not tested; if it writes 1, use the second Amp.

```python
import math
MASTER = 10 ** (-6.855577230453491 / 20)                     # the ensemble's master fader (state id 23)
amp_of = lambda g: math.log(1 + g * (math.exp(4) - 1)) / 4   # KickBestia's Amp curve, inverted
OCT = 12                                                     # Pitch is clamped to 24..60 and the track has note 23

kick_node = {
    "N_Chan": "1",                 # one voice = Reaktor's L = R; "2" gives each side its own noise burst
    "Model": 1,                    # Ensemble
    "Pitch": [25.0 + OCT], "Gate": [0.0],
    "Fine": [0.2 - OCT],           # +3 semitones, controller 22 -> -2.8, and the octave back
    "Hitune": [300.0],             # tune
    "Harmonics": [4.0],            # harm
    "Sweep": [27.54],              # p decay, ms (measured)
    "Hold": [149.71],              # decay, ms (measured)
    "Release": [595.34],           # release, ms (measured)
    "Drive": [0.7], "Click": [0.4646], "Eq": [0.0],
    "Amp": [round(amp_of(MASTER), 4)],                        # 0.8081 (0.7413 = amp_of(MASTER * 96 / 127) if the gate is written as 1)
    "expanded": True,
}

# in the per-track loop, instead of the `idx in (2,3,4,5)` branch for idx == 2:
#   mc.add('SC KickBestia*', 1, kick_node, X(0)); mc.add('Router ScBus', 1, router_out(), X(1))
#   mc.cable('SC_KickBestia*_1', 'Out', 'Router_ScBus_1', 'Value')
#   ttl = track(STRIPNAMES[idx], idx, channelSource='SC_KickBestia*_1', channelCanvas=canvas)
#   bp = binding('%s::SC_KickBestia*_1/Pitch' % canvas, VF, '37'); bg = binding('%s::SC_KickBestia*_1/Gate' % canvas, VF, '0')
#   ttl['bindings'] += [bp, bg]            # + the noteGroups entry as in the MONARK branch (velocity "")
#   notes: "pitch": int(p) + OCT, "velocity": v / 127.0 (not (v + 0.5) / 127: the gate's level is the gain), start / duration as note_lane writes them
#   strip level: the level that puts the node's one channel on both sides at tr['vol'] (1.3788), as the Reaktor version's L = R had it
```

---

## Files

| | |
|---|---|
| `KICK/kickbestia.diff`, `KICK/kickbestia_proposed.scd` | the change, and the whole file |
| `KICK/sc/new/KickBestia/` | compiled: `KickBestia1/2/4.scsyndef`, `KickBestia.scsyndef`, `KickBestia.txarcmeta` |
| `KICK/sc/old/`, `KICK/sc/quiet/` | the old source built here; the proposed one with its noise off (tests only) |
| `KICK/nulltest.py`, `KICK/extra.py`, `KICK/log_null.txt` | null test and its log |
| `KICK/proof.py`, `KICK/proof2.py`, `KICK/log_song.txt`, `KICK/log_hits.txt` | the comparisons of section 4 |
| `KICK/ens.py` | the ensemble as a numerical model (the reference the SynthDef was written from) |
| `KICK/rk.py`, `KICK/scr.py` | offline Reaktor / SynthDef renderers used by everything |
| `KICK/tree.txt`, `KICK/kick.json` | the decoded ensemble |
| `KICK/p1.py` … `p11.py`, `fit*.py`, `noise*.py`, `fr.py` | the measurements behind section 1 |
