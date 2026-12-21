# PolyComb (comb-resonator synth)

Polyphonic, N voices -> N channels. Per voice: amp and mod envelopes (Drone mode holds the gate), an oscillator bank with FM, a filter, a comb resonator (follows the note or a fixed pitch), ring modulator, post filter, sine shaper. Effects after the voices: EQ, Blur (allpass smear), echo, SpaceMaster reverb. Shared modulation with 14 targets.

- Its oscillators and combs take their pitches from pitch maps (Osc Map, Comb Map), by default a fixed table on C. With "Follow input" on, a map builds its scale from the notes held now (the held notes' pitch classes, rooted on the lowest), kept through the release: the voices then sit inside the played chord instead of rubbing against it.
- Without Follow input, many voices can land outside the chord (measured once: 9 of 16 voices off each chord).
- Good for drones and clusters in the upper register; long notes (whole chords of 8-24 beats).
