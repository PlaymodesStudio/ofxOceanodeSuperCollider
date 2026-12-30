# Neuro bass: how it is made, with VSTs and with this engine's synthdefs

Neuro (neurofunk drum'n'bass, the heavier dubstep and halftime) is a mid bass that moves, talks and stays tight. It comes from processing more than from oscillators. Keys below are lowercase synthdef controls; get_node gives each exact spelling and range.

## The architecture (always)

- **Split the bass in layers.** Sub: a clean mono sine below about 100-150 Hz, playing the same notes, never distorted, never widened. Mid: the neuro part, high-passed at about the same crossover (100-150 Hz), where all the distortion and movement happen. Optional top: noise, crackle or a band-passed copy above about 3 kHz. ReeseBass does this inside (\xover, \sub); with separate nodes, high-pass the mid layer and give the sub its own strip.
- **Serial processing: distort, filter, distort again.** A moving filter or notch before a distortion turns into moving harmonics after it; each round adds detail. Two or three rounds is the classic chain, with a filter between each.
- **OTT at the end of the mid chain.** Upward plus downward multiband compression brings every detail forward and makes the sound dense; depth 0.4-0.8. It raises noise and hiss too: gate or shorten notes.
- **Movement must be in time.** LFO rates as tempo divisions: Hz = BPM / 60 x steps per beat (at 174 BPM: 1/4 = 2.9 Hz, 1/8 = 5.8, 1/16 = 11.6, 1/8 triplet = 8.7). Retrigger LFOs and envelopes at each note so every hit has the same shape (ReeseBass \retrig Reset).
- **Tune the resonant things.** Comb filters, flangers and resonant peaks must follow the note's pitch (cable the note pitch into their pitch control, or a fixed offset from it), or they fight the key.
- **Mix:** sub mono (mixer mono_below ~120-150 Hz), the bass ducked by kick and snare (duck_by), stereo width only above ~200 Hz, harsh 2-4 kHz peaks notched, a limiter or clipper after.

## Sound families and their recipes

- **Reese:** two or more detuned saws (5-25 cents), beating. Moving notches or a phaser through them, then distortion and a low-pass. ReeseBass is this whole chain: \unison 2-3, \detune 10-25, \notchdepth 0.6-0.9, \notchrate synced or slow, \drive 12-24 with \curve Tanh or Fold, \cutp moved by an LFO or envelope cabled in, \drive2 6-12, \ott 0.5-0.8, \retrig Reset for neuro, Free for an old jungle reese.
- **FM growl:** a 2-operator FM with the index moved by an LFO or envelope: the classic "yoy/growl". FM2op: \cratio 1, \mratio 1 or 2 (odd ratios like 3 sound metallic), \mfeedback 0.1-0.4 for grit, cable a tempo LFO into \index (2-8). Then MultibandDrive (\lowtype Clean, \midtype Fold with \middrive 12-24, \hightype Hard), FormantFilter, OTT.
- **Talking / vowel bass:** a formant filter swept between vowels. FormantFilter: \vowel 0-5 (A E I O U A) cabled from an LFO or an envelope per note, \voice Tenor or Bass, \res 4-12, \drive 0.3-0.6. Sweeping A -> O -> U reads as "yoy"; A -> E as "wah-ee".
- **Sync zap / screech:** hard sync with the slave's pitch swept down at each note. SyncPro: \ratiostart 8-16, \ratioend 1-2, \sweeptime 0.05-0.2, \sweepmode Once (zap) or Loop at a tempo division (rhythmic tearing), \drive up, then Roar or MultibandDrive.
- **Metallic / robotic:** a comb or flanger tuned to the note with high feedback after the distortion. CombFeed: \pitch = the note (or +12/+19), \feedback 0.6-0.9 (negative for a hollow odd-harmonic tone), \mix 0.3-0.6, \postlpf to tame it. FlangerPitch, ColorComb and PhaserPro (\stages 8-12, \feedback 0.5-0.8, \rate synced) for swirling.
- **Gnarl and grit:** FreqShifter with small shifts (\freqshift 1-20 Hz) for a restless, inharmonic movement, large ones for clang; RingMod with a pitch tracking the note; SubharmonicShaper for growling octaves below; Decimator or SignalDestroyer on the highs only (after a split) for digital crunch; Roar (drive, bias, its feedback section) for tearing distortion; ChebyShaper and WaveFold / SergeFoldOs for bright folded harmonics.
- **Wobble (dubstep classic):** a low-pass on a saw or square with its cutoff on a tempo LFO (1/4, 1/8, triplets), resonance moderate, distortion after. LadderFilter or SatFMFilter (\lppitch cabled, \dbdrive up) give the most character; Filter4Pole is clean.
- **Pitch envelopes:** a fast drop of an octave or more in the first 30-80 ms adds punch; a slow dive at the end of a phrase is a classic fill (glide notes, or an envelope into pitch).

## Building it here

- **AnalogBox** is the richest native neuro synth: osc 1 saw, osc 2 a square or saw at ratio 2 with FM from osc 1 and hard sync, Slave Pitch driven by Env 2 (zap) or an LFO; filter 1 a driven ladder LP, filter 2 a comb; matrix LFOs into FM and Cutoff at tempo rates; its shaper and saturation, then OTT and MultibandDrive after the box. Remember Env1 -> Amp is its VCA (AnalogBox.md).
- **Dedicated synthdefs:** ReeseBass (complete reese), SyncPro (sync), FM2op and FMFeedback (FM), FMFormant and Formants (vowel sources), BuzzBass, IkedaBass (clean phase-modulated sine pair for the glitch side), SawOS / SquareOS (oversampled raw waves to distort), SuperSaw (wide layers, never on the sub).
- **Chain to start from** (a mid layer, the sub on its own track): source -> MultibandDrive -> FormantFilter or LadderFilter (moving) -> Roar or a second MultibandDrive -> CombFeed (tuned) -> OTT -> PhaserPro (subtle) -> EQ/high-pass at the crossover.
- **Modulation:** MorphLFO / LFO nodes cabled into the controls (they run at audio rate), Envelope triggered by the gate, RandomValues and SampleAndHold for stepped per-note variation, the timeline's curve lanes for slow moves, per-note cutoff (Notecut) where an instrument has it. Every node above that ends in \cutp, \pitch, \vowel, \index or \ratiomod accepts a cable.
- **Taste (this user):** the WaspBox growl was rejected in the drum'n'bass song; prefer ReeseBass, FM2op chains or AnalogBox for neuro there. Make a change at a time and ask; the user's ears judge.

## With VSTs (SC VST node; get_node lists a plugin's parameters, set_controls sets them)

Installed: Serum 2, Vital, Massive X, Massive, Diva, Sylenth1, TyrellN6, OSCar, Reaktor, Absynth, Dexed (FM), Pure SUB (sub), TDR Kotelnikov, Valhalla reverbs. No OTT plugin: use the OTT synthdef after the VST.

- **Serum 2 / Vital (wavetable):** the standard neuro synths. Wavetable position on a tempo LFO, warp modes (FM from the other oscillator, sync, bend, remap/phase distortion) on an envelope or LFO, oscillator B a sine as FM source, filter types comb/phaser/formant for movement, distortion and multiband compression in the FX rack, then resampling. Vital is the one to automate freely; Serum 2 for its wavetables and warp modes.
- **Massive X / Massive:** wavetable scanning and the "performer"/stepped modulators for rhythmic movement; strong for growls and reese.
- **Diva / TyrellN6 / Sylenth1:** analog reese (two detuned saws, a driven ladder filter); feed them into the native distortion and OTT chain.
- **Dexed:** DX7-style FM growls (algorithm with a modulator on the carrier, feedback, an envelope on the modulator's level).
- Whatever the synth: keep the sub separate (Pure SUB or a sine), process the mid layer with the native chain, and tempo-sync every LFO.
