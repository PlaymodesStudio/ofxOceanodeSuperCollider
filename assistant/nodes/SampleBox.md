# SampleBox (sampler kit)

A kit of 1-16 pads, each with its own sample, sound (region, Resample/Stretch, Reverse, envelopes, filter, modulation) and its own mixer channel inside the node (Level, Pan, Mute, Solo, EQ, Compressor, Saturator, Echo, Reverb, Stereo image; each effect exists only while on). A Drum Grid row plays one pad (row pad n = pad n).

- Gates are levels: a hit's velocity is the gate level. One-shot plays the region once; Gate mode holds while the gate is high; pads in the same Choke group cut each other; mono pads choke the previous note in 5 ms.
- Hit Pitch (semitones from the pad's tuning) and Duration (multiplies the pad's decays) come per hit from the Drum Grid.
- Reverse plays the file backwards: a reversed swell must be placed so its end (the peak) lands where the hit should be.
- Tempo: Fit makes a region last N beats (Resample: pitch follows like tape; Stretch: it does not); Sync To Transport keeps a break in phase with the bars.
- Outputs: Out (all pads mixed) and Pad n (each alone). Usually one strip for the whole kit, so balance inside the kit is the pads' Levels.
- Pad samples come from the sample libraries (see the library note) or Freesound.
