# Paused work (2026-12-24)

Development was paused at the user's request. Everything finished is committed and pushed
(`daw-channels`, last commit `7063e16`). The tree builds: no half-finished edit is left in
`src/` or `synthdefs/` (the one that existed is saved as a patch, below). Nothing unfinished was
installed in the app. Read this file first when resuming.

## Agreed direction (see also the memory note `polycomb_unification.md`)

- One PolyComb instrument for all presets: **polycombBetaBox**, as long as it can also play
  PolycombBox's MOVING SAWS and TREMOLO. PolycombBox stays installed, untouched, until then.
- The pitch map (from PolycombBox) becomes Beta's single pitch definition; the time-varying parts
  (random redraws, step sequencer, glide, Mono LFO to Transpose / Interval, 1.7 detune draws) stay
  in the SynthDef but appear inside the same pitch tab. GUI as simple as possible.
- Rule for every SynthDef step: existing presets must render identical (seeded null test) before
  anything is installed; ask the user before any new SynthDef.
- Snapshots: classify each by the version that made it; no duplicates; clean bank names (a year or
  one capitalised word), proposed to the user before renaming anything.
- Song presets keep their own LOCAL track macros; library macros are copies.
- Converted tracks must be driven by one ordinary note lane each (no extra gate / curve lanes).

## Task by task

| Task | State | Where | To resume |
|---|---|---|---|
| Per-voice modulation in Beta's matrix | DONE 2026-12-25: installed (backup `_backups/PolycombBetaBox-20261225`), 353 bank slots null to 0; node always runs 24 modulation voices; not yet committed | `polycombbeta/pvmod_test.py` | Commit; check in the app (LFO on Cut / Level, Gate cable, Voices change) |
| Study of POLYCOMB_2025 (+ _8ch) | Report done and reviewed (2026-12-25). Offline Reaktor reference now renders from the user's `~/Desktop/poly2025.RPP` (`study2025/render/`) | `polycombbeta/study2025/REPORT.md`, scripts, `provenance25.json` | Review the report, then plan the 2025 options and the OCTOBER 2020 bank |
| Inventory of all PolyComb ensembles | DONE 2026-12-25 (`polycombbeta/inventory/REPORT.md`, decisions in its section 9): apply the layout after pitch step 3 | | |
| (old row) Inventory | Stopped early: scripts only, no report | `polycombbeta/inventory/` (extract.py, load.py, analyze.py, check_raw.py, run_extract.py) | Rerun from the scripts; deliver REPORT.md + inventory.json + proposed bank layout |
| PRISM library macro (any pitch, ONE note lane, 6 voices) | Stopped while setting up; nothing written | — | Restart: design and verify against Prism (rig in `sandglassdust/prism/`), write `Macros/AUDIO/SYNTH/PRISM` + `sandglassdust/macros/make_macros.py`; also a gen.py function to rebuild the song's Arpegi track with a local one-lane copy |
| OHMBOYZ library macro (effect, routers: time, feedback, cutoff range, resonance, LFO beats, pan, wet / dry, limiter) | Not started | — | Write `Macros/AUDIO/EFFECTS/OHMBOYZ` from `ohmboyz_graph` in `sandglassdust/gen.py` |
| sinus A / sinus B / NOISE on one note lane | Stopped at once; nothing written | `sandglassdust/onelane/` (empty) | Restart: one Piano Roll lane per track, derive cutoffs / peak / pitch fall in the graph, compare with today's versions, then rebuild the preset |
| MOOGBASS library macro | Done, installed in `Macros/AUDIO/SYNTH/MOOGBASS` | `sandglassdust/macros/make_moogbass.py` | Check in the app that a note track finds its Pitch / Gate |

## Decisions still waiting on the user

- Install the re-imported "v2" PolycombBox banks (`polycomb/imported/`) beside the existing ones?
- Repeatable NOISE bursts (a small new shift-register noise SynthDef) and MetaVerb's LFO rate fix: optional.
- Commit the generator's local inputs (`sandglassdust/envs.npy`, `data/`, `presets/`), untracked so far.

## Presets in the app

- `GENERATIVE_MUSIC/204--SANDGLASSDUST_NATIVE`: the user's (renamed); never write over it.
- `GENERATIVE_MUSIC/206--SANDGLASSDUST_ALLNATIVE`: generator output, no Reaktor or VST, Arpegi in
  stereo (`SGD_NATIVE=1 python3.14 sandglassdust/gen.py`; audio clips copied from 204 when REAPER's
  dry renders are missing).

## Nothing from this work has been run in the app

polycombBetaBox window / user scales / incoming pitches / matrix rows, the PolycombBox Resonator
Model, and presets 204 / 206 are only syntax-checked or rendered offline.
