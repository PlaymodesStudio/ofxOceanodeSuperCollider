# Sound palette: what this user's recent songs use (Dec 2026)

Instruments and library macros that worked in the user's songs, with what to know before using them.

- **Drums: samples first.** For acoustic sounds (ride, brushes, jazz kick, rim) the user prefers real samples on a SampleBox, from their own library (~/Documents/SAMPLES) before Freesound. Modelled drums (PhysicalBox ride and brushes) were rejected as unrealistic, so were written ratchet rolls. Before blaming a hit's timing, check the sample's onset: some cuts start with 80-100 ms of silence.
- **DoubleBass** (SynthDef, physical model, plucked or bowed): the jazz bass. Sounds at its pitch.
- **RhodesPro** (SynthDef): the Rhodes to use; loudness and tine bark come from velocity. The older "Rhodes" sounds an octave above its pitch and ignores note velocity.
- **SC VST with SWAM instruments** (Tenor Sax, Flute, Bass Clarinet): expressive leads. Expression is a CC11 curve lane per clip (a swell for long notes; a short spike per attack reads as overblown flute), vibrato on the mod wheel, pitch bend on its own lane. The plugin ignores a pitch change while the gate is held: legato needs overlapping notes (the next note-on before the last note-off) and two voices. SWAM's own intonation can be 25-35 cents off on long notes. FlutePro was rejected (its fixed pitch lag sounds like a glide, not airy).
- **PolycombBox pads**: give back-to-back long chords the Extra Voices pool, or new notes steal the releasing voices and their tails jump in pitch. Keep vibrato amount low (about 0.05) or the pad reads out of tune. polycombBetaBox's own scale cloud ignores the harmony: use PolycombBox with Follow input when the pad must follow.
- **SpaceSystem** (library macro): a comb/resonator cloud with a Geiger-style trigger; give it a Notes input fed by a following Piano Roll lane so it sits in the harmony; density through the trigger chances (about 0.3-0.45 for "low density"). Its colour comb runs a few cents flat unless its colour filter and detune are compensated.
- **OHMBOYZ** (library macro, effect): dub delay with feedback, filter and LFO; the dub rim and the flute's echo. Feedback above about 0.6 with a bright filter runs away.
- **SUPERSAW_BASS** (library macro): a big sub/bass driven by note pitch; plays one voice.
- **GrainFxBox** on an instrument's output: ghost trails and reversed swells. Keep trails short (a few hundred ms, no feedback), or they clash with the next chord; a reversed swell must use the current chord only.
- **SuperSaw** (gateless SynthDef): fine as a long bass with the gate driving Levels and a static low-pass after it.
- **AnalogBox**: it has no built-in amp envelope: the Env1 -> Amp route in its matrix (cell 163) is the VCA, so zeroing the matrix makes voices drone. MorphOsc Round: 0 triangle, 0.5 sine, 1 square.
- **Rejected**: the WaspBox growl in the drum'n'bass song ("terrible"; it stays in Transcendance and futgar, where the first growl without pitch dives was liked), PhysicalBox, the SPECTRAL_SILK library macros, band-pass banks driven by piano-roll notes.
