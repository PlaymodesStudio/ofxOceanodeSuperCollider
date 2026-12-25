# POLYCOMB_2025 offline reference

`p25.vstpreset`: the Reaktor 6 state from the user's REAPER project `~/Desktop/poly2025.RPP` (track "Reaktor 6",
VST2 2->16 ch, ensemble `~/Desktop/POLYCOMB_2025_8ch.ens`), the VST2 chunk wrapped as a VST3 preset (Comp entry only,
Reaktor 6 instrument class id); the raw chunk is `poly2025_reaper_chunk.bin`.

`r25.py out.wav [note] [dur]`: renders it with scsynth -N + VSTPlugin (plugin key `Reaktor 6.vst3`; opening by path
fails), one held note (8 s), 120 BPM, transport playing from 0, 8 outputs. Host SynthDefs `p25I8` / `p25I2` are compiled
from `defs.scd` with the bundled sclang and `conf.yaml` (VSTPlugin classes on the include path) into `$P25_WORK/defs`.
First test (2026-12-25): a held C3 sounds on all 8 outputs (-15 .. -26 dB RMS, peaks 0.3-0.5).

Recalling a given ensemble snapshot is not done yet: program change does not recall Reaktor snapshots; the state has
to be patched per instrument (see ../snapraw.py for the per-instrument record layout).
