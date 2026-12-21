# SuperSaw (SynthDef, Source/Analog)

Seven detuned saws (JP-8000 detune and mix curves). Controls: Pitch, Mix (side saws' level, 0..1), Detune (0..1), Levels, FM In, tremolo (Tremf/Trema), vibrato (Vibf/Viba), Reset, Phase Mode (Random: every restart draws new phases; Fixed: every note identical, what a reese needs), Phase Spread.

- It has no gate and no envelope: it sounds at its Levels. To play notes, drive Levels from the note's gate (the timeline's Gate at a velocity such as 0.6; Levels glides 1/30 s) and Pitch from the note's pitch.
- Its N Chan is its voice count; one fixed voice (N Chan 1) is cheaper than six AnalogBox oscillators for a held supersaw bass.
- Mono out (N Chan 1) into a stereo Mixer Pro strip: set the strip's Adapt to Wrap, or it plays on one side only.
- A static Filter4Pole low-pass after it (e.g. cutoff 64, Q 0.9) shapes it without any pitch bend (no envelope on the filter).
