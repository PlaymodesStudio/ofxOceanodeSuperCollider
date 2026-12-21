# Filter4Pole (SynthDef, Effect/Filter)

A 4-pole low-pass or high-pass (BLowPass4 / BHiPass4) with a dry/wet Mix. Controls: Cutp (cutoff as a MIDI note, 20..135; 64 is about 330 Hz, 84 about 1 kHz), Q (0.1..4), Type (LowPass/HighPass), Mix, FM In.

- Q is the filter's reciprocal Q: smaller values resonate more (0.1 is sharp), 1 is flat-ish, larger is softer.
- A cutoff moved fast (a sample-and-hold, an LFO) gives a stepped or wobbling tone; a static one is a plain tone control.
- Same quirk as any 4-pole low-pass: a cutoff at or below the notes' fundamental bends the perceived pitch and thins the note.
