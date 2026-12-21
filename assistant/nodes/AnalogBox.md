# AnalogBox (subtractive synth)

Polyphonic, N voices -> N channels. Per voice: up to 6 oscillators (MorphOsc: Width / Skew / Round morph a saw, pulse, triangle and sine; octave, semitones, cents, ratio, hard sync to osc 1, FM from any osc), noise, ring 1x2, up to 4 filters in series or parallel (AnalogFilter: SVF or ladder, 2 or 4 poles, LP/BP/HP/notch or comb; drive, saturation, feedback; a high-pass before the first), then the amp envelope. Effects after the voices: shaper, saturation, ring, shifter, chorus, EQ, echo, SpaceMaster reverb.

- Cutoff and Key Track: Cutoff is a MIDI note (0..140). Key Track 1 moves the cutoff with the note (a fixed distance above it), 0 keeps it fixed.
- Modulation matrix (the shared scModulation): sources LFO 1-8 (index 0-7), Env 1-4 (8-11), Velocity (12), Random per note (13), External 1-8 (14-21), Voice index (22). Targets (19): Pitch, Slave Pitch, Width, Skew, Round, FM, Noise, Cutoff, Reso, Drive, Filter Fb, Amp, Pan, Cutoff 2, Reso 2, Cutoff 3, Reso 3, Cutoff 4, Reso 4. A matrix cell's index is source x 19 + target (Env 2 -> Cutoff = 9 x 19 + 7 = 178).
- Quirk, measured: a 4-pole low-pass whose cutoff an envelope sweeps down to or below the note's pitch adds a growing phase lag, heard as the note sliding (about a semitone flat, then a rising glide), though the pitch never moves. Keep the cutoff's resting point well above the notes (e.g. Key Track 1 with the cutoff about two octaves above) and let the envelope add on top, or use 2 poles. Fast filter snaps with high resonance also read as a pitch blip.
- For a bass that should not move in pitch: Drift 0, no vibrato, nothing routed into Pitch, resonance low.
- A pure sine sub: one oscillator at Round 0.5 / Skew 0, filters and effects off.
- Factory sounds and snapshots exist; Snapshot 0 means recall nothing.
