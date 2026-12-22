# sandglassdust: REAPER project -> OceanAudio channel-track preset

Scripts that rebuilt `sandglassdust_recreate.RPP` (1:00 to 3:36, 80 bpm) as
`Presets/GENERATIVE_MUSIC/204--SANDGLASSDUST` (2026-12-22). They were written for this one
project and hold absolute paths to it and to a working folder: read them before running.

| File | What it does |
|---|---|
| `rpp.py`, `chunks.py`, `fxstate.py` | Read the .RPP: tracks, items, envelopes, plugin chunks (pin maps, ReaEQ/ReaComp settings). |
| `vstpreset.py` | A REAPER VST3 chunk -> `.vstpreset` (what VSTPlugin's `/program_read` takes, and what SC VST stores as `fxpData`). |
| `model.py` | The project as events: notes (item loops, offsets, play rates), audio items, plugin chains. |
| `pins.py` | REAPER pin connector -> the In / Out / Thru maps of SC VST's Matrix Mode. |
| `envdump.lua`, `fxdump.lua` | Run inside REAPER: every envelope sampled every 5 ms, and the plugins' formatted values. |
| `gen.py` | Writes the preset: Song macro, one track macro per REAPER track, Mixer Pro, timeline (notes, curves, wave clips, mute tracks). |
| `sim.py`, `mixdown.py`, `nrtlib.py` | Play the preset *files* through scsynth offline (same SynthDefs as the app) and compare with REAPER's stems and master. |
| `validate.py` | Structure check of the preset folder. |

Facts found on the way (they decide the routing):
- REAPER's master here is exactly L = 0.1607 (ch1 + ch2), R = 0.1607 (ch3 + ch4), with timed mutes.
- An instrument plugin adds to the audio already on its track; output pins beyond what a plugin really has write nothing.
- Audio items are pitch-shifted with the length kept (and some reversed): their dry audio was rendered from REAPER.
- ReaEQ "low shelf at -inf" is a 12 dB/oct high-pass (about 112 Hz for the 110 Hz setting).
- ReaComp: RMS over a rectangular window of "RMS size", the loudest key channel decides, knee width = pi x the knee setting.
