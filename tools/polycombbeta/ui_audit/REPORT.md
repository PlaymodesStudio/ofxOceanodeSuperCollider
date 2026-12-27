# polycombBetaBox: options audit and a "middle" version (2026-12-28)

Data: every slot of the six installed banks (394 sounds: Selected 128, Classic 120, 2018 111, 2020 28, Santi 6, Factory 1).
A control "is used" when a sound stores a value different from its default. Scripts: `usage.py`, `features.py`
(defaults: `sounddefaults.json` from scPolycombBetaBoxData.h, `mapdefaults.json` from pcbPitch::fields()).

## What the numbers say

- 239 Beta-specific options (111 SynthDef controls + 128 pitch-map fields; shared LFO / envelope settings not counted).
  (The pre-single-law and pre-shared-LFO controls are already gone as parameters: only old files are read through them.)
- **65 are never moved by any sound**; 27 more by 5 sounds or fewer.
- The legacy features are not rare; they are the ensemble's character and many sounds depend on them:

| feature | sounds | banks |
|---|---|---|
| Delta source | 157 | 2018, 2020, Selected |
| Osc sine vibrato (1.7) | 106 | Classic, Selected |
| Comb 1.7 loop extras (post sat, extra samples) | 90 | 2018, Santi, Selected |
| Ring mod | 76 | 2018, Classic, Selected |
| SubOSC | 67 | 2018, 2020, Selected |
| Whole keys | 74 | Classic, Selected, 2018 |
| Harmony steps | 48 | 2018, 2020 |
| Output gain | 39 | 2020, 2018 |
| Fold shaper | 34 | 2020, Santi |
| Detune wide | 32 | 2018, Selected |
| Key follow | 27 | 2018 |
| Random transpose | 25 | 2018, 2020 |
| Round pitch | 11 | 2018, Selected |
| Waves / Reverse / Group | 13 | 2018 |
| PolycombBox-engine stages (trem law, amp law + curves, comb sat / mix law, FM index, osc level, velocity, voice glide, vibrato law) | 5-6 each | **Santi only** |

- Core of almost every sound (keep visible): random index (383), random octave (373), resonators' random key (304),
  Custom shape (276), scale glide (394), note smoothing (359), detune, vibrato, the filters, comb, tremolos, amp.

## The idea: compatibility lives in the engine, simplicity in what is editable

The engine and the saved data stay as they are, so every sound plays exactly as today. What changes is how much of it
the window offers to edit:

1. **Character chips instead of the Legacy tab (64 controls).** A sound that uses a legacy stage shows one line:
   `Ring mod · Sub · Delta · 1.7 vibrato · 1.7 comb`. Each chip has ONE amount knob (ring mix, sub level, delta gain,
   vibrato depth, ...) and an x to switch it off. The stage's other parameters (ratio, shape, detune, octave,
   semitones, release, Delta LFOs / time / power / low-pass, ...) stay stored and heard but are not shown. A new sound
   starts with no chips; a "+ character" menu adds one with the ensemble's typical values. Exact: 0 sounds change.
2. **The 6 Santi sounds go back to PolycombBox** (they are PolycombBox conversions and PolycombBox is the clean home for
   them). That removes the Engine chip and ~15 PolycombBox-only controls from Beta's window (trem law, amp law and
   curves, comb saturation / mix law, FM index, osc level, velocity, gate level, voice glide, vibrato law). Voice Gates
   and the Voice pool stay (incoming pitches need them). Changes: the Santi bank leaves Beta (6 sounds).
3. **Pitch map: one Shape list.** Waves / Reverse / Group become Custom shapes (13 sounds, exact at their voice count;
   only a later Voices change differs). Round pitch stays only for its 11 sounds (small change if dropped).
   Detune wide is already inside Detune. Key follow and "played note as scale steps" join the Pitch input menu
   (Transposes the map / Transposes by steps / Plays the notes).
4. **Glides: one visible Glide** (voice glide). Scale glide and note smoothing are per-sound feel constants
   (all 394 sounds set them): stored, heard, not shown. Exact.
5. **Constants hidden:** Pan law (305 sounds, a legacy constant), Output gain (39), the comb loop DC block (223). Exact.
6. (Correction: the pre-law / pre-LFO controls are already not parameters; nothing to do.)

Result: the Sound tab keeps about 35 controls (oscillator, FM, filters, comb, tremolos, amp), each map card about
12 plus its motion knobs, the Harmony steps, and the character chips. Compatibility: 388 of 394 sounds bit-exact,
the 6 Santi sounds moved to PolycombBox, about 24 sounds with "exact now, may differ after a Voices change".

## Open questions for the user

- Move the 6 Santi sounds to PolycombBox (and drop the PolycombBox engine options from Beta)?
- Character chips: is one amount knob per stage enough, or should a chip open its full parameters on click?
- Round pitch: keep for its 11 sounds, or drop (small pitch change)?

## Built (2026-12-28), after the user's answers

User: build it, but the Santi sounds stay in polycombBetaBox, exactly reproducible; the goal is ONE PolyComb Box derived
from polycombBetaBox that holds PolycombBox and the older ensembles' features (PolycombBox to be retired).
So the engine, the SynthDef and every saved value are untouched (all 394 bank sounds exact, Santi included); only the
window changed:
- Legacy tab removed; the Sound tab ends with **Character** chips (Ring mod, Sub, Delta, 1.7 vibrato, 1.7 comb,
  Output gain): name, one amount, "..." for the stage's other settings, x to switch off; "+ character" adds one;
  "All legacy controls" opens the old list (Pan law etc.) in a popup.
- One visible Glide (voice glide). Scale glide: behind the motion knobs' "+"; note smoothing: behind the top row's "...".
- Map column 2: Step and Lowest note always; Num waves / Reverse / Group / Key follow / Round pitch / Custom offsets only
  when the sound uses them, all of them with the top row's "...". No bank conversion was needed.
- PolycombBox's stages stay shown with the PolycombBox engine (or when a sound uses them), as before.
