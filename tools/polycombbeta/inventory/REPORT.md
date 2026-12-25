# PolyComb snapshot inventory (all Reaktor PolyComb ensembles on this Mac)

Goal: one clean, non-repeating set of preset banks for polycombBetaBox, without repeating the 352 presets already in
its banks SELECTED / Bank 2 / 2018. Nothing here changes an instrument, a bank file or an .ens: the layout in section 6
is a PROPOSAL. Everything is reproducible with the scripts in this folder (section 8); the generated tables T1–T7 are
at the end (from `report.py`), the per-snapshot data in `inventory.json`.

**Measured** = read from the files. **Inferred** = my reading of a pattern (marked).

## 0. Summary

| | count |
|---|---|
| candidate paths found (PolyComb-named + relatives: desfases, ESPILLS_reaktor_bank.ssf) | 90 (89 on disk, 1 online-only placeholder) |
| distinct files (by sha1) | 59 (58 .ens + 1 .ssf); the other 30 paths are byte-identical copies |
| structure families (control-key sets) / version lines | 38 / 12 |
| PolyComb synth snapshot states (every distinct file, every PolyComb instrument) | 29 321 |
| unique presets (identical stored values on the shared controls) | 1 129 |
| already in Beta (the 352 slots; 9 slots hold a preset that is also in another slot) | 343 |
| new | 786 |
| new and playable now (made by 1.7 / 6 / 7 / 8–10) | 27, of which 12 are re-saves of a Beta preset → **15 to add** |
| new, needing a version not ported yet | 759, of which 94 are re-saves and 12 init/test → **653 to add** |
| proposed layout | 12 banks, 1 020 presets (352 Beta + 668 new) |

Main findings:

* The decoder's values are right where it reports a state (checked: POLYCOMB_2025, 403/403 Synth states equal to an
  independent raw reader), but it **misses states**: in the 2019 Cyclo / reese / Morph files it reports only the first
  instrument of ensemble snapshots and skips 225–376 instrument snapshots per file (5 files). And its **names are wrong
  for every ensemble-snapshot bank** (BEAMS, Manresa, Artilleria, OCTOBER 2020, Espills, Bank 1 …: the inner name,
  typically "TEST-CHANS"). This inventory reads every state from the raw bytes (`raw.py`) and every name from the UTF-16
  name after the DSIN header.
* Beta check: the made-by version found here agrees with the legacy eras slot by slot (T4): A 210/210 = 1.7, C 10/10 = 7,
  D 52/52 = 8 / 9 / 10; B 25 = 6 and 9 "between 1.7 and 6"; B' 13 "1.7 structure, not in the 1.7 file" + 33 "between
  1.7 and 6". Nothing in the Beta banks came from a later version.
* 9 Beta slots hold a preset that another Beta slot already has (T6: horney = mallet, 8 Bank 2 presets = SELECTED ones).
* Most files carry the old banks again (SELECTED / Bank 2 / 2018 / Bank 3 / Bank 4 travel from 2018 to 2026):
  14 177 of the 29 321 states are 1.7 presets. Same-named snapshots of two files land in the same preset in 97–100 %
  of the pairs for every pair of lines; the rest are re-saves (1–3 controls) or a name reused for another sound
  ("tonetests", "test-chans"). Exception: the reaper/2022 files share only BEAMS "init" (same) and "test-chans"
  (re-stored there) with the other lines.
* New lines found that were not in the brief: **desfases.ens** (Dec 2018 / Jan 2019, the first file of the 2019
  instrument), the **three-instrument 4osc_sonificator** files (each instrument 4 voices; "4osc" / "16osc" / "32OSC" /
  "3OSC" in the file names are voice counts) and **ESPILLS_reaktor_bank.ssf** (the "Espills" ensemble bank exported
  from 4osc_sonificator_4_minimal: 64 snapshots × 3 instruments).
* The POLYCOMB_2025 instrument is the newlfo6 / Morph2 structure (Sep 2020 – 2021; control keys at Jaccard 0.95 with Morph2). OCTOBER 2020: 34
  presets come from newlfo6, but several were already in newlfo5's "Cyclo" bank (EILLISH, HOLST PLANETS, IRIDISCENCE,
  DISTORT identical; BASS, CLAVINOISE, ADDITIVESAWS, MASS-COMPLEX 1–3 controls) — the 2025 study, which went by names,
  attributed all 34 to newlfo6.

## 1. Files

T1 lists every distinct file (all copies, size, date, sha1, family, voices, states). Notes:

* **Online-only placeholder (not opened, not downloaded):** `~/Library/CloudStorage/GoogleDrive-…/PROJECTES/2022/WOOSH_DGTLAMS/AUDIO/ENS/combsynth_stereo_gliss.ens`
  (362 242 bytes, 2019-05-12). A small "combsynth", probably not a PolyComb (its local sibling
  `SANDGLASSDUST/ENS/combsynth_stereo_espills.ens` is 362 KB too); left out.
* The Drive PolyComb files the previous attempt listed as placeholders (PolyComb_Astral, Astral_saws, arp, DUOMO_L, LEV
  (MOVIMENT_2), Espills_REAPER, Espills_REAPER_2, LUMA_HORIZON/ENS/PolyComb_Morph2) were fully on disk this time
  (allocated blocks = size, a 4 KB read returned at once): they were read. Nothing was downloaded by this work.
* `…/ATEMPORALS/FORMS/P5/BP_PERLIN/PolyComb_LEV.ens` (sha1 51c3fb038d) holds **no snapshot at all**.
* `PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27).ens`: the decoder hung (killed
  after 6 min, as in the previous attempt); its snapshots were read raw (1 225 states), its structure only from the
  control keys (no paths, no voice count).
* `desfases.ens` (two versions, each in two folders) is a PolyComb (Instrument#143572, the 2019 instrument) although
  its name does not say so.
* Not PolyComb, not read: Fugue-Master Bank 3/4.ssf, aliasing Synth Simon's Bank.ssf, the Oceanode macros named POLYCOMB*
  and the BLOOBS / LIQUIDTILES `nodeSnapshots/PolyComb` folders (Oceanode presets, not Reaktor).

## 2. Structure families and version lines

A family = files whose control keys (one snapshot record per control) agree at Jaccard ≥ 0.97 with the same voices and
outputs (T2). Families group into 12 version lines by their history (parent = most similar earlier family):

| line | files | voices / outs | what differs from PolyComb 10 (macro tree of the extract; inferred meaning) | port today |
|---|---|---|---|---|
| A 1.7 | PolyComb_1.7 | 24 / 2 | the original | yes (era A) |
| B 6 | PolyComb_6_beta_Espills (+ versions between 1.7 and 6 not on disk) | 24 / 2 | | yes (B, B') |
| C 7 | PolyComb_7_beta_Espills | 24 / 2 | | yes |
| D 8–10 | 8, 9_32OSC, 10 (quad, quad_24, cristalls, copia), 16osc, 16osc_mass, 16osc_sonificator | 24, 32, 16 / 2, 4 | 9_32OSC and 16osc = 10 + Compressor, Delay, Micro Space, Volume, DELTA, SubOSC inside the instrument (10 dropped them: −53 keys); only the voice count differs between 9 and 16osc | yes, as 10; their effect settings are not converted |
| S sonificator | 4osc_sonificator, _2, _3, _4_minimal (+ conflicted copy, GLORIETA), ESPILLS_reaktor_bank.ssf | 3 instruments × 4 voices / 2, 4 | POLY LFO1/2 + MONO LFO1/2 replaced by LFO1 / LFO2 (with "Laser Opacity"), DELTA, Compressor, Micro Space, Delay → QuadDelay (_2+), RingMod gone (_2+); _2 re-created most controls (Jaccard 0.31 with 10). Presets of an "Espills" ensemble snapshot are 3 layers played together | no |
| E desfases | desfases ×2, polycomb32_octa, polycomb32_16, _smoothCut | 16, 32 / 2, 8, 16 | the 2019 instrument (object id 143572, the id of 4osc_sonificator's 2nd instrument: inferred descent): Comb_oscillator rebuilt as Oscillator Bank / Resonator Bank / Tremolo, LFO1/LFO2, Stereo; no RingMod, no POLY LFOs | no |
| Y cyclo | polycomb_reese, Polycomb15_waves_cyclo, PolycombCyclo 3/16/32 OSC (+ GlobalH) | 3, 14, 16, 32 / 8, 14 | + subOSC, SPAT (object volume), PeriodCalc, polydetune; GlobalH: everything in a "Synth" macro with Pitch Index / Pitch Modifiers, RingMod back | no |
| N newlfo | polycomb_newlfo, choir, newlfo2, 3, 3_midi, 4, 5, 5_stereo | 24, 32 / 8 | Post-AMP, MONO LFO1-3 + poly LFO1/2 (newlfo), POLY LFO1-3 + LFO1-3 + Delta (newlfo4), Oscillators / Resonators Pitch Map, demux; the Harmony instrument (432691) appears | no |
| N6 newlfo6/2025 | newlfo6, 6_stereo, 6_stereo_midi, Morph2 (2021, 2022), POLYCOMB_2025, _8ch, polycomb_midi_simple_c | 24 (10) / 2, 8 | + ADSR, Tremolo, PolyTremolo; = the 2025 structure (study2025/REPORT.md) | no (studied) |
| M morph | PolyComb_Morph | 16 / 16 | newlfo3/4 branch, 16 outputs, its own POLY LFO3 | no |
| R reaper/2022 | Espills_REAPER, _2, PolyComb_2022, DUOMO_L, LEV ×2, Parallels | 16, 20 / 2, 4 | OSC1-4 receivers, PolyLFO1-4, VoiceSort, XY OSC, Spat, Compressor, ADSR; re-created most controls (Jaccard 0.28 with newlfo6) | no |
| AS astral/arp | PolyComb_Astral, Astral_saws, arp | 16 / 4 | POLY LFO1-5, VoiceSort, Spat (XY OSC), Compressor, ADSR | no |

Voices: polyphony read from the instrument record (`voices.py`, the 2025 study's field found by its pattern; checked on
P10 24, P9 32, P16 16, 2025 24).

## 3. Method

1. **States** (`raw.py`): every run of snapshot records `size, 9, 2, type, …, snapshot id` is one instrument state; a
   40-byte record stores a word (fader: normalized position; list / switch: entry id), a 32-byte record = the control
   did not exist when the snapshot was stored. Bank, slot (bank slot table by entry uuid), scope and the true name
   (UTF-16 after DSIN) come from the DSIN metadata, as in study2025/snapraw.py. A state belongs to the PolyComb
   instrument whose snapshot ids it holds; the three instruments of a sonificator file share one id space (their id sets
   agree at 0.94–1.00) and are told apart by bank block / order in the ensemble entry.
2. **Control keys** (`analyze2.py`): a snapshot id is stable inside a lineage, but the 2019 instrument re-created most
   controls and parallel branches give new controls the same next free id. Every (file, id) is mapped to a shared key
   learned from anchors (same bank + name, or a name unique in both files): same id when ≥ 90 % of ≥ 8 anchors agree,
   another id when ≥ 95 % of ≥ 15 anchors agree with ≥ 3 distinct values (a re-created control carrying the old values
   by copy-paste); same id + same control path when the anchors store too little to judge and none contradicts; every
   mapping is then checked against every earlier file sharing anchors (≥ 10 % disagreement undoes it). Files without
   any anchor (Espills_REAPER) map by id + path only (unvalidated).
3. **Identity**: two states are the same preset when every stored word agrees on their shared keys (≥ 20 keys and ≥ 60 %
   of the smaller one), with the same name, or both full and sharing ≥ 80 % (a renamed copy); differences below half a
   fader step count as equal. A cluster's members must agree with each other (a thin copy identical to two different
   fuller states joins neither: 819 such merges refused). Fingerprint = sha1 of the fullest copy's (key, word) set.
   Relations: **near** = 1–3 controls differ, **variant** = 4 … max(6, 8 % of the shared keys).
4. **Made-by** (`families.py`): from the oldest copy (PolyComb_1.7 counts as the oldest file): a full copy (≥ 85 % of that
   file's keys) → that file's family (high); a partial copy → the latest earlier family whose key set explains the
   stored keys (medium); none → "between <earlier line> and <carrying file>, a version not on disk" (low).
5. **Layout** (`report.py`): section 6.

Validations (measured): raw reader = extractor on all 403 POLYCOMB_2025 Synth states; made-by vs legacy eras (T4);
same-named cross-file pairs in one preset 98–100 % per line pair; bank / slot / name of the raw reader = extractor for
PolyComb 10 (365/368; the 3 others are the ensemble Bank 1, where the extractor's slots are wrong).

## 4. Duplicates against the Beta banks

* 343 unique presets fill the 352 slots; the 9 repeats are in T6 (one preset twice: the second copy stores the same
  values, sometimes fewer controls). horney / mallet: identical in PolyComb 10 (141 records each); in 1.7, which Beta
  converts era A from, mallet stores 15 controls more, so the two Beta slots may differ in those 15.
* New presets that are re-saves of a Beta preset under the same name (1–3 controls differ) are not added: 12, listed in T7:
  magic, clean, dust (1.7); AUTO-BRIAN, ENO, VENT, diamond age (6); sinecluster_rand, soundtracks_tri, jazzy-jeffy,
  soundtracks_atonal, xespills (8 / 9; P9's xespills differs in Global Pitch, as the 2025 study found).
* Same name, different content (to rename, section 6): 219 presets in the layout get a suffix; e.g. MASS / BASS / 256 /
  ENGLISH / GEIGER exist in Beta or in two lines as different sounds.
* Near presets under another name are kept and noted (174 pairs among the kept presets with at least one new one; the
  Beta banks themselves hold 208 such pairs, so the user's own banks keep 1–3-control variations as separate sounds).

## 5. New presets per line (T3)

| line | new | to add | re-saves left out | init/test left out | playable today |
|---|---|---|---|---|---|
| 1.7 / 6 / 7 / 8–10 | 27 | 15 (P6 Bank 1/3: ELECTRIC MOON, VENT 1, WIND, 256, mmin9; P6/P7 2018 re-stores Espills-atonal3, drama; 16osc_sonificator 2018 87–94: analog, sonifica1–5, epic, artemisa) | 12 | 0 | **yes** (16osc ones made with 16 voices) |
| sonificator | 220 | 184 | 32 | 4 | no |
| desfases | 115 | 107 (BEAMS 67, made by a version between sonificator and desfases; Manresa 26; CYCLO 14) | 3 | 5 | no |
| cyclo | 123 | 122 (Artilleria 93, Cyclo 29) | 0 | 1 | no |
| newlfo | 110 | 91 (bank "Cyclo") | 19 | 0 | no |
| newlfo6/2025 | 34 | 28 (OCTOBER 2020, SAPIENS_MELODRAMA, 256_2) | 5 | 1 | no (2025 study, section 8) |
| morph | 54 | 38 (WHOOSH) | 16 | 0 | no |
| reaper/2022 | 98 | 78 (Espills EC, Bank 3, Bank 1) | 19 | 1 | no |
| astral/arp | 5 | 5 | 0 | 0 | no |

## 6. Proposed layout (not written)

Rules: no preset twice; the Beta banks keep their 352 slots and numbers (renamed banks only); new presets go after
them, by the line that MADE them, in their oldest file's order; a re-save under the same name (1–3 controls) and
init / test snapshots are left out (T7, can be re-added); names are the user's, a name already used by another sound
gets the bank (or a number inside one bank) as suffix. Banks ≤ 128 slots.

| bank | from | presets | status |
|---|---|---|---|
| **Selected** | Beta SELECTED 1–128 (unchanged) | 128 | in Beta |
| **Classic** | Beta Bank 2 1–128 (unchanged; 8 slots repeat a Selected preset, T6) | 128 | in Beta |
| **2018** | Beta 2018 1–96 (unchanged) + 15 new playable (97–111) | 111 | 96 in Beta, 15 new playable now |
| **Espills** | sonificator line, 2018 (incl. the Espills ensemble bank, 3 layers each) | 128 | needs sonificator |
| **Sonificator** | rest of the sonificator line | 56 | needs sonificator |
| **2019** | desfases / octa line (BEAMS, Manresa, CYCLO) | 107 | needs desfases |
| **Artilleria** | reese / Cyclo 2019 (Artilleria, Cyclo banks) | 122 | needs cyclo |
| **Cyclo** | newlfo 2019–20 (its "Cyclo" bank) | 91 | needs newlfo |
| **2020** | newlfo6 / Morph2 / 2025 (OCTOBER 2020) | 28 | needs newlfo6/2025 |
| **Whoosh** | PolyComb_Morph 2021 (WHOOSH) | 38 | needs morph |
| **2021** | Espills_REAPER 2021 (Espills EC) | 29 | needs reaper/2022 |
| **2022** | PolyComb_2022 / LEV / Parallels + Astral / arp | 54 | needs reaper/2022, astral/arp |

How SELECTED, Bank 2 and 2018 map: SELECTED → Selected, Bank 2 → Classic, 2018 → 2018 (slots 1–96 unchanged). The full
layout with origin (file, bank, slot), made-by, confidence, status and notes is T5; `inventory.json` → `layout`.

Naming alternatives: years only (2017 for Classic is a guess: PolyComb_1.7's own date is not on disk; the copy in
Downloads is from 2026), or one word per line (Sonificator, Desfases, Cyclo, Newlfo, October, Morph, Reaper, Astral).

## 7. Uncertainties

* Made-by "between X and Y, version not on disk" (166 presets, confidence low): partial copies whose stored controls fit
  no version on disk — B / B' (between 1.7 and 6), BEAMS (between sonificator and desfases), the newlfo "Cyclo" bank
  (between cyclo and newlfo), a few others. Medium (15): stored keys fit an older family but the preset is not in that
  file (13 of them are the B' presets with 1.7's control set).
* Keys of Espills_REAPER (and the files mapped through it) are matched by snapshot id + control path only, not by values:
  its presets compare less reliably with older lines (none are expected: its banks are new).
* Harmony (newlfo / 2025) and effect-instrument states are not part of the fingerprint: two presets with the same Synth
  state and a different Harmony state count as one (9 presets differ in 4 Harmony controls between files).
* The 4osc_sonificator files: the "synth1/2/3" labels follow bank blocks (instrument snapshots) and entry order
  (ensemble snapshots); in 4osc_sonificator.ens the two orders differ (measured by id sets), so a label may name a
  different instrument there. Values are unaffected.
* Near / variant are counts of controls, not of sound: one control can be the oscillator type. They are notes, not
  merges.
* Not judged: whether each new preset plays in a future port of its version, levels, tempo, the effect instruments.
* One mistake during this work: the extractor was started once with `--help` (no file); it may have opened its window
  for a moment. It was stopped within two minutes.

## 8. Files here

Scripts (python3.14 + numpy; `run_all.sh PATHS.txt WORKDIR` runs them in order):
`find_files.py` (candidates, placeholders, sha1), `extract.py` / `run_extract.py` (compact extract per file, the big
decode deleted at once), `raw.py` (raw state reader), `voices.py` (polyphony), `load2.py` (synth states table),
`analyze2.py` (keys, identity, relations), `families.py` (families, made-by), `report.py` (lines, status, layout,
`inventory.json`, tables). `check_raw.py`: the previous attempt's independent check of decoder values against the raw
bytes. Superseded by the above (previous attempt, kept): `load.py`, `analyze.py`.
Data: `inventory.json` (`files`, `placeholders`, `families`, `snapshots` [one row per state, fields in `_fields`],
`presets` [one per unique preset: names, copies, origin, made-by + how, Beta slots, status, proposed slot, rename,
near / variant relations], `layout`, `skipped`, `moved`). Scratch (decodes, caches): the session scratchpad
`inventory/` folder.

<!-- generated by report.py: do not edit by hand -->

## T1. Files

| file | where (copies) | size MB | date | sha1 | family | voices | synth states (extractor) |
|---|---|---|---|---|---|---|---|
| PolyComb_6_beta_Espills.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 7.6 | 2018-06-20 | fa14f7bbba | PolyComb_6_beta_Espills | 24 | 307 (307) |
| PolyComb_7_beta_Espills.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 8.7 | 2018-07-01 | 8f5fcb7f3c | PolyComb_7_beta_Espills | 24 | 318 (318) |
| PolyComb_8_beta_Espills.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 9.5 | 2018-07-04 | 61a2baa868 | PolyComb_8_beta_Espills | 24 | 345 (345) |
| PolyComb_9_32OSC.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 9.9 | 2018-07-13 | 6879cd894e | PolyComb_9_32OSC | 32 | 358 (358) |
| PolyComb_10_espills_quad.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 8.6 | 2018-07-16 | d684fbf50a | PolyComb_10_espills_quad | 24 | 359 (359) |
| PolyComb_16osc.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 9.9 | 2018-07-16 | 2a614480f5 | PolyComb_16osc | 16 | 358 (358) |
| PolyComb_16osc_sonificator.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 10.1 | 2018-07-21 | 856d782514 | PolyComb_16osc | 16 | 366 (366) |
| PolyComb_16osc_mass.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 9.9 | 2018-07-28 | 2ab3fa1ee3 | PolyComb_16osc | 16 | 358 (358) |
| PolyComb_10_espills_quad_24.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 8.8 | 2018-07-28 | ddebe999ab | PolyComb_10_espills_quad | 24 | 368 (368) |
| PolyComb_10_espills_quad_24_cristalls copia.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 8.8 | 2018-07-29 | 177d3daf98 | PolyComb_10_espills_quad | 24 | 368 (368) |
| PolyComb_4osc_sonificator.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 26.3 | 2018-08-03 | e2b04dd174 | PolyComb_4osc_sonificator | 4 | 1100 (1100) |
| PolyComb_4osc_sonificator_2.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 26.7 | 2018-08-15 | bfba5128c0 | PolyComb_4osc_sonificator_2 | 4 | 1136 (1157) |
| PolyComb_4osc_sonificator_3.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 214.7 | 2018-08-16 | 203ee49e6a | PolyComb_4osc_sonificator_2 | 4 | 1160 (1189) |
| PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27).ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 212.8 | 2018-08-27 | aebcd3c827 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) |  | 1225 (0) |
| ESPILLS_reaktor_bank.ssf | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 3.8 | 2018-09-02 | 4ae4330089 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) |  | 192 (0) |
| PolyComb_4osc_sonificator_4_minimal.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 214.0 | 2018-09-02 | cb1a9c37ac | PolyComb_4osc_sonificator_4_minimal | 4 | 1285 (1355) |
| PolyComb_4osc_sonificator_4_minimal-GLORIETA.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 214.1 | 2018-09-23 | bc21aa4261 | PolyComb_4osc_sonificator_4_minimal | 4 | 1288 (1359) |
| desfases.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 153.2 | 2018-12-14 | 805bd31e5b | desfases | 16 | 501 (579) |
| desfases.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 153.2 | 2019-01-22 | 28de31fdfb | desfases | 16 | 502 (581) |
| polycomb32_octa.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 152.7 | 2019-01-26 | 7168119274 | polycomb32_octa | 32 | 502 (581) |
| polycomb32_16.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 155.7 | 2019-02-18 | 01a38a7d15 | polycomb32_16 | 16 | 504 (585) |
| polycomb32_16_smoothCut.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO<br>~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/WOOSH_DGTLAMS/AUDIO/ENS | 156.1 | 2019-03-01 | 73a7560335 | polycomb32_16 | 16 | 517 (611) |
| polycomb_reese.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 161.4 | 2019-06-23 | 0706360109 | polycomb_reese | 14 | 617 (435) |
| Polycomb15_waves_cyclo.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 158.8 | 2019-08-07 | e442301f4e | Polycomb15_waves_cyclo | 16 | 617 (499) |
| PolycombCyclo_3OSC.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 158.8 | 2019-08-07 | 048ccc8aae | PolycombCyclo_3OSC | 3 | 618 (501) |
| PolycombCyclo_16OSC.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 158.8 | 2019-08-07 | 76cc4d2cd3 | Polycomb15_waves_cyclo | 16 | 618 (501) |
| PolycombCyclo_32OSC_GlobalH.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 156.2 | 2019-08-22 | a6830b0f4c | PolycombCyclo_32OSC_GlobalH | 32 | 622 (622) |
| PolycombCyclo_3OSC_GlobalH.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 156.1 | 2019-08-24 | 6e7b92a1d8 | PolycombCyclo_3OSC_GlobalH | 3 | 631 (641) |
| PolycombCyclo_16OSC_GlobalH.ens | ~/Documents/ENSEMBLES_REAKTOR/CYCLO<br>~/Dropbox (Personal)/ENS 2019/CYCLO | 156.9 | 2019-08-24 | f75707095b | PolycombCyclo_16OSC_GlobalH | 16 | 629 (630) |
| polycomb_newlfo.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 158.9 | 2019-09-11 | 6028da1b1f | polycomb_newlfo | 32 | 649 (647) |
| polycomb_newlfo_choir.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 160.8 | 2019-12-02 | 2c0fd02f3b | polycomb_newlfo_choir | 24 | 676 (674) |
| polycomb_newlfo3.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 160.7 | 2019-12-31 | 64a3b3160e | polycomb_newlfo_choir | 24 | 672 (670) |
| polycomb_newlfo2.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 160.7 | 2020-01-18 | 3a02a994bb | polycomb_newlfo_choir | 24 | 671 (669) |
| polycomb_newlfo4.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 162.6 | 2020-09-21 | 9a0caa8195 | polycomb_newlfo4 | 24 | 681 (681) |
| polycomb_newlfo5_stereo.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 162.7 | 2020-09-21 | cb8710a184 | polycomb_newlfo4 | 24 | 682 (682) |
| polycomb_newlfo5.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 162.9 | 2020-09-22 | 7a65243f8b | polycomb_newlfo4 | 24 | 688 (688) |
| polycomb_newlfo6_stereo.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 155.5 | 2020-09-26 | b835deb2dd | polycomb_newlfo6_stereo | 24 | 401 (401) |
| polycomb_newlfo6.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 155.8 | 2020-09-26 | 47522d3c63 | polycomb_newlfo6 | 24 | 402 (402) |
| polycomb_newlfo3_midi.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 159.3 | 2020-10-28 | 785b998942 | polycomb_newlfo3_midi | 24 | 680 (680) |
| polycomb_newlfo6_stereo_midi.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 154.8 | 2020-10-29 | 572f6bcfbe | polycomb_newlfo6_stereo | 24 | 401 (401) |
| PolyComb_Morph.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 163.5 | 2021-01-26 | d3f7fbe6ee | PolyComb_Morph | 16 | 710 (485) |
| PolyComb_Morph2.ens | ~/Documents/ENSEMBLES_REAKTOR<br>~/Dropbox (Personal)/ENS 2019 | 156.1 | 2021-01-26 | 1aa850ebd7 | PolyComb_Morph2 | 24 | 404 (404) |
| PolyComb_Espills_REAPER.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/ATEMPORALS/ESPILLS/ESPILLS EC /audio/ENS<br>~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/ESPILLS_LEV/audio/ENS | 147.3 | 2021-08-09 | aa6c783430 | PolyComb_Espills_REAPER | 16 | 29 (29) |
| PolyComb_Espills_REAPER_2.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/ATEMPORALS/ESPILLS/ESPILLS EC /audio/ENS<br>~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/ESPILLS_LEV/audio/ENS | 147.3 | 2021-08-09 | 42e8f7d4f9 | PolyComb_Espills_REAPER_2 | 16 | 28 (28) |
| PolyComb_10_espills_quad_24_cristalls.ens | ~/Dropbox (Personal)/SANDGLASSDUST/ENS | 8.8 | 2021-08-13 | d187ec054e | PolyComb_10_espills_quad | 24 | 368 (368) |
| PolyComb_Astral.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/WOOSH_DGTLAMS/AUDIO/ENS | 153.5 | 2022-01-27 | 18f923e92d | PolyComb_Astral | 16 | 408 (408) |
| PolyComb_arp.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/WOOSH_DGTLAMS/AUDIO/ENS | 155.6 | 2022-01-28 | 85c99c76d6 | PolyComb_arp | 16 | 408 (408) |
| PolyComb_Astral_saws.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/WOOSH_DGTLAMS/AUDIO/ENS | 154.9 | 2022-01-28 | 1e3284ea0f | PolyComb_Astral_saws | 16 | 409 (409) |
| PolyComb_2022.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/WOOSH_DGTLAMS/AUDIO/ENS | 148.3 | 2022-01-28 | 7d522bdd49 | PolyComb_2022 | 16 | 70 (70) |
| PolyComb_DUOMO_L.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/LEV2022/FORMS/MOVIMENT_2/P5/BP_PERLIN | 148.3 | 2022-02-13 | fd0d1603c9 | PolyComb_2022 | 16 | 70 (70) |
| PolyComb_LEV.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/ATEMPORALS/FORMS/P5/BP_PERLIN | 157.4 | 2022-02-13 | 51c3fb038d | None |  | 0 (0) |
| PolyComb_LEV.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/LEV2022/FORMS/MOVIMENT_2/ENS | 157.4 | 2022-02-13 | f40c367286 | PolyComb_2022 | 16 | 72 (85) |
| PolyComb_Parallels.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/GENESIS/SHOWROOM/SOUND | 157.5 | 2022-05-30 | 534cc6f29a | PolyComb_Parallels | 20 | 77 (90) |
| PolyComb_Morph2.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/LUMA_HORIZON/ENS<br>~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/LUMA_HORIZON/SOFT/HORIZON_LUMA/ENS | 156.1 | 2022-08-18 | aa139885e5 | PolyComb_Morph2 | 24 | 404 (404) |
| PolyComb_LEV.ens | ~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/GENESIS/SHOWROOM/SOUND/PARALLELS_SONIF/MAX | 157.4 | 2022-10-16 | 2c5ace52ec | PolyComb_Parallels | 20 | 72 (85) |
| POLYCOMB_2025.ens | ~/Desktop | 10.9 | 2025-09-21 | dbc8375bc5 | POLYCOMB_2025 | 24 | 403 (403) |
| POLYCOMB_2025_8ch.ens | ~/Desktop | 10.8 | 2025-09-30 | 917f2603e0 | POLYCOMB_2025_8ch | 24 | 403 (403) |
| polycomb_midi_simple_c.ens.ens | ~/PM Dropbox/PLAYMODES_STUDIO/2026/LIQUIDTILES_BIENAL/SOFT/SHARED_DATA/Ensembles<br>~/PM Dropbox/PLAYMODES_STUDIO/2026/LIQUIDTILES_BIENAL/SOFT/SHARED_DATA_DBOX/Ensembles | 153.8 | 2026-02-19 | 045c3de6d6 | polycomb_midi_simple_c | 10 | 404 (404) |
| PolyComb_1.7.ens | ~/Downloads | 3.7 | 2026-10-19 | 6cf3811c13 | PolyComb_1.7 | 24 | 210 (210) |

Online-only placeholders (not opened, not downloaded):

- `~/Library/CloudStorage/GoogleDrive-santi@playmodes.com/Unitats compartides/PLAYMODES_STUDIO/PROJECTES/2022/WOOSH_DGTLAMS/AUDIO/ENS/combsynth_stereo_gliss.ens` (362242 bytes, 2019-05-12 20:31)

## T2. Structure families

| F | first file | date | line | voices | outs | keys | parent (Jaccard, +/- keys) | other members |
|---|---|---|---|---|---|---|---|---|
| F0 | PolyComb_1.7 | 2017-01-01 | 1.7 | 24 | 2 | 229 | - |  |
| F1 | PolyComb_6_beta_Espills | 2018-06-20 | 6 | 24 | 2 | 374 | F0 (0.47, +180/-35) |  |
| F2 | PolyComb_7_beta_Espills | 2018-07-01 | 7 | 24 | 2 | 423 | F1 (0.49, +160/-111) |  |
| F3 | PolyComb_8_beta_Espills | 2018-07-04 | 8-10 | 24 | 2 | 459 | F2 (0.70, +97/-61) |  |
| F4 | PolyComb_9_32OSC | 2018-07-13 | 8-10 | 32 | 2 | 465 | F3 (0.99, +6/-0) |  |
| F5 | PolyComb_10_espills_quad | 2018-07-16 | 8-10 | 24 | 4 | 416 | F4 (0.89, +0/-53) | PolyComb_10_espills_quad_24.ens, PolyComb_10_espills_quad_24_cristalls copia.ens, PolyComb_10_espills_quad_24_cristalls.ens |
| F6 | PolyComb_16osc | 2018-07-16 | 8-10 | 16 | 2 | 467 | F4 (1.00, +0/-0) | PolyComb_16osc_sonificator.ens, PolyComb_16osc_mass.ens |
| F7 | PolyComb_4osc_sonificator | 2018-08-03 | sonificator | 4 | 2 | 432 | F4 (0.74, +51/-84) |  |
| F8 | PolyComb_4osc_sonificator_2 | 2018-08-15 | sonificator | 4 | 4 | 384 | F5 (0.31, +196/-225) | PolyComb_4osc_sonificator_3.ens |
| F9 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | 2018-08-27 | sonificator | ? | ? | 384 | F8 (0.78, +47/-46) | ESPILLS_reaktor_bank.ssf |
| F10 | PolyComb_4osc_sonificator_4_minimal | 2018-09-02 | sonificator | 4 | 4 | 385 | F9 (1.00, +0/-0) | PolyComb_4osc_sonificator_4_minimal-GLORIETA.ens |
| F11 | desfases | 2018-12-14 | desfases | 16 | 2 | 227 | F8 (0.20, +127/-283) | desfases.ens |
| F12 | polycomb32_octa | 2019-01-26 | desfases | 32 | 8 | 227 | F11 (0.99, +1/-1) |  |
| F13 | polycomb32_16 | 2019-02-18 | desfases | 16 | 16 | 249 | F11 (0.92, +19/-1) | polycomb32_16_smoothCut.ens |
| F14 | polycomb_reese | 2019-06-23 | cyclo | 14 | 14 | 270 | F11 (0.79, +50/-7) |  |
| F15 | Polycomb15_waves_cyclo | 2019-08-07 | cyclo | 16 | 8 | 268 | F14 (0.98, +2/-4) | PolycombCyclo_16OSC.ens |
| F16 | PolycombCyclo_3OSC | 2019-08-07 | cyclo | 3 | 8 | 268 | F15 (1.00, +0/-0) |  |
| F17 | PolycombCyclo_32OSC_GlobalH | 2019-08-22 | cyclo | 32 | 8 | 248 | F14 (0.67, +40/-62) |  |
| F18 | PolycombCyclo_3OSC_GlobalH | 2019-08-24 | cyclo | 3 | 8 | 235 | F17 (0.93, +2/-15) |  |
| F19 | PolycombCyclo_16OSC_GlobalH | 2019-08-24 | cyclo | 16 | 8 | 248 | F17 (1.00, +0/-0) |  |
| F20 | polycomb_newlfo | 2019-09-11 | newlfo | 32 | 8 | 281 | F17 (0.35, +144/-111) |  |
| F21 | polycomb_newlfo_choir | 2019-12-02 | newlfo | 24 | 8 | 299 | F20 (0.80, +41/-24) | polycomb_newlfo3.ens, polycomb_newlfo2.ens |
| F22 | polycomb_newlfo4 | 2020-09-21 | newlfo | 24 | 8 | 357 | F21 (0.84, +55/-1) | polycomb_newlfo5_stereo.ens, polycomb_newlfo5.ens |
| F23 | polycomb_newlfo6_stereo | 2020-09-26 | newlfo6/2025 | 24 | 2 | 371 | F22 (0.79, +49/-34) | polycomb_newlfo6_stereo_midi.ens |
| F24 | polycomb_newlfo6 | 2020-09-26 | newlfo6/2025 | 24 | 8 | 371 | F23 (0.98, +6/-2) |  |
| F25 | polycomb_newlfo3_midi | 2020-10-28 | newlfo | 24 | 8 | 302 | F21 (0.83, +29/-25) |  |
| F26 | PolyComb_Morph | 2021-01-26 | morph | 16 | 16 | 352 | F25 (0.79, +64/-14) |  |
| F27 | PolyComb_Morph2 | 2021-01-26 | newlfo6/2025 | 24 | 8 | 380 | F24 (0.72, +66/-57) | PolyComb_Morph2.ens |
| F28 | PolyComb_Espills_REAPER | 2021-08-09 | reaper/2022 | 16 | 4 | 415 | F23 (0.28, +245/-197) |  |
| F29 | PolyComb_Espills_REAPER_2 | 2021-08-09 | reaper/2022 | 16 | 4 | 415 | F28 (0.93, +16/-16) |  |
| F30 | PolyComb_Astral | 2022-01-27 | astral/arp | 16 | 4 | 360 | F27 (0.71, +53/-73) |  |
| F31 | PolyComb_arp | 2022-01-28 | astral/arp | 16 | 4 | 465 | F30 (0.67, +135/-30) |  |
| F32 | PolyComb_Astral_saws | 2022-01-28 | astral/arp | 16 | 4 | 430 | F31 (0.88, +10/-45) |  |
| F33 | PolyComb_2022 | 2022-01-28 | reaper/2022 | 16 | 2 | 419 | F28 (0.89, +27/-23) | PolyComb_DUOMO_L.ens, PolyComb_LEV.ens |
| F34 | PolyComb_Parallels | 2022-05-30 | reaper/2022 | 20 | 2 | 419 | F33 (1.00, +0/-0) | PolyComb_LEV.ens |
| F35 | POLYCOMB_2025 | 2025-09-21 | newlfo6/2025 | 24 | 2 | 367 | F27 (0.95, +2/-15) |  |
| F36 | POLYCOMB_2025_8ch | 2025-09-30 | newlfo6/2025 | 24 | 8 | 367 | F35 (1.00, +0/-0) |  |
| F37 | polycomb_midi_simple_c | 2026-02-19 | newlfo6/2025 | 10 | 2 | 384 | F27 (0.96, +10/-6) |  |

## T3. Counts per version line (made-by, not carrying file)

| line | made by | snapshots (states) | unique presets | in Beta | new | new: re-save of a kept preset (same name, 1-3 controls) | new init/test | new kept in layout |
|---|---|---|---|---|---|---|---|---|
| A 1.7 | PolyComb 1.7 (era A) (ported) | 14177 | 217 | 214 | 3 | 3 | 0 | 0 |
| B 6 | PolyComb 6 (era B) (ported) | 4560 | 77 | 67 | 10 | 4 | 0 | 6 |
| C 7 | PolyComb 7 (era C) (ported) | 554 | 11 | 10 | 1 | 0 | 0 | 1 |
| D 8-10 | PolyComb 8 / 9_32OSC / 10 / 16osc (era D) (ported) | 2716 | 65 | 52 | 13 | 5 | 0 | 8 |
| S sonificator | PolyComb_4osc_sonificator* (Aug-Sep 2018, 3 x 4-voice instruments) | 1838 | 220 | 0 | 220 | 32 | 4 | 184 |
| E desfases | desfases / polycomb32_octa / polycomb32_16 (Dec 2018 - Mar 2019) | 2426 | 115 | 0 | 115 | 3 | 5 | 107 |
| Y cyclo | polycomb_reese / Cyclo (Jun - Aug 2019) | 1592 | 123 | 0 | 123 | 0 | 1 | 122 |
| N newlfo | polycomb_newlfo 1-5, choir, 3_midi (Sep 2019 - Sep 2020) | 649 | 110 | 0 | 110 | 19 | 0 | 91 |
| N6 newlfo6/2025 | polycomb_newlfo6 (Sep 2020) = Morph2, POLYCOMB_2025, midi_simple_c | 332 | 34 | 0 | 34 | 5 | 1 | 28 |
| M morph | PolyComb_Morph (Jan 2021, 16 voices, 16 outs) | 54 | 54 | 0 | 54 | 16 | 0 | 38 |
| R reaper/2022 | PolyComb_Espills_REAPER, PolyComb_2022, DUOMO_L, LEV, Parallels (2021-22) | 410 | 98 | 0 | 98 | 19 | 1 | 78 |
| AS astral/arp | PolyComb_Astral, Astral_saws, arp (Jan 2022) | 13 | 5 | 0 | 5 | 0 | 0 | 5 |
| all | | 29321 | 1129 | 343 | 786 | 106 | 12 | 668 |

## T4. Beta slots vs the legacy eras (convert/legacy_presets.json)

| legacy era | made by (this inventory) | confidence | slots |
|---|---|---|---|
| A | PolyComb_1.7 | high | 208 |
| A | PolyComb_1.7 | medium | 2 |
| B | PolyComb_6_beta_Espills | high | 25 |
| B | between 1.7 and PolyComb_6_beta_Espills | low | 9 |
| B' | PolyComb_1.7 | medium | 13 |
| B' | between 1.7 and PolyComb_6_beta_Espills | low | 33 |
| C | PolyComb_7_beta_Espills | high | 10 |
| D | PolyComb_10_espills_quad | high | 12 |
| D | PolyComb_8_beta_Espills | high | 26 |
| D | PolyComb_9_32OSC | high | 14 |

## T5. Proposed layout


### Selected (128)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | pendulun | PolyComb_1.7, SELECTED 1 | PolyComb_1.7 | high | Beta SELECTED 1 |  |
| 2 | clocks | PolyComb_1.7, SELECTED 2 | PolyComb_1.7 | high | Beta SELECTED 2 |  |
| 3 | fluster | PolyComb_1.7, SELECTED 3 | PolyComb_1.7 | high | Beta SELECTED 3 |  |
| 4 | ring modes | PolyComb_1.7, SELECTED 4 | PolyComb_1.7 | high | Beta SELECTED 4 |  |
| 5 | sinecdoque | PolyComb_1.7, SELECTED 5 | PolyComb_1.7 | high | Beta SELECTED 5 |  |
| 6 | prometheus | PolyComb_1.7, SELECTED 6 | PolyComb_1.7 | high | Beta SELECTED 6 |  |
| 7 | magic | PolyComb_1.7, SELECTED 7 | PolyComb_1.7 | high | Beta SELECTED 7, Bank 2 128 |  |
| 8 | space-drone (hold) | PolyComb_1.7, SELECTED 8 | PolyComb_1.7 | high | Beta SELECTED 8 |  |
| 9 | space-drone (hold) 2 | PolyComb_1.7, SELECTED 9 | PolyComb_1.7 | high | Beta SELECTED 9 |  |
| 10 | hit | PolyComb_1.7, SELECTED 10 | PolyComb_1.7 | high | Beta SELECTED 10 |  |
| 11 | harmonics & fm | PolyComb_1.7, SELECTED 11 | PolyComb_1.7 | high | Beta SELECTED 11 |  |
| 12 | atmospheres (hold) | PolyComb_1.7, SELECTED 12 | PolyComb_1.7 | high | Beta SELECTED 12 |  |
| 13 | blades 1 | PolyComb_1.7, SELECTED 13 | PolyComb_1.7 | high | Beta SELECTED 13 |  |
| 14 | blades 2 | PolyComb_1.7, SELECTED 14 | PolyComb_1.7 | high | Beta SELECTED 14 |  |
| 15 | harmonic_drone | PolyComb_1.7, SELECTED 15 | PolyComb_1.7 | high | Beta SELECTED 15 |  |
| 16 | honeybees | PolyComb_1.7, SELECTED 16 | PolyComb_1.7 | high | Beta SELECTED 16 |  |
| 17 | shore | PolyComb_1.7, SELECTED 17 | PolyComb_1.7 | high | Beta SELECTED 17 |  |
| 18 | flight club 1 | PolyComb_1.7, SELECTED 18 | PolyComb_1.7 | high | Beta SELECTED 18 |  |
| 19 | horney | PolyComb_1.7, SELECTED 19 | PolyComb_1.7 | high | Beta SELECTED 19, SELECTED 57 |  |
| 20 | griffi | PolyComb_1.7, SELECTED 20 | PolyComb_1.7 | high | Beta SELECTED 20 |  |
| 21 | cluster n | PolyComb_1.7, SELECTED 21 | PolyComb_1.7 | high | Beta SELECTED 21 |  |
| 22 | evo morales | PolyComb_1.7, SELECTED 22 | PolyComb_1.7 | high | Beta SELECTED 22 |  |
| 23 | balleno | PolyComb_1.7, SELECTED 23 | PolyComb_1.7 | high | Beta SELECTED 23 |  |
| 24 | organ | PolyComb_1.7, SELECTED 24 | PolyComb_1.7 | high | Beta SELECTED 24 |  |
| 25 | buzz | PolyComb_1.7, SELECTED 25 | PolyComb_1.7 | high | Beta SELECTED 25 |  |
| 26 | evolving clusters | PolyComb_1.7, SELECTED 26 | PolyComb_1.7 | high | Beta SELECTED 26 |  |
| 27 | coming trains | PolyComb_1.7, SELECTED 27 | PolyComb_1.7 | high | Beta SELECTED 27 |  |
| 28 | melodies | PolyComb_1.7, SELECTED 28 | PolyComb_1.7 | high | Beta SELECTED 28 |  |
| 29 | harmonic_drone 2 (was "harmonic_drone") | PolyComb_1.7, SELECTED 29 | PolyComb_1.7 | high | Beta SELECTED 29, Bank 2 123 | name also used by Selected 15 (different content) |
| 30 | horror | PolyComb_1.7, SELECTED 30 | PolyComb_1.7 | high | Beta SELECTED 30 |  |
| 31 | cymbals | PolyComb_1.7, SELECTED 31 | PolyComb_1.7 | high | Beta SELECTED 31, Bank 2 109 |  |
| 32 | foundation | PolyComb_1.7, SELECTED 32 | PolyComb_1.7 | high | Beta SELECTED 32 |  |
| 33 | de-foundation | PolyComb_1.7, SELECTED 33 | PolyComb_1.7 | high | Beta SELECTED 33 |  |
| 34 | grounded sky | PolyComb_1.7, SELECTED 34 | PolyComb_1.7 | high | Beta SELECTED 34 |  |
| 35 | violet sky | PolyComb_1.7, SELECTED 35 | PolyComb_1.7 | high | Beta SELECTED 35 |  |
| 36 | purple sky | PolyComb_1.7, SELECTED 36 | PolyComb_1.7 | high | Beta SELECTED 36 |  |
| 37 | stridence | PolyComb_1.7, SELECTED 37 | PolyComb_1.7 | high | Beta SELECTED 37 |  |
| 38 | grey area 3 | PolyComb_1.7, SELECTED 38 | PolyComb_1.7 | high | Beta SELECTED 38 |  |
| 39 | diamond age | PolyComb_1.7, SELECTED 39 | PolyComb_1.7 | high | Beta SELECTED 39, Bank 2 72 |  |
| 40 | abyss | PolyComb_1.7, SELECTED 40 | PolyComb_1.7 | high | Beta SELECTED 40 |  |
| 41 | DMT | PolyComb_1.7, SELECTED 41 | PolyComb_1.7 | high | Beta SELECTED 41, Bank 2 118 |  |
| 42 | drops | PolyComb_1.7, SELECTED 42 | PolyComb_1.7 | high | Beta SELECTED 42, Bank 2 80 |  |
| 43 | daft lead | PolyComb_1.7, SELECTED 43 | PolyComb_1.7 | high | Beta SELECTED 43 |  |
| 44 | aluminium | PolyComb_1.7, SELECTED 44 | PolyComb_1.7 | high | Beta SELECTED 44 |  |
| 45 | subbbbbb | PolyComb_1.7, SELECTED 45 | PolyComb_1.7 | high | Beta SELECTED 45, Bank 2 14 |  |
| 46 | imogen | PolyComb_1.7, SELECTED 46 | PolyComb_1.7 | high | Beta SELECTED 46 |  |
| 47 | molon | PolyComb_1.7, SELECTED 47 | PolyComb_1.7 | high | Beta SELECTED 47 |  |
| 48 | roads | PolyComb_1.7, SELECTED 48 | PolyComb_1.7 | high | Beta SELECTED 48 |  |
| 49 | cat's xither | PolyComb_1.7, SELECTED 49 | PolyComb_1.7 | high | Beta SELECTED 49 |  |
| 50 | atmospheres1 (hold) | PolyComb_1.7, SELECTED 50 | PolyComb_1.7 | high | Beta SELECTED 50, Bank 2 6 |  |
| 51 | honeybees 1 | PolyComb_1.7, SELECTED 51 | PolyComb_1.7 | high | Beta SELECTED 51 |  |
| 52 | melodies 2 (was "melodies") | PolyComb_1.7, SELECTED 52 | PolyComb_1.7 | high | Beta SELECTED 52 | name also used by Selected 28 (different content) |
| 53 | Carl Sagan | PolyComb_1.7, SELECTED 53 | PolyComb_1.7 | high | Beta SELECTED 53 |  |
| 54 | imperial hammer | PolyComb_1.7, SELECTED 54 | PolyComb_1.7 | high | Beta SELECTED 54 |  |
| 55 | imperial hammer2 | PolyComb_1.7, SELECTED 55 | PolyComb_1.7 | high | Beta SELECTED 55 |  |
| 56 | tiovivo | PolyComb_1.7, SELECTED 56 | PolyComb_1.7 | high | Beta SELECTED 56 |  |
| 57 | horney 2 (was "horney") | PolyComb_1.7, SELECTED 19 | PolyComb_1.7 | high | Beta SELECTED 19, SELECTED 57 | same preset as Selected 19; name also used by Selected 19 (different content) |
| 58 | galvanizer | PolyComb_1.7, SELECTED 58 | PolyComb_1.7 | high | Beta SELECTED 58 |  |
| 59 | reversed atmospheres | PolyComb_1.7, SELECTED 59 | PolyComb_1.7 | high | Beta SELECTED 59 |  |
| 60 | keyed atmospheres | PolyComb_1.7, SELECTED 60 | PolyComb_1.7 | high | Beta SELECTED 60 |  |
| 61 | kakophon | PolyComb_1.7, SELECTED 61 | PolyComb_1.7 | high | Beta SELECTED 61 |  |
| 62 | the moon | PolyComb_1.7, SELECTED 62 | PolyComb_1.7 | high | Beta SELECTED 62 |  |
| 63 | goaul | PolyComb_1.7, SELECTED 63 | PolyComb_1.7 | high | Beta SELECTED 63 |  |
| 64 | hard minor | PolyComb_1.7, SELECTED 64 | PolyComb_1.7 | high | Beta SELECTED 64 |  |
| 65 | mongolia | PolyComb_1.7, SELECTED 65 | PolyComb_1.7 | high | Beta SELECTED 65 |  |
| 66 | 256 | PolyComb_1.7, SELECTED 66 | PolyComb_1.7 | high | Beta SELECTED 66 |  |
| 67 | 257 | PolyComb_1.7, SELECTED 67 | PolyComb_1.7 | high | Beta SELECTED 67 |  |
| 68 | 258 | PolyComb_1.7, SELECTED 68 | PolyComb_1.7 | high | Beta SELECTED 68 |  |
| 69 | 259 | PolyComb_1.7, SELECTED 69 | PolyComb_1.7 | high | Beta SELECTED 69 |  |
| 70 | temples | PolyComb_1.7, SELECTED 70 | PolyComb_1.7 | high | Beta SELECTED 70 |  |
| 71 | boiling cobalt | PolyComb_1.7, SELECTED 71 | PolyComb_1.7 | high | Beta SELECTED 71 |  |
| 72 | iniciation | PolyComb_1.7, SELECTED 72 | PolyComb_1.7 | high | Beta SELECTED 72 |  |
| 73 | slow mutations | PolyComb_1.7, SELECTED 73 | PolyComb_1.7 | high | Beta SELECTED 73 |  |
| 74 | slow mutations 1 | PolyComb_1.7, SELECTED 74 | PolyComb_1.7 | high | Beta SELECTED 74 |  |
| 75 | niblock | PolyComb_1.7, SELECTED 75 | PolyComb_1.7 | high | Beta SELECTED 75 |  |
| 76 | domestic violence | PolyComb_1.7, SELECTED 76 | PolyComb_1.7 | high | Beta SELECTED 76 |  |
| 77 | domestic violence 1 | PolyComb_1.7, SELECTED 77 | PolyComb_1.7 | high | Beta SELECTED 77 |  |
| 78 | bass | PolyComb_1.7, SELECTED 78 | PolyComb_1.7 | high | Beta SELECTED 78 |  |
| 79 | iniciation2 | PolyComb_1.7, SELECTED 79 | PolyComb_1.7 | high | Beta SELECTED 79 |  |
| 80 | sandstorm | PolyComb_1.7, SELECTED 80 | PolyComb_1.7 | high | Beta SELECTED 80 |  |
| 81 | clean | PolyComb_6_beta_Espills, SELECTED 81 | PolyComb_1.7 | medium | Beta SELECTED 81 |  |
| 82 | dust | PolyComb_6_beta_Espills, SELECTED 82 | PolyComb_1.7 | medium | Beta SELECTED 82 |  |
| 83 | shepard | PolyComb_6_beta_Espills, SELECTED 83 | PolyComb_1.7 | medium | Beta SELECTED 83 |  |
| 84 | alive | PolyComb_6_beta_Espills, SELECTED 84 | PolyComb_1.7 | medium | Beta SELECTED 84 |  |
| 85 | alive 1 | PolyComb_6_beta_Espills, SELECTED 85 | PolyComb_1.7 | medium | Beta SELECTED 85 |  |
| 86 | alive2 | PolyComb_6_beta_Espills, SELECTED 86 | PolyComb_1.7 | medium | Beta SELECTED 86 |  |
| 87 | LULLABY | PolyComb_6_beta_Espills, SELECTED 87 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 87 |  |
| 88 | OBOES | PolyComb_6_beta_Espills, SELECTED 88 | PolyComb_1.7 | medium | Beta SELECTED 88 |  |
| 89 | ATLANTIS | PolyComb_6_beta_Espills, SELECTED 89 | PolyComb_1.7 | medium | Beta SELECTED 89 |  |
| 90 | ENO | PolyComb_6_beta_Espills, SELECTED 90 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 90 |  |
| 91 | BRIAN | PolyComb_6_beta_Espills, SELECTED 91 | PolyComb_1.7 | medium | Beta SELECTED 91 |  |
| 92 | BRIAN 1 | PolyComb_6_beta_Espills, SELECTED 92 | PolyComb_1.7 | medium | Beta SELECTED 92 |  |
| 93 | BRIAN 2 | PolyComb_6_beta_Espills, SELECTED 93 | PolyComb_1.7 | medium | Beta SELECTED 93 |  |
| 94 | Auto-BRIAN | PolyComb_6_beta_Espills, SELECTED 94 | PolyComb_1.7 | medium | Beta SELECTED 94 |  |
| 95 | VERYLOW | PolyComb_6_beta_Espills, SELECTED 95 | PolyComb_1.7 | medium | Beta SELECTED 95 |  |
| 96 | VERYLOW 1 | PolyComb_6_beta_Espills, SELECTED 96 | PolyComb_1.7 | medium | Beta SELECTED 96 |  |
| 97 | HIGH SUBHARMINICS | PolyComb_6_beta_Espills, SELECTED 97 | PolyComb_1.7 | medium | Beta SELECTED 97 |  |
| 98 | subharmonics | PolyComb_6_beta_Espills, SELECTED 98 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 98 |  |
| 99 | FENCE | PolyComb_6_beta_Espills, SELECTED 99 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 99 |  |
| 100 | WORLD WAR | PolyComb_6_beta_Espills, SELECTED 100 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 100 |  |
| 101 | DISSONANCES | PolyComb_6_beta_Espills, SELECTED 101 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 101 |  |
| 102 | DISSONANCES 1 | PolyComb_6_beta_Espills, SELECTED 102 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 102 |  |
| 103 | grey1 | PolyComb_6_beta_Espills, SELECTED 103 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 103 |  |
| 104 | grey2 | PolyComb_6_beta_Espills, SELECTED 104 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 104 |  |
| 105 | grey3 | PolyComb_6_beta_Espills, SELECTED 105 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 105 |  |
| 106 | grey4 | PolyComb_6_beta_Espills, SELECTED 106 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 106 |  |
| 107 | init1 | PolyComb_6_beta_Espills, SELECTED 107 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 107 |  |
| 108 | electric moon | PolyComb_6_beta_Espills, SELECTED 108 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 108 |  |
| 109 | SCALES | PolyComb_6_beta_Espills, SELECTED 109 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 109 |  |
| 110 | electric moon 2 | PolyComb_6_beta_Espills, SELECTED 110 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 110 | near of 2018 97 "ELECTRIC MOON" (2) |
| 111 | armonic minor | PolyComb_6_beta_Espills, SELECTED 111 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 111 |  |
| 112 | SEQUENCES | PolyComb_6_beta_Espills, SELECTED 112 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 112 |  |
| 113 | THALASSA | PolyComb_6_beta_Espills, SELECTED 113 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 113 |  |
| 114 | SEVENTH SENSE | PolyComb_6_beta_Espills, SELECTED 114 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 114 |  |
| 115 | MAJOR SENSE | PolyComb_6_beta_Espills, SELECTED 115 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 115 |  |
| 116 | abyss 1 | PolyComb_6_beta_Espills, SELECTED 116 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 116 |  |
| 117 | cla' | PolyComb_6_beta_Espills, SELECTED 117 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 117 |  |
| 118 | cla' 1 | PolyComb_6_beta_Espills, SELECTED 118 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 118 |  |
| 119 | cla' 2 | PolyComb_6_beta_Espills, SELECTED 119 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 119 |  |
| 120 | nicenoise | PolyComb_6_beta_Espills, SELECTED 120 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 120 |  |
| 121 | VENT | PolyComb_6_beta_Espills, SELECTED 121 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 121 | near of 2018 98 "VENT 1" (3) |
| 122 | 258 2 (was "258") | PolyComb_6_beta_Espills, SELECTED 122 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 122 | name also used by Selected 68 (different content) |
| 123 | 259 2 (was "259") | PolyComb_6_beta_Espills, SELECTED 123 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 123 | name also used by Selected 69 (different content) |
| 124 | 260 | PolyComb_6_beta_Espills, SELECTED 124 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 124 |  |
| 125 | 261 | PolyComb_6_beta_Espills, SELECTED 125 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 125 |  |
| 126 | 262 | PolyComb_6_beta_Espills, SELECTED 126 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 126 |  |
| 127 | reparar | PolyComb_6_beta_Espills, SELECTED 127 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 127 |  |
| 128 | postworld landscapes | PolyComb_6_beta_Espills, SELECTED 128 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta SELECTED 128 |  |

### Classic (128)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | hit1 | PolyComb_1.7, Bank 2 1 | PolyComb_1.7 | high | Beta Bank 2 1 |  |
| 2 | hit2 | PolyComb_1.7, Bank 2 2 | PolyComb_1.7 | high | Beta Bank 2 2 |  |
| 3 | talker | PolyComb_1.7, Bank 2 3 | PolyComb_1.7 | high | Beta Bank 2 3 |  |
| 4 | chinese | PolyComb_1.7, Bank 2 4 | PolyComb_1.7 | high | Beta Bank 2 4 |  |
| 5 | noise-drone | PolyComb_1.7, Bank 2 5 | PolyComb_1.7 | high | Beta Bank 2 5 |  |
| 6 | atmospheres1 (hold) Classic (was "atmospheres1 (hold)") | PolyComb_1.7, SELECTED 50 | PolyComb_1.7 | high | Beta SELECTED 50, Bank 2 6 | same preset as Selected 50; name also used by Selected 50 (different content) |
| 7 | jackson 1 | PolyComb_1.7, Bank 2 7 | PolyComb_1.7 | high | Beta Bank 2 7 |  |
| 8 | harmonics | PolyComb_1.7, Bank 2 8 | PolyComb_1.7 | high | Beta Bank 2 8 |  |
| 9 | lazer | PolyComb_1.7, Bank 2 9 | PolyComb_1.7 | high | Beta Bank 2 9 |  |
| 10 | space-drone (hold) Classic (was "space-drone (hold)") | PolyComb_1.7, Bank 2 10 | PolyComb_1.7 | high | Beta Bank 2 10 | name also used by Selected 8 (different content) |
| 11 | atmospheres 2 (hold) | PolyComb_1.7, Bank 2 11 | PolyComb_1.7 | high | Beta Bank 2 11 |  |
| 12 | cluster | PolyComb_1.7, Bank 2 12 | PolyComb_1.7 | high | Beta Bank 2 12 |  |
| 13 | earthquake | PolyComb_1.7, Bank 2 13 | PolyComb_1.7 | high | Beta Bank 2 13 |  |
| 14 | subbbbbb Classic (was "subbbbbb") | PolyComb_1.7, SELECTED 45 | PolyComb_1.7 | high | Beta SELECTED 45, Bank 2 14 | same preset as Selected 45; name also used by Selected 45 (different content) |
| 15 | blades | PolyComb_1.7, Bank 2 15 | PolyComb_1.7 | high | Beta Bank 2 15 |  |
| 16 | bass Classic (was "bass") | PolyComb_1.7, Bank 2 16 | PolyComb_1.7 | high | Beta Bank 2 16 | name also used by Selected 78 (different content) |
| 17 | eighties | PolyComb_1.7, Bank 2 17 | PolyComb_1.7 | high | Beta Bank 2 17 |  |
| 18 | honey | PolyComb_1.7, Bank 2 18 | PolyComb_1.7 | high | Beta Bank 2 18 |  |
| 19 | detuned | PolyComb_1.7, Bank 2 19 | PolyComb_1.7 | high | Beta Bank 2 19 |  |
| 20 | falling | PolyComb_1.7, Bank 2 20 | PolyComb_1.7 | high | Beta Bank 2 20 |  |
| 21 | falling 1 | PolyComb_1.7, Bank 2 21 | PolyComb_1.7 | high | Beta Bank 2 21 |  |
| 22 | shore Classic (was "shore") | PolyComb_1.7, Bank 2 22 | PolyComb_1.7 | high | Beta Bank 2 22 | name also used by Selected 17 (different content) |
| 23 | medusae | PolyComb_1.7, Bank 2 23 | PolyComb_1.7 | high | Beta Bank 2 23 |  |
| 24 | flight club | PolyComb_1.7, Bank 2 24 | PolyComb_1.7 | high | Beta Bank 2 24 |  |
| 25 | test | PolyComb_1.7, Bank 2 25 | PolyComb_1.7 | high | Beta Bank 2 25 |  |
| 26 | yas | PolyComb_1.7, Bank 2 26 | PolyComb_1.7 | high | Beta Bank 2 26 |  |
| 27 | sweeper | PolyComb_1.7, Bank 2 27 | PolyComb_1.7 | high | Beta Bank 2 27 |  |
| 28 | symmetry | PolyComb_1.7, Bank 2 28 | PolyComb_1.7 | high | Beta Bank 2 28 |  |
| 29 | symmetry 1 | PolyComb_1.7, Bank 2 29 | PolyComb_1.7 | high | Beta Bank 2 29 |  |
| 30 | horny | PolyComb_1.7, Bank 2 30 | PolyComb_1.7 | high | Beta Bank 2 30 |  |
| 31 | shore2 | PolyComb_1.7, Bank 2 31 | PolyComb_1.7 | high | Beta Bank 2 31 |  |
| 32 | eighties 1 | PolyComb_1.7, Bank 2 32 | PolyComb_1.7 | high | Beta Bank 2 32 |  |
| 33 | yas2 | PolyComb_1.7, Bank 2 33 | PolyComb_1.7 | high | Beta Bank 2 33 |  |
| 34 | circuz | PolyComb_1.7, Bank 2 34 | PolyComb_1.7 | high | Beta Bank 2 34 |  |
| 35 | mclaren | PolyComb_1.7, Bank 2 35 | PolyComb_1.7 | high | Beta Bank 2 35 |  |
| 36 | mysteriund | PolyComb_1.7, Bank 2 36 | PolyComb_1.7 | high | Beta Bank 2 36 |  |
| 37 | mysteriund 1 | PolyComb_1.7, Bank 2 37 | PolyComb_1.7 | high | Beta Bank 2 37 |  |
| 38 | cluster n Classic (was "cluster n") | PolyComb_1.7, Bank 2 38 | PolyComb_1.7 | high | Beta Bank 2 38 | name also used by Selected 21 (different content) |
| 39 | sheppards ambulance | PolyComb_1.7, Bank 2 39 | PolyComb_1.7 | high | Beta Bank 2 39 |  |
| 40 | major | PolyComb_1.7, Bank 2 40 | PolyComb_1.7 | high | Beta Bank 2 40 |  |
| 41 | rhody | PolyComb_1.7, Bank 2 41 | PolyComb_1.7 | high | Beta Bank 2 41 |  |
| 42 | rhody 1 | PolyComb_1.7, Bank 2 42 | PolyComb_1.7 | high | Beta Bank 2 42 |  |
| 43 | minor | PolyComb_1.7, Bank 2 43 | PolyComb_1.7 | high | Beta Bank 2 43 |  |
| 44 | lead | PolyComb_1.7, Bank 2 44 | PolyComb_1.7 | high | Beta Bank 2 44 |  |
| 45 | lead2 | PolyComb_1.7, Bank 2 45 | PolyComb_1.7 | high | Beta Bank 2 45 |  |
| 46 | sweeper 1 | PolyComb_1.7, Bank 2 46 | PolyComb_1.7 | high | Beta Bank 2 46 |  |
| 47 | sweeper 2 | PolyComb_1.7, Bank 2 47 | PolyComb_1.7 | high | Beta Bank 2 47 |  |
| 48 | balleno Classic (was "balleno") | PolyComb_1.7, Bank 2 48 | PolyComb_1.7 | high | Beta Bank 2 48 | name also used by Selected 23 (different content) |
| 49 | apocalypse | PolyComb_1.7, Bank 2 49 | PolyComb_1.7 | high | Beta Bank 2 49 |  |
| 50 | organ Classic (was "organ") | PolyComb_1.7, Bank 2 50 | PolyComb_1.7 | high | Beta Bank 2 50 | name also used by Selected 24 (different content) |
| 51 | riser | PolyComb_1.7, Bank 2 51 | PolyComb_1.7 | high | Beta Bank 2 51 |  |
| 52 | buzz Classic (was "buzz") | PolyComb_1.7, Bank 2 52 | PolyComb_1.7 | high | Beta Bank 2 52 | name also used by Selected 25 (different content) |
| 53 | thunder | PolyComb_1.7, Bank 2 53 | PolyComb_1.7 | high | Beta Bank 2 53 |  |
| 54 | imogen Classic (was "imogen") | PolyComb_1.7, Bank 2 54 | PolyComb_1.7 | high | Beta Bank 2 54 | name also used by Selected 46 (different content) |
| 55 | orchestra | PolyComb_1.7, Bank 2 55 | PolyComb_1.7 | high | Beta Bank 2 55 |  |
| 56 | orchestra 1 | PolyComb_1.7, Bank 2 56 | PolyComb_1.7 | high | Beta Bank 2 56 |  |
| 57 | evolving clusters Classic (was "evolving clusters") | PolyComb_1.7, Bank 2 57 | PolyComb_1.7 | high | Beta Bank 2 57 | name also used by Selected 26 (different content) |
| 58 | evolving clusters 1 | PolyComb_1.7, Bank 2 58 | PolyComb_1.7 | high | Beta Bank 2 58 |  |
| 59 | evolving clusters 2 | PolyComb_1.7, Bank 2 59 | PolyComb_1.7 | high | Beta Bank 2 59 |  |
| 60 | lullaby Classic (was "lullaby") | PolyComb_1.7, Bank 2 60 | PolyComb_1.7 | high | Beta Bank 2 60 | name also used by Selected 87 (different content) |
| 61 | microhorns | PolyComb_1.7, Bank 2 61 | PolyComb_1.7 | high | Beta Bank 2 61 |  |
| 62 | microorganisms | PolyComb_1.7, Bank 2 62 | PolyComb_1.7 | high | Beta Bank 2 62 |  |
| 63 | microorganisms 1 | PolyComb_1.7, Bank 2 63 | PolyComb_1.7 | high | Beta Bank 2 63 |  |
| 64 | babas | PolyComb_1.7, Bank 2 64 | PolyComb_1.7 | high | Beta Bank 2 64 |  |
| 65 | microtonal resonators | PolyComb_1.7, Bank 2 65 | PolyComb_1.7 | high | Beta Bank 2 65 |  |
| 66 | microtonal resonators 1 | PolyComb_1.7, Bank 2 66 | PolyComb_1.7 | high | Beta Bank 2 66 |  |
| 67 | wider | PolyComb_1.7, Bank 2 67 | PolyComb_1.7 | high | Beta Bank 2 67 |  |
| 68 | crustacis | PolyComb_1.7, Bank 2 68 | PolyComb_1.7 | high | Beta Bank 2 68 |  |
| 69 | medusa2 | PolyComb_1.7, Bank 2 69 | PolyComb_1.7 | high | Beta Bank 2 69 |  |
| 70 | medusa3 | PolyComb_1.7, Bank 2 70 | PolyComb_1.7 | high | Beta Bank 2 70 |  |
| 71 | atmospheres1 (hold) 1 | PolyComb_1.7, Bank 2 71 | PolyComb_1.7 | high | Beta Bank 2 71 |  |
| 72 | diamond age Classic (was "diamond age") | PolyComb_1.7, SELECTED 39 | PolyComb_1.7 | high | Beta SELECTED 39, Bank 2 72 | same preset as Selected 39; name also used by Selected 39 (different content) |
| 73 | cluster 40 | PolyComb_1.7, Bank 2 73 | PolyComb_1.7 | high | Beta Bank 2 73 |  |
| 74 | cluster 41 | PolyComb_1.7, Bank 2 74 | PolyComb_1.7 | high | Beta Bank 2 74 |  |
| 75 | grey area | PolyComb_1.7, Bank 2 75 | PolyComb_1.7 | high | Beta Bank 2 75 |  |
| 76 | grey area 1 | PolyComb_1.7, Bank 2 76 | PolyComb_1.7 | high | Beta Bank 2 76 |  |
| 77 | grey area 2 | PolyComb_1.7, Bank 2 77 | PolyComb_1.7 | high | Beta Bank 2 77 |  |
| 78 | grey area 3 Classic (was "grey area 3") | PolyComb_1.7, Bank 2 78 | PolyComb_1.7 | high | Beta Bank 2 78 | name also used by Selected 38 (different content) |
| 79 | rasclet | PolyComb_1.7, Bank 2 79 | PolyComb_1.7 | high | Beta Bank 2 79 |  |
| 80 | drops Classic (was "drops") | PolyComb_1.7, SELECTED 42 | PolyComb_1.7 | high | Beta SELECTED 42, Bank 2 80 | same preset as Selected 42; name also used by Selected 42 (different content) |
| 81 | drops 1 | PolyComb_1.7, Bank 2 81 | PolyComb_1.7 | high | Beta Bank 2 81 |  |
| 82 | cat zither | PolyComb_1.7, Bank 2 82 | PolyComb_1.7 | high | Beta Bank 2 82 |  |
| 83 | cat zither 1 | PolyComb_1.7, Bank 2 83 | PolyComb_1.7 | high | Beta Bank 2 83 |  |
| 84 | organistrum | PolyComb_1.7, Bank 2 84 | PolyComb_1.7 | high | Beta Bank 2 84 |  |
| 85 | organistrum 1 | PolyComb_1.7, Bank 2 85 | PolyComb_1.7 | high | Beta Bank 2 85 |  |
| 86 | quarter | PolyComb_1.7, Bank 2 86 | PolyComb_1.7 | high | Beta Bank 2 86 |  |
| 87 | atmos peluda | PolyComb_1.7, Bank 2 87 | PolyComb_1.7 | high | Beta Bank 2 87 |  |
| 88 | atmos peluda 1 | PolyComb_1.7, Bank 2 88 | PolyComb_1.7 | high | Beta Bank 2 88 |  |
| 89 | atmos neta | PolyComb_1.7, Bank 2 89 | PolyComb_1.7 | high | Beta Bank 2 89 |  |
| 90 | big | PolyComb_1.7, Bank 2 90 | PolyComb_1.7 | high | Beta Bank 2 90 |  |
| 91 | SHIFT TO RED | PolyComb_1.7, Bank 2 91 | PolyComb_1.7 | high | Beta Bank 2 91 |  |
| 92 | sequenced guitar | PolyComb_1.7, Bank 2 92 | PolyComb_1.7 | high | Beta Bank 2 92 |  |
| 93 | sequenced guitar 1 | PolyComb_1.7, Bank 2 93 | PolyComb_1.7 | high | Beta Bank 2 93 |  |
| 94 | lute | PolyComb_1.7, Bank 2 94 | PolyComb_1.7 | high | Beta Bank 2 94 |  |
| 95 | glitch industries | PolyComb_1.7, Bank 2 95 | PolyComb_1.7 | high | Beta Bank 2 95 |  |
| 96 | arpeggio | PolyComb_1.7, Bank 2 96 | PolyComb_1.7 | high | Beta Bank 2 96 |  |
| 97 | arpeggio 1 | PolyComb_1.7, Bank 2 97 | PolyComb_1.7 | high | Beta Bank 2 97 |  |
| 98 | noisia | PolyComb_1.7, Bank 2 98 | PolyComb_1.7 | high | Beta Bank 2 98 |  |
| 99 | atmos neta 1 | PolyComb_1.7, Bank 2 99 | PolyComb_1.7 | high | Beta Bank 2 99 |  |
| 100 | altadis | PolyComb_1.7, Bank 2 100 | PolyComb_1.7 | high | Beta Bank 2 100 |  |
| 101 | melodica | PolyComb_1.7, Bank 2 101 | PolyComb_1.7 | high | Beta Bank 2 101 |  |
| 102 | imperium | PolyComb_1.7, Bank 2 102 | PolyComb_1.7 | high | Beta Bank 2 102 |  |
| 103 | foundation Classic (was "foundation") | PolyComb_1.7, Bank 2 103 | PolyComb_1.7 | high | Beta Bank 2 103 | name also used by Selected 32 (different content) |
| 104 | foundation 1 | PolyComb_1.7, Bank 2 104 | PolyComb_1.7 | high | Beta Bank 2 104 |  |
| 105 | formant | PolyComb_1.7, Bank 2 105 | PolyComb_1.7 | high | Beta Bank 2 105 |  |
| 106 | formant 1 | PolyComb_1.7, Bank 2 106 | PolyComb_1.7 | high | Beta Bank 2 106 |  |
| 107 | tricks | PolyComb_1.7, Bank 2 107 | PolyComb_1.7 | high | Beta Bank 2 107 |  |
| 108 | prometheus Classic (was "prometheus") | PolyComb_1.7, Bank 2 108 | PolyComb_1.7 | high | Beta Bank 2 108 | name also used by Selected 6 (different content) |
| 109 | cymbals Classic (was "cymbals") | PolyComb_1.7, SELECTED 31 | PolyComb_1.7 | high | Beta SELECTED 31, Bank 2 109 | same preset as Selected 31; name also used by Selected 31 (different content) |
| 110 | horror Classic (was "horror") | PolyComb_1.7, Bank 2 110 | PolyComb_1.7 | high | Beta Bank 2 110 | name also used by Selected 30 (different content) |
| 111 | horror 1 | PolyComb_1.7, Bank 2 111 | PolyComb_1.7 | high | Beta Bank 2 111 |  |
| 112 | horror 2 | PolyComb_1.7, Bank 2 112 | PolyComb_1.7 | high | Beta Bank 2 112 |  |
| 113 | xenocide | PolyComb_1.7, Bank 2 113 | PolyComb_1.7 | high | Beta Bank 2 113 |  |
| 114 | organ 2 (was "organ") | PolyComb_1.7, Bank 2 114 | PolyComb_1.7 | high | Beta Bank 2 114 | name also used by Selected 24 (different content) |
| 115 | organ 1 | PolyComb_1.7, Bank 2 115 | PolyComb_1.7 | high | Beta Bank 2 115 |  |
| 116 | bacalado | PolyComb_1.7, Bank 2 116 | PolyComb_1.7 | high | Beta Bank 2 116 |  |
| 117 | 11th | PolyComb_1.7, Bank 2 117 | PolyComb_1.7 | high | Beta Bank 2 117 |  |
| 118 | DMT Classic (was "DMT") | PolyComb_1.7, SELECTED 41 | PolyComb_1.7 | high | Beta SELECTED 41, Bank 2 118 | same preset as Selected 41; name also used by Selected 41 (different content) |
| 119 | DMT2 | PolyComb_1.7, Bank 2 119 | PolyComb_1.7 | high | Beta Bank 2 119 |  |
| 120 | prometheus 1 | PolyComb_1.7, Bank 2 120 | PolyComb_1.7 | high | Beta Bank 2 120 |  |
| 121 | prometheus 2 | PolyComb_1.7, Bank 2 121 | PolyComb_1.7 | high | Beta Bank 2 121 |  |
| 122 | harmonics 2 (was "harmonics") | PolyComb_1.7, Bank 2 122 | PolyComb_1.7 | high | Beta Bank 2 122 | name also used by Classic 8 (different content) |
| 123 | harmonic_drone Classic (was "harmonic_drone") | PolyComb_1.7, SELECTED 29 | PolyComb_1.7 | high | Beta SELECTED 29, Bank 2 123 | same preset as Selected 29; name also used by Selected 15 (different content) |
| 124 | absorb1 | PolyComb_1.7, Bank 2 124 | PolyComb_1.7 | high | Beta Bank 2 124 |  |
| 125 | organ 1 2 (was "organ 1") | PolyComb_1.7, Bank 2 125 | PolyComb_1.7 | high | Beta Bank 2 125 | name also used by Classic 115 (different content) |
| 126 | organ 2 | PolyComb_1.7, Bank 2 126 | PolyComb_1.7 | high | Beta Bank 2 126 |  |
| 127 | organ 3 | PolyComb_1.7, Bank 2 127 | PolyComb_1.7 | high | Beta Bank 2 127 |  |
| 128 | magic Classic (was "magic") | PolyComb_1.7, SELECTED 7 | PolyComb_1.7 | high | Beta SELECTED 7, Bank 2 128 | same preset as Selected 7; name also used by Selected 7 (different content) |

### 2018 (111)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | Science Fiction | PolyComb_6_beta_Espills, 2018 1 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 1 |  |
| 2 | Science Fiction2 | PolyComb_6_beta_Espills, 2018 2 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 2 |  |
| 3 | Science Fiction3 | PolyComb_6_beta_Espills, 2018 3 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 3 |  |
| 4 | no worries | PolyComb_6_beta_Espills, 2018 4 | PolyComb_6_beta_Espills | high | Beta 2018 4 |  |
| 5 | postworld landscapes 1 | PolyComb_6_beta_Espills, 2018 5 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 5 |  |
| 6 | hades | PolyComb_6_beta_Espills, 2018 6 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 6 |  |
| 7 | organ 2018 (was "organ") | PolyComb_6_beta_Espills, 2018 7 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 7 | name also used by Selected 24 (different content) |
| 8 | feedbacks | PolyComb_6_beta_Espills, 2018 8 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 8 |  |
| 9 | 256 closest i can get | PolyComb_6_beta_Espills, 2018 9 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 9 |  |
| 10 | 256 closest i can get2 | PolyComb_6_beta_Espills, 2018 10 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | Beta 2018 10 |  |
| 11 | Espills1 | PolyComb_6_beta_Espills, 2018 11 | PolyComb_6_beta_Espills | high | Beta 2018 11 |  |
| 12 | Espills2 | PolyComb_6_beta_Espills, 2018 12 | PolyComb_6_beta_Espills | high | Beta 2018 12 |  |
| 13 | Espills3 | PolyComb_6_beta_Espills, 2018 13 | PolyComb_6_beta_Espills | high | Beta 2018 13 |  |
| 14 | Espills-atonal1 | PolyComb_6_beta_Espills, 2018 14 | PolyComb_6_beta_Espills | high | Beta 2018 14 |  |
| 15 | Espills-atonal2 | PolyComb_6_beta_Espills, 2018 15 | PolyComb_6_beta_Espills | high | Beta 2018 15 |  |
| 16 | Espills-atonal3 | PolyComb_6_beta_Espills, 2018 16 | PolyComb_6_beta_Espills | high | Beta 2018 16 |  |
| 17 | Espills-atonal4 | PolyComb_6_beta_Espills, 2018 17 | PolyComb_6_beta_Espills | high | Beta 2018 17 |  |
| 18 | Espills-atonal5 | PolyComb_6_beta_Espills, 2018 18 | PolyComb_6_beta_Espills | high | Beta 2018 18 |  |
| 19 | Espills-atonal6 | PolyComb_6_beta_Espills, 2018 19 | PolyComb_6_beta_Espills | high | Beta 2018 19 |  |
| 20 | particles of fear | PolyComb_6_beta_Espills, 2018 20 | PolyComb_6_beta_Espills | high | Beta 2018 20 |  |
| 21 | particles of fear 1 | PolyComb_6_beta_Espills, 2018 21 | PolyComb_6_beta_Espills | high | Beta 2018 21 |  |
| 22 | particles of fear 2 | PolyComb_6_beta_Espills, 2018 22 | PolyComb_6_beta_Espills | high | Beta 2018 22 |  |
| 23 | no worries 1 | PolyComb_6_beta_Espills, 2018 23 | PolyComb_6_beta_Espills | high | Beta 2018 23 |  |
| 24 | organ 1 2018 (was "organ 1") | PolyComb_6_beta_Espills, 2018 24 | PolyComb_6_beta_Espills | high | Beta 2018 24 | name also used by Classic 115 (different content) |
| 25 | organ 2 (was "organ") | PolyComb_6_beta_Espills, 2018 25 | PolyComb_6_beta_Espills | high | Beta 2018 25 | name also used by Selected 24 (different content) |
| 26 | harmonics 2018 (was "harmonics") | PolyComb_6_beta_Espills, 2018 26 | PolyComb_6_beta_Espills | high | Beta 2018 26 | name also used by Classic 8 (different content) |
| 27 | INIT | PolyComb_6_beta_Espills, 2018 27 | PolyComb_6_beta_Espills | high | Beta 2018 27 |  |
| 28 | SIMPLE | PolyComb_6_beta_Espills, 2018 28 | PolyComb_6_beta_Espills | high | Beta 2018 28 |  |
| 29 | SIMPLE 1 | PolyComb_6_beta_Espills, 2018 29 | PolyComb_6_beta_Espills | high | Beta 2018 29 |  |
| 30 | SINE | PolyComb_6_beta_Espills, 2018 30 | PolyComb_6_beta_Espills | high | Beta 2018 30 |  |
| 31 | SINE 1 | PolyComb_6_beta_Espills, 2018 31 | PolyComb_6_beta_Espills | high | Beta 2018 31 |  |
| 32 | CRYSTAL TRIGGERS | PolyComb_6_beta_Espills, 2018 32 | PolyComb_6_beta_Espills | high | Beta 2018 32 |  |
| 33 | Espills-atonal3 2 (was "Espills-atonal3") | PolyComb_8_beta_Espills, 2018 33 | PolyComb_8_beta_Espills | high | Beta 2018 33 | name also used by 2018 16 (different content) |
| 34 | crystaline formations | PolyComb_6_beta_Espills, 2018 34 | PolyComb_6_beta_Espills | high | Beta 2018 34 |  |
| 35 | crystaline formations 1 | PolyComb_6_beta_Espills, 2018 35 | PolyComb_6_beta_Espills | high | Beta 2018 35 |  |
| 36 | tonetests | PolyComb_7_beta_Espills, 2018 36 | PolyComb_7_beta_Espills | high | Beta 2018 36 |  |
| 37 | drwho | PolyComb_7_beta_Espills, 2018 37 | PolyComb_7_beta_Espills | high | Beta 2018 37 |  |
| 38 | japanese | PolyComb_7_beta_Espills, 2018 38 | PolyComb_7_beta_Espills | high | Beta 2018 38 |  |
| 39 | japanese 1 | PolyComb_7_beta_Espills, 2018 39 | PolyComb_7_beta_Espills | high | Beta 2018 39 |  |
| 40 | japanese 1 2 (was "japanese 1") | PolyComb_7_beta_Espills, 2018 40 | PolyComb_7_beta_Espills | high | Beta 2018 40 | name also used by 2018 39 (different content) |
| 41 | asummer | PolyComb_7_beta_Espills, 2018 41 | PolyComb_7_beta_Espills | high | Beta 2018 41 |  |
| 42 | asummer2 | PolyComb_7_beta_Espills, 2018 42 | PolyComb_7_beta_Espills | high | Beta 2018 42 |  |
| 43 | drama | PolyComb_8_beta_Espills, 2018 43 | PolyComb_8_beta_Espills | high | Beta 2018 43 |  |
| 44 | wholetone_diamonds | PolyComb_7_beta_Espills, 2018 44 | PolyComb_7_beta_Espills | high | Beta 2018 44 |  |
| 45 | wholetone_triggers | PolyComb_7_beta_Espills, 2018 45 | PolyComb_7_beta_Espills | high | Beta 2018 45 |  |
| 46 | wholetone_melodies | PolyComb_7_beta_Espills, 2018 46 | PolyComb_7_beta_Espills | high | Beta 2018 46 |  |
| 47 | wholetone_tones | PolyComb_8_beta_Espills, 2018 47 | PolyComb_8_beta_Espills | high | Beta 2018 47 |  |
| 48 | atonals | PolyComb_8_beta_Espills, 2018 48 | PolyComb_8_beta_Espills | high | Beta 2018 48 |  |
| 49 | hirajoshi wars | PolyComb_8_beta_Espills, 2018 49 | PolyComb_8_beta_Espills | high | Beta 2018 49 |  |
| 50 | hirajoshi wars 1 | PolyComb_8_beta_Espills, 2018 50 | PolyComb_8_beta_Espills | high | Beta 2018 50 | variant of Espills 24 "alterna" (5) |
| 51 | LOW | PolyComb_8_beta_Espills, 2018 51 | PolyComb_8_beta_Espills | high | Beta 2018 51 | near of Espills 24 "alterna" (3) |
| 52 | 80s device | PolyComb_8_beta_Espills, 2018 52 | PolyComb_8_beta_Espills | high | Beta 2018 52 | variant of Espills 64 "rellotge eloi" (6) |
| 53 | INIT 2 (was "INIT") | PolyComb_8_beta_Espills, 2018 53 | PolyComb_8_beta_Espills | high | Beta 2018 53 | name also used by 2018 27 (different content); near of Espills 24 "alterna" (2) |
| 54 | harmonics 2 (was "harmonics") | PolyComb_8_beta_Espills, 2018 54 | PolyComb_8_beta_Espills | high | Beta 2018 54 | name also used by Classic 8 (different content) |
| 55 | sinecluster | PolyComb_8_beta_Espills, 2018 55 | PolyComb_8_beta_Espills | high | Beta 2018 55 |  |
| 56 | sinecluster 1 | PolyComb_8_beta_Espills, 2018 56 | PolyComb_8_beta_Espills | high | Beta 2018 56 |  |
| 57 | sinecluster 1 2 (was "sinecluster 1") | PolyComb_8_beta_Espills, 2018 57 | PolyComb_8_beta_Espills | high | Beta 2018 57 | name also used by 2018 56 (different content) |
| 58 | melodies japoneses | PolyComb_8_beta_Espills, 2018 58 | PolyComb_8_beta_Espills | high | Beta 2018 58 |  |
| 59 | soundtracks | PolyComb_8_beta_Espills, 2018 59 | PolyComb_8_beta_Espills | high | Beta 2018 59 |  |
| 60 | soundtracks 1 | PolyComb_8_beta_Espills, 2018 60 | PolyComb_8_beta_Espills | high | Beta 2018 60 |  |
| 61 | soundtracks 2 | PolyComb_8_beta_Espills, 2018 61 | PolyComb_8_beta_Espills | high | Beta 2018 61 |  |
| 62 | soundtracks_tonal | PolyComb_8_beta_Espills, 2018 62 | PolyComb_8_beta_Espills | high | Beta 2018 62 |  |
| 63 | soundtracks_whole | PolyComb_8_beta_Espills, 2018 63 | PolyComb_8_beta_Espills | high | Beta 2018 63 |  |
| 64 | triggers_whole | PolyComb_8_beta_Espills, 2018 64 | PolyComb_8_beta_Espills | high | Beta 2018 64 |  |
| 65 | soundtracks_tonal 1 | PolyComb_8_beta_Espills, 2018 65 | PolyComb_8_beta_Espills | high | Beta 2018 65 |  |
| 66 | melodies japoneses 1 | PolyComb_8_beta_Espills, 2018 66 | PolyComb_8_beta_Espills | high | Beta 2018 66 |  |
| 67 | whole_arpeggio | PolyComb_8_beta_Espills, 2018 67 | PolyComb_8_beta_Espills | high | Beta 2018 67 |  |
| 68 | whole_arpeggio 1 | PolyComb_8_beta_Espills, 2018 68 | PolyComb_8_beta_Espills | high | Beta 2018 68 |  |
| 69 | whole_rain | PolyComb_8_beta_Espills, 2018 69 | PolyComb_8_beta_Espills | high | Beta 2018 69 |  |
| 70 | sinecluster_rand | PolyComb_9_32OSC, 2018 70 | PolyComb_9_32OSC | high | Beta 2018 70 |  |
| 71 | soundtracks_tri | PolyComb_9_32OSC, 2018 71 | PolyComb_9_32OSC | high | Beta 2018 71 |  |
| 72 | analog_ride | PolyComb_8_beta_Espills, 2018 72 | PolyComb_8_beta_Espills | high | Beta 2018 72 |  |
| 73 | jazzy-jeffy | PolyComb_9_32OSC, 2018 73 | PolyComb_9_32OSC | high | Beta 2018 73 |  |
| 74 | jazzy-jeffy 1 | PolyComb_9_32OSC, 2018 74 | PolyComb_9_32OSC | high | Beta 2018 74 |  |
| 75 | mass | PolyComb_9_32OSC, 2018 75 | PolyComb_9_32OSC | high | Beta 2018 75 | near of Sonificator 28 "cruzadico 1" (2) |
| 76 | planck | PolyComb_9_32OSC, 2018 76 | PolyComb_9_32OSC | high | Beta 2018 76 |  |
| 77 | particle magma | PolyComb_9_32OSC, 2018 77 | PolyComb_9_32OSC | high | Beta 2018 77 |  |
| 78 | particle magma 1 | PolyComb_9_32OSC, 2018 78 | PolyComb_9_32OSC | high | Beta 2018 78 |  |
| 79 | sakura winds | PolyComb_9_32OSC, 2018 79 | PolyComb_9_32OSC | high | Beta 2018 79 |  |
| 80 | meldoeis espanyoles | PolyComb_9_32OSC, 2018 80 | PolyComb_9_32OSC | high | Beta 2018 80 |  |
| 81 | planck 1 | PolyComb_9_32OSC, 2018 81 | PolyComb_9_32OSC | high | Beta 2018 81 |  |
| 82 | soundtracks_atonal | PolyComb_10_espills_quad_24, 2018 82 | PolyComb_10_espills_quad | high | Beta 2018 82 |  |
| 83 | soundtracks_wholetone | PolyComb_9_32OSC, 2018 83 | PolyComb_9_32OSC | high | Beta 2018 83 |  |
| 84 | sakura winds 1 | PolyComb_9_32OSC, 2018 84 | PolyComb_9_32OSC | high | Beta 2018 84 |  |
| 85 | sakura winds 2 | PolyComb_9_32OSC, 2018 85 | PolyComb_9_32OSC | high | Beta 2018 85 |  |
| 86 | xespills | PolyComb_10_espills_quad_24, 2018 86 | PolyComb_10_espills_quad | high | Beta 2018 86 |  |
| 87 | xespills2 | PolyComb_10_espills_quad, 2018 87 | PolyComb_10_espills_quad | high | Beta 2018 87 |  |
| 88 | espills_clairnets | PolyComb_10_espills_quad_24, 2018 88 | PolyComb_10_espills_quad | high | Beta 2018 88 |  |
| 89 | melodies espills | PolyComb_10_espills_quad_24, 2018 89 | PolyComb_10_espills_quad | high | Beta 2018 89 |  |
| 90 | xespills 1 | PolyComb_10_espills_quad_24, 2018 90 | PolyComb_10_espills_quad | high | Beta 2018 90 |  |
| 91 | xespills 2 | PolyComb_10_espills_quad_24, 2018 91 | PolyComb_10_espills_quad | high | Beta 2018 91 |  |
| 92 | arpegio_whole_espills | PolyComb_10_espills_quad_24, 2018 92 | PolyComb_10_espills_quad | high | Beta 2018 92 |  |
| 93 | soundtracks_wholetone 1 | PolyComb_10_espills_quad_24, 2018 93 | PolyComb_10_espills_quad | high | Beta 2018 93 |  |
| 94 | soundtracks_hirajoshi | PolyComb_10_espills_quad_24, 2018 94 | PolyComb_10_espills_quad | high | Beta 2018 94 |  |
| 95 | xespills_cristalls3 | PolyComb_10_espills_quad_24, 2018 95 | PolyComb_10_espills_quad | high | Beta 2018 95 |  |
| 96 | xespills_cristalls4 | PolyComb_10_espills_quad_24, 2018 96 | PolyComb_10_espills_quad | high | Beta 2018 96 |  |
| 97 | ELECTRIC MOON 2018 (was "ELECTRIC MOON") | PolyComb_6_beta_Espills, Bank 1 3 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | new, playable now | name also used by Selected 108 (different content); near of Selected 110 "electric moon 2" (2) |
| 98 | VENT 1 | PolyComb_6_beta_Espills, Bank 3 2 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | new, playable now | near of Selected 121 "VENT" (3) |
| 99 | WIND | PolyComb_6_beta_Espills, Bank 3 3 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | new, playable now |  |
| 100 | 256 2018 (was "256") | PolyComb_6_beta_Espills, Bank 3 4 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | new, playable now | name also used by Selected 66 (different content); variant of Selected 128 "postworld landscapes" (6) |
| 101 | mmin9 | PolyComb_6_beta_Espills, Bank 3 5 | between 1.7 and PolyComb_6_beta_Espills (version not on disk) | low | new, playable now |  |
| 102 | Espills-atonal3 3 (was "Espills-atonal3") | PolyComb_6_beta_Espills, 2018 33 | PolyComb_6_beta_Espills | high | new, playable now | name also used by 2018 16 (different content); variant of 2018 15 "Espills-atonal2" (5) |
| 103 | drama 2 (was "drama") | PolyComb_7_beta_Espills, 2018 43 | PolyComb_7_beta_Espills | high | new, playable now | name also used by 2018 43 (different content); variant of 2018 43 "drama" (5) |
| 104 | analog | PolyComb_16osc_sonificator, 2018 87 | PolyComb_16osc | high | new, playable now | variant of 2018 105 "sonifica1" (5) |
| 105 | sonifica1 | PolyComb_16osc_sonificator, 2018 88 | PolyComb_16osc | high | new, playable now | near of 2018 108 "sonifica4" (3) |
| 106 | sonifica2 | PolyComb_16osc_sonificator, 2018 89 | PolyComb_16osc | high | new, playable now | near of 2018 107 "sonifica3" (2) |
| 107 | sonifica3 | PolyComb_16osc_sonificator, 2018 90 | PolyComb_16osc | high | new, playable now | near of 2018 106 "sonifica2" (2) |
| 108 | sonifica4 | PolyComb_16osc_sonificator, 2018 91 | PolyComb_16osc | high | new, playable now | near of 2018 107 "sonifica3" (2) |
| 109 | sonifica5 | PolyComb_16osc_sonificator, 2018 92 | PolyComb_16osc | high | new, playable now | near of 2018 108 "sonifica4" (3) |
| 110 | epic | PolyComb_16osc_sonificator, 2018 93 | PolyComb_16osc | high | new, playable now | near of 2018 111 "artemisa" (1) |
| 111 | artemisa | PolyComb_16osc_sonificator, 2018 94 | PolyComb_16osc | high | new, playable now | near of 2018 110 "epic" (1) |

### Espills (128)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | cercle_ilda_vibra | PolyComb_4osc_sonificator, 2018 95 | PolyComb_4osc_sonificator | high | new, needs sonificator | near of Espills 2 "lasers verds" (1) |
| 2 | lasers verds | PolyComb_4osc_sonificator, 2018 96 | PolyComb_4osc_sonificator | high | new, needs sonificator | near of Espills 1 "cercle_ilda_vibra" (1) |
| 3 | Hitchcock | PolyComb_4osc_sonificator_2, Espills 1 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 14 "hitchcock2" (1); layer 1 of an ensemble snapshot |
| 4 | Hitchcock 2 (was "Hitchcock") | PolyComb_4osc_sonificator_2, Espills 1 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 3 (different content); near of Espills 7 "jazzchill" (1); layer 2 of an ensemble snapshot |
| 5 | Hitchcock 3 (was "Hitchcock") | PolyComb_4osc_sonificator_2, Espills 1 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 3 (different content); variant of Espills 8 "jazzchill" (4); layer 3 of an ensemble snapshot |
| 6 | jazzchill | PolyComb_4osc_sonificator_2, Espills 2 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 3 "Hitchcock" (2); layer 1 of an ensemble snapshot |
| 7 | jazzchill 2 (was "jazzchill") | PolyComb_4osc_sonificator_2, Espills 2 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 6 (different content); near of Espills 4 "Hitchcock" (1); layer 2 of an ensemble snapshot |
| 8 | jazzchill 3 (was "jazzchill") | PolyComb_4osc_sonificator_2, Espills 2 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 6 (different content); near of Espills 16 "hitchcock2" (3); layer 3 of an ensemble snapshot |
| 9 | dream drone | PolyComb_4osc_sonificator_2, Espills 3 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of 2018 75 "mass" (3); layer 1 of an ensemble snapshot |
| 10 | dream drone 2 (was "dream drone") | PolyComb_4osc_sonificator_2, Espills 3 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 9 (different content); variant of Espills 8 "jazzchill" (7); layer 3 of an ensemble snapshot |
| 11 | click reso | PolyComb_4osc_sonificator_2, Espills 4 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 3 "Hitchcock" (2); layer 1 of an ensemble snapshot |
| 12 | click reso 2 (was "click reso") | PolyComb_4osc_sonificator_2, Espills 4 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 11 (different content); variant of Espills 4 "Hitchcock" (23); layer 2 of an ensemble snapshot |
| 13 | click reso 3 (was "click reso") | PolyComb_4osc_sonificator_2, Espills 4 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 11 (different content); near of 2018 73 "jazzy-jeffy" (1); layer 3 of an ensemble snapshot |
| 14 | hitchcock2 | PolyComb_4osc_sonificator_2, Espills 5 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 3 "Hitchcock" (1); layer 1 of an ensemble snapshot |
| 15 | hitchcock2 2 (was "hitchcock2") | PolyComb_4osc_sonificator_2, Espills 5 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 14 (different content); variant of Espills 18 "whole_movie" (7); layer 2 of an ensemble snapshot |
| 16 | hitchcock2 3 (was "hitchcock2") | PolyComb_4osc_sonificator_2, Espills 5 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 14 (different content); near of Espills 8 "jazzchill" (3); layer 3 of an ensemble snapshot |
| 17 | whole_movie | PolyComb_4osc_sonificator_2, Espills 6 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 3 "Hitchcock" (3); layer 1 of an ensemble snapshot |
| 18 | whole_movie 2 (was "whole_movie") | PolyComb_4osc_sonificator_2, Espills 6 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 17 (different content); near of Espills 21 "periodic whole" (2); layer 2 of an ensemble snapshot |
| 19 | whole_movie 3 (was "whole_movie") | PolyComb_4osc_sonificator_2, Espills 6 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 17 (different content); variant of Espills 16 "hitchcock2" (8); layer 3 of an ensemble snapshot |
| 20 | periodic whole | PolyComb_4osc_sonificator_2, Espills 8 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | layer 1 of an ensemble snapshot |
| 21 | periodic whole 2 (was "periodic whole") | PolyComb_4osc_sonificator_2, Espills 8 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 20 (different content); near of Espills 18 "whole_movie" (2); layer 2 of an ensemble snapshot |
| 22 | periodic whole 3 (was "periodic whole") | PolyComb_4osc_sonificator_2, Espills 8 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 20 (different content); variant of Espills 23 "periodic jazz" (6); layer 3 of an ensemble snapshot |
| 23 | periodic jazz | PolyComb_4osc_sonificator_2, Espills 9 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | variant of Espills 22 "periodic whole" (6); layer 3 of an ensemble snapshot |
| 24 | alterna | PolyComb_4osc_sonificator_2, Espills 10 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of 2018 53 "INIT" (2); layer 1 of an ensemble snapshot |
| 25 | alterna 2 (was "alterna") | PolyComb_4osc_sonificator_2, Espills 10 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 24 (different content); variant of Espills 21 "periodic whole" (5); layer 2 of an ensemble snapshot |
| 26 | alterna 3 (was "alterna") | PolyComb_4osc_sonificator_2, Espills 10 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 24 (different content); variant of Espills 23 "periodic jazz" (16); layer 3 of an ensemble snapshot |
| 27 | eighties Espills (was "eighties") | PolyComb_4osc_sonificator_2, Espills 11 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Classic 17 (different content); near of Espills 30 "eighties2" (1); layer 1 of an ensemble snapshot |
| 28 | eighties 2 (was "eighties") | PolyComb_4osc_sonificator_2, Espills 11 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Classic 17 (different content); variant of Espills 31 "eighties2" (6); layer 2 of an ensemble snapshot |
| 29 | eighties 3 (was "eighties") | PolyComb_4osc_sonificator_2, Espills 11 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Classic 17 (different content); near of 2018 74 "jazzy-jeffy 1" (2); layer 3 of an ensemble snapshot |
| 30 | eighties2 | PolyComb_4osc_sonificator_2, Espills 12 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 27 "eighties" (1); layer 1 of an ensemble snapshot |
| 31 | eighties2 2 (was "eighties2") | PolyComb_4osc_sonificator_2, Espills 12 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 30 (different content); variant of Espills 28 "eighties" (6); layer 2 of an ensemble snapshot |
| 32 | eighties3 | PolyComb_4osc_sonificator_2, Espills 13 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | variant of Espills 51 "esmouen_amb_envelopes" (5); layer 2 of an ensemble snapshot |
| 33 | clicks | PolyComb_4osc_sonificator_2, Espills 15 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | variant of Espills 36 "CLICKS" (5); layer 1 of an ensemble snapshot |
| 34 | imperial pad | PolyComb_4osc_sonificator_2, 2018 95 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | variant of Espills 32 "eighties3" (12) |
| 35 | clicks 2 (was "clicks") | PolyComb_4osc_sonificator_2, 2018 95 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 33 (different content); variant of Espills 8 "jazzchill" (8) |
| 36 | CLICKS 3 (was "CLICKS") | PolyComb_4osc_sonificator_3, Espills 15 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 33 (different content); near of Espills 39 "SAMPLES" (1); layer 1 of an ensemble snapshot |
| 37 | CLICKS 4 (was "CLICKS") | PolyComb_4osc_sonificator_3, Espills 15 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 33 (different content); variant of Espills 122 "CLICKS" (4); layer 2 of an ensemble snapshot |
| 38 | CLICKS 5 (was "CLICKS") | PolyComb_4osc_sonificator_3, Espills 15 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 33 (different content); variant of Espills 123 "CLICKS" (4); layer 3 of an ensemble snapshot |
| 39 | SAMPLES | PolyComb_4osc_sonificator_3, Espills 16 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 36 "CLICKS" (1); layer 1 of an ensemble snapshot |
| 40 | SAMPLES 2 (was "SAMPLES") | PolyComb_4osc_sonificator_3, Espills 16 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 39 (different content); variant of Espills 37 "CLICKS" (8); layer 2 of an ensemble snapshot |
| 41 | SAMPLES 3 (was "SAMPLES") | PolyComb_4osc_sonificator_3, Espills 16 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 39 (different content); variant of Espills 38 "CLICKS" (6); layer 3 of an ensemble snapshot |
| 42 | CLICKS CUT MOD | PolyComb_4osc_sonificator_3, Espills 17 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 45 "CLICK NOISE SAW" (1); layer 1 of an ensemble snapshot |
| 43 | clicks blausverdsilda | PolyComb_4osc_sonificator_3, Espills 17 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Sonificator 47 "creublanca" (1); layer 2 of an ensemble snapshot |
| 44 | CLICKS CUT MOD 2 (was "CLICKS CUT MOD") | PolyComb_4osc_sonificator_3, Espills 17 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 42 (different content); near of Espills 89 "creublanca" (2); layer 3 of an ensemble snapshot |
| 45 | CLICK NOISE SAW | PolyComb_4osc_sonificator_3, Espills 18 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 42 "CLICKS CUT MOD" (1); layer 1 of an ensemble snapshot |
| 46 | CLICK NOISE SAW 2 (was "CLICK NOISE SAW") | PolyComb_4osc_sonificator_3, Espills 18 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 45 (different content); variant of Espills 43 "clicks blausverdsilda" (11); layer 2 of an ensemble snapshot |
| 47 | CLICK NOISE SAW 3 (was "CLICK NOISE SAW") | PolyComb_4osc_sonificator_3, Espills 18 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 45 (different content); variant of Espills 44 "CLICKS CUT MOD" (13); layer 3 of an ensemble snapshot |
| 48 | clicks blausverdsilda 2 (was "clicks blausverdsilda") | PolyComb_4osc_sonificator_3, Espills 19 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 43 (different content); near of Espills 42 "CLICKS CUT MOD" (1); layer 1 of an ensemble snapshot |
| 49 | clicks blausverdsilda 3 (was "clicks blausverdsilda") | PolyComb_4osc_sonificator_3, Espills 19 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 43 (different content); near of Espills 44 "CLICKS CUT MOD" (3); layer 3 of an ensemble snapshot |
| 50 | esmouen_amb_envelopes | PolyComb_4osc_sonificator_3, Espills 20 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | near of Espills 30 "eighties2" (1); layer 1 of an ensemble snapshot |
| 51 | esmouen_amb_envelopes 2 (was "esmouen_amb_envelopes") | PolyComb_4osc_sonificator_3, Espills 20 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 50 (different content); variant of Espills 32 "eighties3" (5); layer 2 of an ensemble snapshot |
| 52 | esmouen_amb_envelopes 3 (was "esmouen_amb_envelopes") | PolyComb_4osc_sonificator_3, Espills 20 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 50 (different content); near of 2018 74 "jazzy-jeffy 1" (2); layer 3 of an ensemble snapshot |
| 53 | esmouen_amb_envelopes_ballenes | PolyComb_4osc_sonificator_3, Espills 21 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | variant of Espills 56 "esmouen_amb_envelopes_ballenes 1" (6); layer 1 of an ensemble snapshot |
| 54 | esmouen_amb_envelopes_ballenes 2 (was "esmouen_amb_envelopes_ballenes") | PolyComb_4osc_sonificator_3, Espills 21 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 53 (different content); near of Espills 57 "esmouen_amb_envelopes_ballenes 1" (2); layer 2 of an ensemble snapshot |
| 55 | esmouen_amb_envelopes_ballenes 3 (was "esmouen_amb_envelopes_ballenes") | PolyComb_4osc_sonificator_3, Espills 21 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 53 (different content); near of Espills 58 "esmouen_amb_envelopes_ballenes 1" (2); layer 3 of an ensemble snapshot |
| 56 | esmouen_amb_envelopes_ballenes 1 | PolyComb_4osc_sonificator_3, Espills 22 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | variant of Espills 53 "esmouen_amb_envelopes_ballenes" (6); layer 1 of an ensemble snapshot |
| 57 | esmouen_amb_envelopes_ballenes 1 2 (was "esmouen_amb_envelopes_ballenes 1") | PolyComb_4osc_sonificator_3, Espills 22 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 56 (different content); near of Espills 54 "esmouen_amb_envelopes_ballenes" (2); layer 2 of an ensemble snapshot |
| 58 | esmouen_amb_envelopes_ballenes 1 3 (was "esmouen_amb_envelopes_ballenes 1") | PolyComb_4osc_sonificator_3, Espills 22 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 56 (different content); near of Espills 55 "esmouen_amb_envelopes_ballenes" (2); layer 3 of an ensemble snapshot |
| 59 | kandinsky | PolyComb_4osc_sonificator_3, Espills 23 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | variant of Espills 62 "kandinsky" (9); layer 1 of an ensemble snapshot |
| 60 | kandinsky 2 (was "kandinsky") | PolyComb_4osc_sonificator_3, Espills 23 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | name also used by Espills 59 (different content); near of Espills 65 "rellotge eloi" (3); layer 2 of an ensemble snapshot |
| 61 | rellotge eloi | PolyComb_4osc_sonificator_3, Espills 23 | PolyComb_4osc_sonificator_2 | high | new, needs sonificator | variant of Espills 63 "kandinsky" (4); layer 3 of an ensemble snapshot |
| 62 | kandinsky 3 (was "kandinsky") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 23 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 59 (different content); variant of Espills 59 "kandinsky" (9); layer 1 of an ensemble snapshot |
| 63 | kandinsky 4 (was "kandinsky") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 23 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 59 (different content); variant of Espills 61 "rellotge eloi" (4); layer 3 of an ensemble snapshot |
| 64 | rellotge eloi 2 (was "rellotge eloi") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 24 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 61 (different content); near of Espills 121 "trapsonar" (1); layer 1 of an ensemble snapshot |
| 65 | rellotge eloi 3 (was "rellotge eloi") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 24 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 61 (different content); near of Espills 60 "kandinsky" (3); layer 2 of an ensemble snapshot |
| 66 | rellotge eloi 1 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 25 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 125 "rellotge eloi 1" (4); layer 1 of an ensemble snapshot |
| 67 | rellotge eloi 1 2 (was "rellotge eloi 1") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 25 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 66 (different content); variant of Espills 97 "carrussel" (8); layer 2 of an ensemble snapshot |
| 68 | aletes | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 26 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 66 "rellotge eloi 1" (6); layer 1 of an ensemble snapshot |
| 69 | aletes 2 (was "aletes") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 26 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 68 (different content); variant of Espills 67 "rellotge eloi 1" (15); layer 2 of an ensemble snapshot |
| 70 | aletes 3 (was "aletes") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 26 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 68 (different content); variant of Espills 49 "clicks blausverdsilda" (21); layer 3 of an ensemble snapshot |
| 71 | harmonics Espills (was "harmonics") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 27 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Classic 8 (different content); variant of Sonificator 44 "boles_i_clicks" (22); layer 1 of an ensemble snapshot |
| 72 | harmonics 2 (was "harmonics") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 27 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Classic 8 (different content); variant of Sonificator 6 "ralla" (4); layer 2 of an ensemble snapshot |
| 73 | harmonics 3 (was "harmonics") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 27 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Classic 8 (different content); variant of Espills 76 "resoclicks" (4); layer 3 of an ensemble snapshot |
| 74 | resoclicks | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 28 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Espills 77 "resoclick_noise" (1); layer 1 of an ensemble snapshot |
| 75 | resoclicks 2 (was "resoclicks") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 28 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 74 (different content); variant of Espills 78 "resoclick_noise" (4); layer 2 of an ensemble snapshot |
| 76 | resoclicks 3 (was "resoclicks") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 28 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 74 (different content); variant of Espills 73 "harmonics" (4); layer 3 of an ensemble snapshot |
| 77 | resoclick_noise | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 29 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Espills 74 "resoclicks" (1); layer 1 of an ensemble snapshot |
| 78 | resoclick_noise 2 (was "resoclick_noise") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 29 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 77 (different content); variant of Espills 75 "resoclicks" (4); layer 2 of an ensemble snapshot |
| 79 | resoclick_noise 3 (was "resoclick_noise") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 29 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 77 (different content); variant of Espills 87 "arena" (13); layer 3 of an ensemble snapshot |
| 80 | pujabaixa | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 30 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Espills 90 "aletes" (1); layer 1 of an ensemble snapshot |
| 81 | pujabaixa 2 (was "pujabaixa") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 30 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 80 (different content); variant of Espills 83 "diamant" (7); layer 2 of an ensemble snapshot |
| 82 | pujabaixa 3 (was "pujabaixa") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 30 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 80 (different content); near of 2018 72 "analog_ride" (3); layer 3 of an ensemble snapshot |
| 83 | diamant | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 31 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 81 "pujabaixa" (7); layer 2 of an ensemble snapshot |
| 84 | diamant 2 (was "diamant") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 31 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 83 (different content); variant of Espills 41 "SAMPLES" (25); layer 3 of an ensemble snapshot |
| 85 | arena | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 32 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 99 "aranya" (6); layer 1 of an ensemble snapshot |
| 86 | arena 2 (was "arena") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 32 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 85 (different content); variant of Espills 100 "aranya" (11); layer 2 of an ensemble snapshot |
| 87 | arena 3 (was "arena") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 32 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 85 (different content); variant of Espills 79 "resoclick_noise" (13); layer 3 of an ensemble snapshot |
| 88 | creus | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 33 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 42 "CLICKS CUT MOD" (5); layer 1 of an ensemble snapshot |
| 89 | creublanca | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 33 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Espills 44 "CLICKS CUT MOD" (2); layer 3 of an ensemble snapshot |
| 90 | aletes 4 (was "aletes") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 34 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 68 (different content); near of Espills 80 "pujabaixa" (1); layer 1 of an ensemble snapshot |
| 91 | aletes 5 (was "aletes") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 34 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 68 (different content); variant of Espills 94 "radiowaves" (11); layer 2 of an ensemble snapshot |
| 92 | aletes 6 (was "aletes") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 34 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 68 (different content); variant of 2018 74 "jazzy-jeffy 1" (5); layer 3 of an ensemble snapshot |
| 93 | radiowaves | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 35 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Espills 90 "aletes" (3); layer 1 of an ensemble snapshot |
| 94 | radiowaves 2 (was "radiowaves") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 35 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 93 (different content); variant of Espills 91 "aletes" (11); layer 2 of an ensemble snapshot |
| 95 | radiowaves 3 (was "radiowaves") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 35 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 93 (different content); near of 2018 74 "jazzy-jeffy 1" (3); layer 3 of an ensemble snapshot |
| 96 | carrussel | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 36 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 71 "harmonics" (24); layer 1 of an ensemble snapshot |
| 97 | carrussel 2 (was "carrussel") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 36 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 96 (different content); variant of Espills 67 "rellotge eloi 1" (8); layer 2 of an ensemble snapshot |
| 98 | carrussel 3 (was "carrussel") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 36 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 96 (different content); variant of Sonificator 25 "cruzadico" (21); layer 3 of an ensemble snapshot |
| 99 | aranya | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 37 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 32 "fade" (4); layer 1 of an ensemble snapshot |
| 100 | aranya 2 (was "aranya") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 37 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 99 (different content); variant of Espills 105 "vidres" (4); layer 2 of an ensemble snapshot |
| 101 | aranya 3 (was "aranya") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 37 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 99 (different content); variant of Espills 106 "vidres" (4); layer 3 of an ensemble snapshot |
| 102 | ballarines | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 38 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 110 "freaggae" (4); layer 1 of an ensemble snapshot |
| 103 | freaggae | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 38 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Sonificator 1 "ballarines" (2); layer 2 of an ensemble snapshot |
| 104 | vidres | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 39 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 32 "fade" (19); layer 1 of an ensemble snapshot |
| 105 | vidres 2 (was "vidres") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 39 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 104 (different content); variant of Espills 100 "aranya" (4); layer 2 of an ensemble snapshot |
| 106 | vidres 3 (was "vidres") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 39 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 104 (different content); variant of Espills 101 "aranya" (4); layer 3 of an ensemble snapshot |
| 107 | electrics | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 40 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 102 "ballarines" (17); layer 1 of an ensemble snapshot |
| 108 | electrics 2 (was "electrics") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 40 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 107 (different content); layer 2 of an ensemble snapshot |
| 109 | electrics 3 (was "electrics") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 40 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 107 (different content); variant of Espills 92 "aletes" (23); layer 3 of an ensemble snapshot |
| 110 | freaggae 2 (was "freaggae") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 41 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 103 (different content); variant of Espills 102 "ballarines" (4); layer 1 of an ensemble snapshot |
| 111 | freaggae 3 (was "freaggae") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 41 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 103 (different content); layer 3 of an ensemble snapshot |
| 112 | rotagen | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 42 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 54 "pujabaixa2" (24); layer 1 of an ensemble snapshot |
| 113 | rotagen 2 (was "rotagen") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 42 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 112 (different content); layer 2 of an ensemble snapshot |
| 114 | rotagen 3 (was "rotagen") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 42 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 112 (different content); layer 3 of an ensemble snapshot |
| 115 | 2triangles | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 43 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | layer 1 of an ensemble snapshot |
| 116 | 2triangles 2 (was "2triangles") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 43 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 115 (different content); variant of Espills 54 "esmouen_amb_envelopes_ballenes" (10); layer 2 of an ensemble snapshot |
| 117 | 2triangles 3 (was "2triangles") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 43 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 115 (different content); variant of Espills 55 "esmouen_amb_envelopes_ballenes" (17); layer 3 of an ensemble snapshot |
| 118 | diamonds | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 44 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | layer 1 of an ensemble snapshot |
| 119 | diamonds 2 (was "diamonds") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 44 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 118 (different content); variant of Sonificator 51 "diamonds" (11); layer 2 of an ensemble snapshot |
| 120 | diamonds 3 (was "diamonds") | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 44 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 118 (different content); variant of Espills 73 "harmonics" (6); layer 3 of an ensemble snapshot |
| 121 | trapsonar | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), 2018 95 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Espills 64 "rellotge eloi" (1) |
| 122 | CLICKS 6 (was "CLICKS") | ESPILLS_reaktor_bank.ssf, Espills 15 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 33 (different content); variant of Espills 37 "CLICKS" (4); layer 2 of an ensemble snapshot |
| 123 | CLICKS 7 (was "CLICKS") | ESPILLS_reaktor_bank.ssf, Espills 15 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 33 (different content); variant of Espills 38 "CLICKS" (4); layer 3 of an ensemble snapshot |
| 124 | CLICKS CUT MOD 3 (was "CLICKS CUT MOD") | ESPILLS_reaktor_bank.ssf, Espills 17 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 42 (different content); variant of Espills 43 "clicks blausverdsilda" (11); layer 2 of an ensemble snapshot |
| 125 | rellotge eloi 1 3 (was "rellotge eloi 1") | ESPILLS_reaktor_bank.ssf, Espills 25 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 66 (different content); variant of Espills 66 "rellotge eloi 1" (4); layer 1 of an ensemble snapshot |
| 126 | rellotge eloi 1 4 (was "rellotge eloi 1") | ESPILLS_reaktor_bank.ssf, Espills 25 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 66 (different content); variant of Espills 61 "rellotge eloi" (4); layer 3 of an ensemble snapshot |
| 127 | creus 2 (was "creus") | ESPILLS_reaktor_bank.ssf, Espills 33 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 88 (different content); variant of Sonificator 46 "creublanca" (4); layer 1 of an ensemble snapshot |
| 128 | ballarines 2 (was "ballarines") | ESPILLS_reaktor_bank.ssf, Espills 38 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 102 (different content); variant of Espills 102 "ballarines" (24); layer 1 of an ensemble snapshot |

### Sonificator (56)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | ballarines Sonificator (was "ballarines") | ESPILLS_reaktor_bank.ssf, Espills 38 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 102 (different content); near of Espills 103 "freaggae" (2); layer 2 of an ensemble snapshot |
| 2 | multiplano | ESPILLS_reaktor_bank.ssf, Espills 45 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | layer 1 of an ensemble snapshot |
| 3 | multiplano 2 (was "multiplano") | ESPILLS_reaktor_bank.ssf, Espills 45 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 2 (different content); variant of Espills 69 "aletes" (20); layer 2 of an ensemble snapshot |
| 4 | multiplano 3 (was "multiplano") | ESPILLS_reaktor_bank.ssf, Espills 45 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 2 (different content); layer 3 of an ensemble snapshot |
| 5 | ralla | ESPILLS_reaktor_bank.ssf, Espills 46 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 21 "pendols" (9); layer 1 of an ensemble snapshot |
| 6 | ralla 2 (was "ralla") | ESPILLS_reaktor_bank.ssf, Espills 46 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 5 (different content); variant of Espills 72 "harmonics" (4); layer 2 of an ensemble snapshot |
| 7 | noiseclicks | ESPILLS_reaktor_bank.ssf, Espills 47 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 42 "CLICKS CUT MOD" (4); layer 1 of an ensemble snapshot |
| 8 | noiseclicks 2 (was "noiseclicks") | ESPILLS_reaktor_bank.ssf, Espills 47 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 7 (different content); variant of Espills 43 "clicks blausverdsilda" (12); layer 2 of an ensemble snapshot |
| 9 | noiseclicks 3 (was "noiseclicks") | ESPILLS_reaktor_bank.ssf, Espills 47 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 7 (different content); variant of Espills 44 "CLICKS CUT MOD" (10); layer 3 of an ensemble snapshot |
| 10 | trivib | ESPILLS_reaktor_bank.ssf, Espills 48 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 5 "ralla" (15); layer 1 of an ensemble snapshot |
| 11 | trivib 2 (was "trivib") | ESPILLS_reaktor_bank.ssf, Espills 48 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 10 (different content); variant of Sonificator 14 "piramide" (21); layer 2 of an ensemble snapshot |
| 12 | trivib 3 (was "trivib") | ESPILLS_reaktor_bank.ssf, Espills 48 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 10 (different content); layer 3 of an ensemble snapshot |
| 13 | piramide | ESPILLS_reaktor_bank.ssf, Espills 49 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 15 "piramide 1" (13); layer 1 of an ensemble snapshot |
| 14 | piramide 2 (was "piramide") | ESPILLS_reaktor_bank.ssf, Espills 49 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 13 (different content); near of Sonificator 16 "piramide 1" (3); layer 2 of an ensemble snapshot |
| 15 | piramide 1 | ESPILLS_reaktor_bank.ssf, Espills 50 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 13 "piramide" (13); layer 1 of an ensemble snapshot |
| 16 | piramide 1 2 (was "piramide 1") | ESPILLS_reaktor_bank.ssf, Espills 50 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 15 (different content); near of Sonificator 14 "piramide" (3); layer 2 of an ensemble snapshot |
| 17 | piramide 1 3 (was "piramide 1") | ESPILLS_reaktor_bank.ssf, Espills 50 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 15 (different content); variant of Espills 73 "harmonics" (13); layer 3 of an ensemble snapshot |
| 18 | quadrats | ESPILLS_reaktor_bank.ssf, Espills 51 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 29 "sinus" (20); layer 1 of an ensemble snapshot |
| 19 | quadrats 2 (was "quadrats") | ESPILLS_reaktor_bank.ssf, Espills 51 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 18 (different content); variant of Sonificator 52 "quadrats" (8); layer 2 of an ensemble snapshot |
| 20 | quadrats 3 (was "quadrats") | ESPILLS_reaktor_bank.ssf, Espills 51 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 18 (different content); variant of 2018 75 "mass" (6); layer 3 of an ensemble snapshot |
| 21 | pendols | ESPILLS_reaktor_bank.ssf, Espills 52 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 38 "pendols2" (6); layer 1 of an ensemble snapshot |
| 22 | pendols 2 (was "pendols") | ESPILLS_reaktor_bank.ssf, Espills 52 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 21 (different content); variant of Sonificator 39 "pendols2" (7); layer 2 of an ensemble snapshot |
| 23 | cruzadico | ESPILLS_reaktor_bank.ssf, Espills 53 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 29 "sinus" (21); layer 1 of an ensemble snapshot |
| 24 | cruzadico 2 (was "cruzadico") | ESPILLS_reaktor_bank.ssf, Espills 53 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 23 (different content); near of Sonificator 30 "sinus" (1); layer 2 of an ensemble snapshot |
| 25 | cruzadico 3 (was "cruzadico") | ESPILLS_reaktor_bank.ssf, Espills 53 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 23 (different content); variant of Sonificator 28 "cruzadico 1" (12); layer 3 of an ensemble snapshot |
| 26 | cruzadico 1 | ESPILLS_reaktor_bank.ssf, Espills 54 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 31 "biserpiente" (20); layer 1 of an ensemble snapshot |
| 27 | cruzadico 1 2 (was "cruzadico 1") | ESPILLS_reaktor_bank.ssf, Espills 54 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 26 (different content); variant of Sonificator 30 "sinus" (12); layer 2 of an ensemble snapshot |
| 28 | cruzadico 1 3 (was "cruzadico 1") | ESPILLS_reaktor_bank.ssf, Espills 54 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 26 (different content); near of 2018 75 "mass" (2); layer 3 of an ensemble snapshot |
| 29 | sinus | ESPILLS_reaktor_bank.ssf, Espills 55 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 31 "biserpiente" (12); layer 1 of an ensemble snapshot |
| 30 | sinus 2 (was "sinus") | ESPILLS_reaktor_bank.ssf, Espills 55 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 29 (different content); near of Sonificator 24 "cruzadico" (1); layer 2 of an ensemble snapshot |
| 31 | biserpiente | ESPILLS_reaktor_bank.ssf, Espills 56 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 29 "sinus" (12); layer 1 of an ensemble snapshot |
| 32 | fade | ESPILLS_reaktor_bank.ssf, Espills 57 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 99 "aranya" (4); layer 1 of an ensemble snapshot |
| 33 | fade 2 (was "fade") | ESPILLS_reaktor_bank.ssf, Espills 57 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 32 (different content); variant of Espills 100 "aranya" (14); layer 2 of an ensemble snapshot |
| 34 | fade 3 (was "fade") | ESPILLS_reaktor_bank.ssf, Espills 57 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 32 (different content); variant of Espills 101 "aranya" (23); layer 3 of an ensemble snapshot |
| 35 | pendols complex | ESPILLS_reaktor_bank.ssf, Espills 58 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Sonificator 40 "pendols complex 1" (1); layer 1 of an ensemble snapshot |
| 36 | pendols complex 2 (was "pendols complex") | ESPILLS_reaktor_bank.ssf, Espills 58 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 35 (different content); near of Sonificator 41 "pendols complex 1" (1); layer 2 of an ensemble snapshot |
| 37 | pendols complex 3 (was "pendols complex") | ESPILLS_reaktor_bank.ssf, Espills 58 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 35 (different content); variant of Sonificator 42 "pendols complex 1" (6); layer 3 of an ensemble snapshot |
| 38 | pendols2 | ESPILLS_reaktor_bank.ssf, Espills 59 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 21 "pendols" (6); layer 1 of an ensemble snapshot |
| 39 | pendols2 2 (was "pendols2") | ESPILLS_reaktor_bank.ssf, Espills 59 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 38 (different content); variant of Sonificator 22 "pendols" (7); layer 2 of an ensemble snapshot |
| 40 | pendols complex 1 | ESPILLS_reaktor_bank.ssf, Espills 61 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | near of Sonificator 35 "pendols complex" (1); layer 1 of an ensemble snapshot |
| 41 | pendols complex 1 2 (was "pendols complex 1") | ESPILLS_reaktor_bank.ssf, Espills 61 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 40 (different content); near of Sonificator 36 "pendols complex" (1); layer 2 of an ensemble snapshot |
| 42 | pendols complex 1 3 (was "pendols complex 1") | ESPILLS_reaktor_bank.ssf, Espills 61 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 40 (different content); variant of Sonificator 37 "pendols complex" (6); layer 3 of an ensemble snapshot |
| 43 | cruzadico2 | ESPILLS_reaktor_bank.ssf, Espills 62 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Sonificator 25 "cruzadico" (17); layer 3 of an ensemble snapshot |
| 44 | boles_i_clicks | ESPILLS_reaktor_bank.ssf, Espills 63 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | variant of Espills 74 "resoclicks" (5); layer 1 of an ensemble snapshot |
| 45 | boles_i_clicks 2 (was "boles_i_clicks") | ESPILLS_reaktor_bank.ssf, Espills 63 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Sonificator 44 (different content); variant of Sonificator 39 "pendols2" (13); layer 2 of an ensemble snapshot |
| 46 | creublanca Sonificator (was "creublanca") | ESPILLS_reaktor_bank.ssf, Espills 64 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 89 (different content); variant of Espills 127 "creus" (4); layer 1 of an ensemble snapshot |
| 47 | creublanca 2 (was "creublanca") | ESPILLS_reaktor_bank.ssf, Espills 64 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27) | high | new, needs sonificator | name also used by Espills 89 (different content); near of Espills 43 "clicks blausverdsilda" (1); layer 2 of an ensemble snapshot |
| 48 | creus Sonificator (was "creus") | PolyComb_4osc_sonificator_4_minimal, Espills 33 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | name also used by Espills 88 (different content); variant of Espills 42 "CLICKS CUT MOD" (19); layer 1 of an ensemble snapshot |
| 49 | creus 2 (was "creus") | PolyComb_4osc_sonificator_4_minimal, Espills 33 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | name also used by Espills 88 (different content); near of Espills 43 "clicks blausverdsilda" (1); layer 2 of an ensemble snapshot |
| 50 | creus 3 (was "creus") | PolyComb_4osc_sonificator_4_minimal, Espills 33 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | name also used by Espills 88 (different content); variant of Espills 35 "clicks" (11); layer 3 of an ensemble snapshot |
| 51 | diamonds Sonificator (was "diamonds") | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 44 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | name also used by Espills 118 (different content); variant of Espills 119 "diamonds" (11); layer 2 of an ensemble snapshot |
| 52 | quadrats 4 (was "quadrats") | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 51 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | name also used by Sonificator 18 (different content); variant of Sonificator 19 "quadrats" (8); layer 2 of an ensemble snapshot |
| 53 | pendols complex 1 4 (was "pendols complex 1") | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 61 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | name also used by Sonificator 40 (different content); layer 3 of an ensemble snapshot |
| 54 | pujabaixa2 | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 65 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | near of Espills 90 "aletes" (3); layer 1 of an ensemble snapshot |
| 55 | pujabaixa2 2 (was "pujabaixa2") | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 65 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | name also used by Sonificator 54 (different content); variant of Espills 81 "pujabaixa" (9); layer 2 of an ensemble snapshot |
| 56 | pujabaixa2 3 (was "pujabaixa2") | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 65 | PolyComb_4osc_sonificator_4_minimal | high | new, needs sonificator | name also used by Sonificator 54 (different content); near of 2018 72 "analog_ride" (3); layer 3 of an ensemble snapshot |

### 2019 (107)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | HIGH CHORD | desfases, BEAMS 2 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 2 | PROMO | desfases, BEAMS 3 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 3 "NOISE" (3) |
| 3 | NOISE | desfases, BEAMS 4 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 2 "PROMO" (3) |
| 4 | YAS 2019 (was "YAS") | desfases, BEAMS 6 | between sonificator and desfases (version not on disk) | low | new, needs desfases | name also used by Classic 26 (different content) |
| 5 | SAWPAD | desfases, BEAMS 7 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 12 "simple" (4) |
| 6 | STEPSEQ | desfases, BEAMS 8 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 7 | TRANSFORMERS | desfases, BEAMS 9 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 5 "SAWPAD" (5) |
| 8 | barridosnoise | desfases, BEAMS 10 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 9 | empujon | desfases, BEAMS 11 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 5 "SAWPAD" (6) |
| 10 | equisdepan | desfases, BEAMS 12 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 11 | portesobren | desfases, BEAMS 13 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 12 | simple 2019 (was "simple") | desfases, BEAMS 14 | between sonificator and desfases (version not on disk) | low | new, needs desfases | name also used by 2018 28 (different content); variant of 2019 5 "SAWPAD" (4) |
| 13 | noiserandom | desfases, BEAMS 15 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 2 "PROMO" (3) |
| 14 | amunt | desfases, BEAMS 16 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 13 "noiserandom" (5) |
| 15 | ermos | desfases, BEAMS 17 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 16 | manta | desfases, BEAMS 18 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 17 | searchlights | desfases, BEAMS 19 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 18 | portesobren 2 (was "portesobren") | desfases, BEAMS 20 | between sonificator and desfases (version not on disk) | low | new, needs desfases | name also used by 2019 11 (different content) |
| 19 | algae | desfases, BEAMS 21 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 20 | equisdepan 2 (was "equisdepan") | desfases, BEAMS 22 | between sonificator and desfases (version not on disk) | low | new, needs desfases | name also used by 2019 10 (different content) |
| 21 | onadadepow | desfases, BEAMS 23 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 7 "TRANSFORMERS" (6) |
| 22 | onadadepow 1 | desfases, BEAMS 24 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 21 "onadadepow" (8) |
| 23 | crossing | desfases, BEAMS 25 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 24 | followpointsostre | desfases, BEAMS 26 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 25 | TRANSFORMERS 1 | desfases, BEAMS 27 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 26 | multifollow | desfases, BEAMS 28 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 27 | angles | desfases, BEAMS 29 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 28 | empujon 2 (was "empujon") | desfases, BEAMS 30 | between sonificator and desfases (version not on disk) | low | new, needs desfases | name also used by 2019 9 (different content) |
| 29 | mass 2019 (was "mass") | desfases, BEAMS 31 | between sonificator and desfases (version not on disk) | low | new, needs desfases | name also used by 2018 75 (different content); variant of 2019 38 "subsin" (5) |
| 30 | clicks 2019 (was "clicks") | desfases, BEAMS 32 | between sonificator and desfases (version not on disk) | low | new, needs desfases | name also used by Espills 33 (different content); variant of 2019 13 "noiserandom" (6) |
| 31 | randomsaple | desfases, BEAMS 33 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 32 | barridoahrpa | desfases, BEAMS 34 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 34 "submanta" (1) |
| 33 | barridoahrpa 1 | desfases, BEAMS 35 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 34 "submanta" (1) |
| 34 | submanta | desfases, BEAMS 36 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 32 "barridoahrpa" (1) |
| 35 | pum | desfases, BEAMS 37 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 37 "hat" (3) |
| 36 | portesobrencolumn | desfases, BEAMS 38 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 49 "portesfrigo" (3) |
| 37 | hat | desfases, BEAMS 39 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 35 "pum" (3) |
| 38 | subsin | desfases, BEAMS 40 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 29 "mass" (5) |
| 39 | subsintransformers | desfases, BEAMS 41 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 34 "submanta" (2) |
| 40 | claf | desfases, BEAMS 42 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 37 "hat" (6) |
| 41 | subempujon | desfases, BEAMS 43 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 39 "subsintransformers" (5) |
| 42 | stereorun | desfases, BEAMS 44 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 29 "mass" (6) |
| 43 | stereoruncolumnes | desfases, BEAMS 45 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 34 "submanta" (2) |
| 44 | debugtest | desfases, BEAMS 46 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 45 | avallamunt | desfases, BEAMS 47 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 46 | crosstilts | desfases, BEAMS 48 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 36 "portesobrencolumn" (6) |
| 47 | serp | desfases, BEAMS 49 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 34 "submanta" (4) |
| 48 | mass 2 (was "mass") | desfases, BEAMS 50 | between sonificator and desfases (version not on disk) | low | new, needs desfases | name also used by 2018 75 (different content) |
| 49 | portesfrigo | desfases, BEAMS 51 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 36 "portesobrencolumn" (3) |
| 50 | iiiiiii | desfases, BEAMS 52 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 52 "pink" (3) |
| 51 | subcrosstilts | desfases, BEAMS 53 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 53 "null" (1) |
| 52 | pink | desfases, BEAMS 54 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 50 "iiiiiii" (3) |
| 53 | null | desfases, BEAMS 55 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 51 "subcrosstilts" (1) |
| 54 | portesfrigo2 | desfases, BEAMS 56 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 55 | snap | desfases, BEAMS 57 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 50 "iiiiiii" (6) |
| 56 | simple2 | desfases, BEAMS 58 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 57 | simplechina | desfases, BEAMS 59 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 34 "submanta" (2) |
| 58 | cerclefollow | desfases, BEAMS 60 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 59 | subfollow | desfases, BEAMS 61 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 65 "harmoblocs" (3) |
| 60 | mass-pan | desfases, BEAMS 62 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 61 | pitit | desfases, BEAMS 63 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 34 "submanta" (4) |
| 62 | blanc | desfases, BEAMS 64 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 32 "barridoahrpa" (2) |
| 63 | bombacos | desfases, BEAMS 65 | between sonificator and desfases (version not on disk) | low | new, needs desfases | variant of 2019 30 "clicks" (8) |
| 64 | blocs | desfases, BEAMS 66 | between sonificator and desfases (version not on disk) | low | new, needs desfases |  |
| 65 | harmoblocs | desfases, BEAMS 67 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 59 "subfollow" (3) |
| 66 | wholetonetest | desfases, BEAMS 68 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 67 "wnoisetest" (1) |
| 67 | wnoisetest | desfases, BEAMS 69 | between sonificator and desfases (version not on disk) | low | new, needs desfases | near of 2019 66 "wholetonetest" (1) |
| 68 | aranya 2019 (was "aranya") | desfases, Manresa 1 | desfases | high | new, needs desfases | name also used by Espills 99 (different content) |
| 69 | aranya 2 (was "aranya") | desfases, Manresa 2 | desfases | high | new, needs desfases | name also used by Espills 99 (different content); variant of Artilleria 22 "MinChords" (4) |
| 70 | mass 3 (was "mass") | desfases, Manresa 3 | desfases | high | new, needs desfases | name also used by 2018 75 (different content); variant of 2019 81 "saw_mass" (8) |
| 71 | whole_magma | desfases, Manresa 4 | desfases | high | new, needs desfases | variant of Artilleria 1 "whole-pad" (16) |
| 72 | whole_magma 1 | desfases, Manresa 5 | desfases | high | new, needs desfases |  |
| 73 | whole_magma 2 | desfases, Manresa 6 | desfases | high | new, needs desfases |  |
| 74 | sparks | desfases, Manresa 7 | desfases | high | new, needs desfases | variant of 2019 75 "wetcrackle" (4) |
| 75 | wetcrackle | desfases, Manresa 8 | desfases | high | new, needs desfases | variant of 2019 74 "sparks" (4) |
| 76 | wetcrackle 1 | desfases, Manresa 9 | desfases | high | new, needs desfases | near of Artilleria 25 "wetcrackle 2" (3) |
| 77 | whole magma 3 | desfases, Manresa 10 | desfases | high | new, needs desfases | variant of 2019 78 "whole magma 4" (4) |
| 78 | whole magma 4 | desfases, Manresa 11 | desfases | high | new, needs desfases | variant of 2019 77 "whole magma 3" (4) |
| 79 | terremoto | desfases, Manresa 12 | desfases | high | new, needs desfases |  |
| 80 | terremoto 1 | desfases, Manresa 13 | desfases | high | new, needs desfases |  |
| 81 | saw_mass | desfases, Manresa 14 | desfases | high | new, needs desfases | variant of 2019 82 "sin_mass" (4) |
| 82 | sin_mass | desfases, Manresa 15 | desfases | high | new, needs desfases | variant of 2019 81 "saw_mass" (4) |
| 83 | aquare_mass | desfases, Manresa 16 | desfases | high | new, needs desfases | variant of 2019 82 "sin_mass" (10) |
| 84 | mass2 | desfases, Manresa 17 | desfases | high | new, needs desfases |  |
| 85 | CHROMATIC | desfases, Manresa 19 | desfases | high | new, needs desfases |  |
| 86 | desfases | desfases, Manresa 20 | desfases | high | new, needs desfases | near of 2019 87 "moirees" (2) |
| 87 | moirees | desfases, Manresa 21 | desfases | high | new, needs desfases | near of 2019 86 "desfases" (2) |
| 88 | moirees2 | desfases, Manresa 22 | desfases | high | new, needs desfases | near of 2019 86 "desfases" (2) |
| 89 | moirees3 | desfases, Manresa 23 | desfases | high | new, needs desfases |  |
| 90 | moiree4 | desfases, Manresa 24 | desfases | high | new, needs desfases | near of 2019 91 "moiree6" (1) |
| 91 | moiree6 | desfases, Manresa 26 | desfases | high | new, needs desfases | near of 2019 90 "moiree4" (1) |
| 92 | moiree7 | desfases, Manresa 27 | desfases | high | new, needs desfases | near of 2019 90 "moiree4" (1) |
| 93 | moiree8 | desfases, Manresa 28 | desfases | high | new, needs desfases | near of 2019 91 "moiree6" (2) |
| 94 | MOIRE1 | polycomb32_16, CYCLO 1 | polycomb32_16 | high | new, needs desfases |  |
| 95 | PARTICLES | polycomb32_16_smoothCut, CYCLO 2 | polycomb32_16 | high | new, needs desfases | near of 2019 96 "PARTICLES 1" (2) |
| 96 | PARTICLES 1 | polycomb32_16_smoothCut, CYCLO 3 | polycomb32_16 | high | new, needs desfases | near of 2019 95 "PARTICLES" (2) |
| 97 | PARTICLES 2 | polycomb32_16_smoothCut, CYCLO 4 | polycomb32_16 | high | new, needs desfases | near of 2019 95 "PARTICLES" (2) |
| 98 | PARTICLES 3 | polycomb32_16_smoothCut, CYCLO 5 | polycomb32_16 | high | new, needs desfases | variant of 2019 99 "PARTICLES 4" (17) |
| 99 | PARTICLES 4 | polycomb32_16_smoothCut, CYCLO 6 | polycomb32_16 | high | new, needs desfases | near of 2019 100 "PARTICLES 5" (1) |
| 100 | PARTICLES 5 | polycomb32_16_smoothCut, CYCLO 7 | polycomb32_16 | high | new, needs desfases | near of 2019 99 "PARTICLES 4" (1) |
| 101 | UnaSetmana | polycomb32_16_smoothCut, CYCLO 8 | polycomb32_16 | high | new, needs desfases | near of 2019 102 "DosMesos" (1) |
| 102 | DosMesos | polycomb32_16_smoothCut, CYCLO 9 | polycomb32_16 | high | new, needs desfases | near of 2019 101 "UnaSetmana" (1) |
| 103 | DosMesosMes | polycomb32_16_smoothCut, CYCLO 10 | polycomb32_16 | high | new, needs desfases | near of 2019 101 "UnaSetmana" (1) |
| 104 | DosSetmanes | polycomb32_16_smoothCut, CYCLO 11 | polycomb32_16 | high | new, needs desfases | near of 2019 101 "UnaSetmana" (1) |
| 105 | DosBeats | polycomb32_16_smoothCut, CYCLO 12 | polycomb32_16 | high | new, needs desfases | near of 2019 101 "UnaSetmana" (1) |
| 106 | Tranceo | polycomb32_16_smoothCut, CYCLO 13 | polycomb32_16 | high | new, needs desfases | near of 2019 103 "DosMesosMes" (1) |
| 107 | Tranceo 1 | polycomb32_16_smoothCut, CYCLO 14 | polycomb32_16 | high | new, needs desfases | variant of 2019 103 "DosMesosMes" (6) |

### Artilleria (122)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | whole-pad | polycomb_reese, Artilleria 1 | polycomb_reese | high | new, needs cyclo | variant of 2019 71 "whole_magma" (16) |
| 2 | equalLR | polycomb_reese, Artilleria 2 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 3 "barrido_noise" (6) |
| 3 | barrido_noise | polycomb_reese, Artilleria 3 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 2 "equalLR" (6) |
| 4 | barrido_mass | polycomb_reese, Artilleria 4 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 5 "barrido_kraken" (6) |
| 5 | barrido_kraken | polycomb_reese, Artilleria 5 | polycomb_reese | high | new, needs cyclo | near of Artilleria 6 "barrido_tonal" (1) |
| 6 | barrido_tonal | polycomb_reese, Artilleria 6 | polycomb_reese | high | new, needs cyclo | near of Artilleria 5 "barrido_kraken" (1) |
| 7 | boszin | polycomb_reese, Artilleria 7 | polycomb_reese | high | new, needs cyclo |  |
| 8 | bodzinpad | polycomb_reese, Artilleria 8 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 9 "dirtyEpics" (4) |
| 9 | dirtyEpics | polycomb_reese, Artilleria 9 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 8 "bodzinpad" (4) |
| 10 | clicks Artilleria (was "clicks") | polycomb_reese, Artilleria 10 | polycomb_reese | high | new, needs cyclo | name also used by Espills 33 (different content) |
| 11 | dirtyEpics 1 | polycomb_reese, Artilleria 11 | polycomb_reese | high | new, needs cyclo |  |
| 12 | Additive | polycomb_reese, Artilleria 12 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 15 "SineCluster" (6) |
| 13 | mass Artilleria (was "mass") | polycomb_reese, Artilleria 13 | polycomb_reese | high | new, needs cyclo | name also used by 2018 75 (different content) |
| 14 | bodzinpad 1 | polycomb_reese, Artilleria 14 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 31 "PleasantMajMin" (5) |
| 15 | SineCluster Artilleria (was "SineCluster") | polycomb_reese, Artilleria 15 | polycomb_reese | high | new, needs cyclo | name also used by 2018 55 (different content); variant of Artilleria 12 "Additive" (6) |
| 16 | Bell | polycomb_reese, Artilleria 16 | polycomb_reese | high | new, needs cyclo | near of Artilleria 17 "Bell 1" (1) |
| 17 | Bell 1 | polycomb_reese, Artilleria 17 | polycomb_reese | high | new, needs cyclo | near of Artilleria 16 "Bell" (1) |
| 18 | Bell 2 | polycomb_reese, Artilleria 18 | polycomb_reese | high | new, needs cyclo | near of Artilleria 16 "Bell" (1) |
| 19 | Bell 3 | polycomb_reese, Artilleria 19 | polycomb_reese | high | new, needs cyclo |  |
| 20 | grobian | polycomb_reese, Artilleria 20 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 5 "barrido_kraken" (6) |
| 21 | sparks 1 | polycomb_reese, Artilleria 23 | polycomb_reese | high | new, needs cyclo |  |
| 22 | MinChords | polycomb_reese, Artilleria 24 | polycomb_reese | high | new, needs cyclo | variant of 2019 69 "aranya" (4) |
| 23 | MinChords 1 | polycomb_reese, Artilleria 25 | polycomb_reese | high | new, needs cyclo | near of Artilleria 33 "PleasantWaves" (2) |
| 24 | MajArp | polycomb_reese, Artilleria 27 | polycomb_reese | high | new, needs cyclo |  |
| 25 | wetcrackle 2 | polycomb_reese, Artilleria 28 | polycomb_reese | high | new, needs cyclo | near of 2019 76 "wetcrackle 1" (3) |
| 26 | spectralist | polycomb_reese, Artilleria 29 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 27 "spectralist 1" (6) |
| 27 | spectralist 1 | polycomb_reese, Artilleria 30 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 26 "spectralist" (6) |
| 28 | PleasantFive | polycomb_reese, Artilleria 32 | polycomb_reese | high | new, needs cyclo | near of Artilleria 29 "PleasantFive 1" (3) |
| 29 | PleasantFive 1 | polycomb_reese, Artilleria 33 | polycomb_reese | high | new, needs cyclo | near of Artilleria 28 "PleasantFive" (3) |
| 30 | PleasantFive 2 | polycomb_reese, Artilleria 34 | polycomb_reese | high | new, needs cyclo |  |
| 31 | PleasantMajMin | polycomb_reese, Artilleria 35 | polycomb_reese | high | new, needs cyclo | near of Artilleria 32 "PleasantMajMin_Clean" (2) |
| 32 | PleasantMajMin_Clean | polycomb_reese, Artilleria 36 | polycomb_reese | high | new, needs cyclo | near of Artilleria 31 "PleasantMajMin" (2) |
| 33 | PleasantWaves | polycomb_reese, Artilleria 37 | polycomb_reese | high | new, needs cyclo | near of Artilleria 23 "MinChords 1" (2) |
| 34 | AtonalWaves | polycomb_reese, Artilleria 38 | polycomb_reese | high | new, needs cyclo |  |
| 35 | AtonalSines | polycomb_reese, Artilleria 39 | polycomb_reese | high | new, needs cyclo | near of Artilleria 37 "alien" (3) |
| 36 | PleasantMajMin_Clean 1 | polycomb_reese, Artilleria 40 | polycomb_reese | high | new, needs cyclo | near of Artilleria 31 "PleasantMajMin" (3) |
| 37 | alien | polycomb_reese, Artilleria 41 | polycomb_reese | high | new, needs cyclo | near of Artilleria 35 "AtonalSines" (3) |
| 38 | SpectralBell | polycomb_reese, Artilleria 42 | polycomb_reese | high | new, needs cyclo |  |
| 39 | SpectralBell2 | polycomb_reese, Artilleria 43 | polycomb_reese | high | new, needs cyclo |  |
| 40 | Thalassa Artilleria (was "Thalassa") | polycomb_reese, Artilleria 44 | polycomb_reese | high | new, needs cyclo | name also used by Selected 113 (different content); near of Artilleria 41 "Thalassa 1" (1) |
| 41 | Thalassa 1 | polycomb_reese, Artilleria 45 | polycomb_reese | high | new, needs cyclo | near of Artilleria 40 "Thalassa" (1) |
| 42 | alien 1 | polycomb_reese, Artilleria 46 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 37 "alien" (4) |
| 43 | Manresa2 | polycomb_reese, Artilleria 47 | polycomb_reese | high | new, needs cyclo | variant of 2019 82 "sin_mass" (16) |
| 44 | Stevie | polycomb_reese, Artilleria 48 | polycomb_reese | high | new, needs cyclo | near of Artilleria 47 "Alarm" (2) |
| 45 | terminator | polycomb_reese, Artilleria 49 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 46 "samuraiLords" (4) |
| 46 | samuraiLords | polycomb_reese, Artilleria 50 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 45 "terminator" (4) |
| 47 | Alarm | polycomb_reese, Artilleria 51 | polycomb_reese | high | new, needs cyclo | near of Artilleria 48 "Alarm2" (1) |
| 48 | Alarm2 | polycomb_reese, Artilleria 52 | polycomb_reese | high | new, needs cyclo | near of Artilleria 47 "Alarm" (1) |
| 49 | tranquism9 | polycomb_reese, Artilleria 53 | polycomb_reese | high | new, needs cyclo | near of Artilleria 50 "chordsAuto" (1) |
| 50 | chordsAuto | polycomb_reese, Artilleria 55 | polycomb_reese | high | new, needs cyclo | near of Artilleria 49 "tranquism9" (1) |
| 51 | Haute | polycomb_reese, Artilleria 57 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 55 "AnalogMonoSynth" (5) |
| 52 | factory | polycomb_reese, Artilleria 59 | polycomb_reese | high | new, needs cyclo | near of Artilleria 53 "factorygliss" (3) |
| 53 | factorygliss | polycomb_reese, Artilleria 60 | polycomb_reese | high | new, needs cyclo | near of Artilleria 52 "factory" (3) |
| 54 | AutoHaute | polycomb_reese, Artilleria 61 | polycomb_reese | high | new, needs cyclo | near of Artilleria 49 "tranquism9" (3) |
| 55 | AnalogMonoSynth | polycomb_reese, Artilleria 62 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 51 "Haute" (5) |
| 56 | AnalogMonoSynth 1 | polycomb_reese, Artilleria 63 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 55 "AnalogMonoSynth" (8) |
| 57 | SquareBass | polycomb_reese, Artilleria 64 | polycomb_reese | high | new, needs cyclo | near of Artilleria 58 "SquareBassFM" (2) |
| 58 | SquareBassFM | polycomb_reese, Artilleria 65 | polycomb_reese | high | new, needs cyclo | near of Artilleria 57 "SquareBass" (2) |
| 59 | SquareLandscape | polycomb_reese, Artilleria 66 | polycomb_reese | high | new, needs cyclo | near of Artilleria 64 "SquareLandscape 1" (2) |
| 60 | arp | polycomb_reese, Artilleria 67 | polycomb_reese | high | new, needs cyclo | near of Artilleria 61 "landm9" (2) |
| 61 | landm9 | polycomb_reese, Artilleria 68 | polycomb_reese | high | new, needs cyclo | near of Artilleria 60 "arp" (2) |
| 62 | Barrido-7 | polycomb_reese, Artilleria 69 | polycomb_reese | high | new, needs cyclo |  |
| 63 | BarridoMass | polycomb_reese, Artilleria 70 | polycomb_reese | high | new, needs cyclo | near of Artilleria 79 "onaWnoise" (2) |
| 64 | SquareLandscape 1 | polycomb_reese, Artilleria 71 | polycomb_reese | high | new, needs cyclo | near of Artilleria 59 "SquareLandscape" (2) |
| 65 | BarridoSquare | polycomb_reese, Artilleria 72 | polycomb_reese | high | new, needs cyclo | near of Artilleria 64 "SquareLandscape 1" (3) |
| 66 | PlayableM9 | polycomb_reese, Artilleria 73 | polycomb_reese | high | new, needs cyclo | near of Artilleria 67 "PlayableM7" (2) |
| 67 | PlayableM7 | polycomb_reese, Artilleria 74 | polycomb_reese | high | new, needs cyclo | near of Artilleria 66 "PlayableM9" (2) |
| 68 | BarridoM7 | polycomb_reese, Artilleria 75 | polycomb_reese | high | new, needs cyclo | near of Artilleria 67 "PlayableM7" (2) |
| 69 | BarridoM72 | polycomb_reese, Artilleria 76 | polycomb_reese | high | new, needs cyclo | near of Artilleria 67 "PlayableM7" (2) |
| 70 | BarridoAnalog | polycomb_reese, Artilleria 77 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 68 "BarridoM7" (6) |
| 71 | BarridoAlarm | polycomb_reese, Artilleria 78 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 48 "Alarm2" (4) |
| 72 | BarridoSquareFM | polycomb_reese, Artilleria 79 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 73 "BarridoSquareFM 1" (5) |
| 73 | BarridoSquareFM 1 | polycomb_reese, Artilleria 80 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 86 "onaQSquareFM" (4) |
| 74 | Wind Artilleria (was "Wind") | polycomb_reese, Artilleria 81 | polycomb_reese | high | new, needs cyclo | name also used by 2018 99 (different content); near of Artilleria 75 "Wind 1" (2) |
| 75 | Wind 1 | polycomb_reese, Artilleria 82 | polycomb_reese | high | new, needs cyclo | near of Artilleria 74 "Wind" (2) |
| 76 | Geiger | polycomb_reese, Artilleria 83 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 74 "Wind" (6) |
| 77 | Clicks4 | polycomb_reese, Artilleria 84 | polycomb_reese | high | new, needs cyclo |  |
| 78 | OnaClicks | polycomb_reese, Artilleria 85 | polycomb_reese | high | new, needs cyclo |  |
| 79 | onaWnoise | polycomb_reese, Artilleria 86 | polycomb_reese | high | new, needs cyclo | near of Artilleria 63 "BarridoMass" (2) |
| 80 | onawnoise2 | polycomb_reese, Artilleria 87 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 79 "onaWnoise" (5) |
| 81 | onaMassBP | polycomb_reese, Artilleria 88 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 80 "onawnoise2" (7) |
| 82 | onaAnalog | polycomb_reese, Artilleria 89 | polycomb_reese | high | new, needs cyclo |  |
| 83 | onaFM | polycomb_reese, Artilleria 90 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 85 "onaMassMejor" (6) |
| 84 | onaMassAgut | polycomb_reese, Artilleria 91 | polycomb_reese | high | new, needs cyclo | near of Artilleria 85 "onaMassMejor" (2) |
| 85 | onaMassMejor | polycomb_reese, Artilleria 92 | polycomb_reese | high | new, needs cyclo | near of Artilleria 84 "onaMassAgut" (2) |
| 86 | onaQSquareFM | polycomb_reese, Artilleria 93 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 73 "BarridoSquareFM 1" (4) |
| 87 | onaQMass | polycomb_reese, Artilleria 94 | polycomb_reese | high | new, needs cyclo | near of Artilleria 88 "onaQFMSin" (3) |
| 88 | onaQFMSin | polycomb_reese, Artilleria 95 | polycomb_reese | high | new, needs cyclo | near of Artilleria 89 "onaQFMSinHigh" (1) |
| 89 | onaQFMSinHigh | polycomb_reese, Artilleria 96 | polycomb_reese | high | new, needs cyclo | near of Artilleria 88 "onaQFMSin" (1) |
| 90 | onaQFMSaw | polycomb_reese, Artilleria 97 | polycomb_reese | high | new, needs cyclo | near of Artilleria 91 "onaQFMSaw 1" (2) |
| 91 | onaQFMSaw 1 | polycomb_reese, Artilleria 98 | polycomb_reese | high | new, needs cyclo | near of Artilleria 90 "onaQFMSaw" (2) |
| 92 | onaQImpulse | polycomb_reese, Artilleria 99 | polycomb_reese | high | new, needs cyclo | near of Artilleria 91 "onaQFMSaw 1" (2) |
| 93 | onaQpowNoise | polycomb_reese, Artilleria 100 | polycomb_reese | high | new, needs cyclo | variant of Artilleria 91 "onaQFMSaw 1" (5) |
| 94 | pollo | PolycombCyclo_3OSC, Cyclo 1 | PolycombCyclo_3OSC | high | new, needs cyclo | variant of Artilleria 47 "Alarm" (6) |
| 95 | pollo 2 (was "pollo") | PolycombCyclo_16OSC, Cyclo 1 | Polycomb15_waves_cyclo | high | new, needs cyclo | name also used by Artilleria 94 (different content); variant of Artilleria 96 "pollo" (11) |
| 96 | pollo 3 (was "pollo") | PolycombCyclo_32OSC_GlobalH, Cyclo 1 | PolycombCyclo_32OSC_GlobalH | high | new, needs cyclo | name also used by Artilleria 94 (different content); variant of Artilleria 105 "sawlow" (4) |
| 97 | melodia-seqprob | PolycombCyclo_32OSC_GlobalH, Cyclo 2 | PolycombCyclo_32OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 98 "dubstab" (8) |
| 98 | dubstab | PolycombCyclo_32OSC_GlobalH, Cyclo 3 | PolycombCyclo_32OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 114 "dubstab" (6) |
| 99 | tetsuo | PolycombCyclo_32OSC_GlobalH, Cyclo 4 | PolycombCyclo_32OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 115 "tetsuo" (12) |
| 100 | doub | PolycombCyclo_32OSC_GlobalH, Cyclo 5 | PolycombCyclo_32OSC_GlobalH | high | new, needs cyclo |  |
| 101 | clec | PolycombCyclo_3OSC_GlobalH, Cyclo 2 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo |  |
| 102 | fmbass | PolycombCyclo_3OSC_GlobalH, Cyclo 3 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 104 "anell" (10) |
| 103 | sonar | PolycombCyclo_3OSC_GlobalH, Cyclo 4 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo |  |
| 104 | anell | PolycombCyclo_3OSC_GlobalH, Cyclo 5 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 102 "fmbass" (10) |
| 105 | sawlow | PolycombCyclo_3OSC_GlobalH, Cyclo 6 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 96 "pollo" (4) |
| 106 | bakala | PolycombCyclo_3OSC_GlobalH, Cyclo 7 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 107 "dub" (6) |
| 107 | dub | PolycombCyclo_3OSC_GlobalH, Cyclo 8 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 106 "bakala" (6) |
| 108 | sonar 2 (was "sonar") | PolycombCyclo_3OSC_GlobalH, Cyclo 9 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | name also used by Artilleria 103 (different content); variant of Artilleria 106 "bakala" (9) |
| 109 | click | PolycombCyclo_3OSC_GlobalH, Cyclo 10 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 108 "sonar" (14) |
| 110 | kick | PolycombCyclo_3OSC_GlobalH, Cyclo 11 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 113 "timbal" (12) |
| 111 | fmuk | PolycombCyclo_3OSC_GlobalH, Cyclo 12 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo |  |
| 112 | dub2 | PolycombCyclo_3OSC_GlobalH, Cyclo 13 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 107 "dub" (8) |
| 113 | timbal | PolycombCyclo_3OSC_GlobalH, Cyclo 14 | PolycombCyclo_3OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 110 "kick" (12) |
| 114 | dubstab 2 (was "dubstab") | PolycombCyclo_16OSC_GlobalH, Cyclo 3 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo | name also used by Artilleria 98 (different content); near of Artilleria 118 "padsawsub" (3) |
| 115 | tetsuo 2 (was "tetsuo") | PolycombCyclo_16OSC_GlobalH, Cyclo 4 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo | name also used by Artilleria 99 (different content); variant of Artilleria 99 "tetsuo" (12) |
| 116 | mosquit | PolycombCyclo_16OSC_GlobalH, Cyclo 6 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 98 "dubstab" (11) |
| 117 | testwnoise | PolycombCyclo_16OSC_GlobalH, Cyclo 7 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 114 "dubstab" (15) |
| 118 | padsawsub | PolycombCyclo_16OSC_GlobalH, Cyclo 8 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo | near of Artilleria 114 "dubstab" (3) |
| 119 | subreso | PolycombCyclo_16OSC_GlobalH, Cyclo 9 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 98 "dubstab" (14) |
| 120 | melodia | PolycombCyclo_16OSC_GlobalH, Cyclo 10 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo |  |
| 121 | atmoagiuts | PolycombCyclo_16OSC_GlobalH, Cyclo 11 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo |  |
| 122 | simoplenoise | PolycombCyclo_16OSC_GlobalH, Cyclo 12 | PolycombCyclo_16OSC_GlobalH | high | new, needs cyclo | variant of Artilleria 117 "testwnoise" (18) |

### Cyclo (91)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | NEW1 | polycomb_newlfo, Cyclo 1 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | variant of Cyclo 2 "NEW2" (11) |
| 2 | NEW2 | polycomb_newlfo, Cyclo 2 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | variant of Cyclo 1 "NEW1" (11) |
| 3 | NEW3 | polycomb_newlfo, Cyclo 3 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo |  |
| 4 | NEW4 | polycomb_newlfo, Cyclo 4 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo |  |
| 5 | ENGLISH 2 | polycomb_newlfo, Cyclo 5 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | variant of Cyclo 8 "ENGLISH 1" (4) |
| 6 | NEW5 | polycomb_newlfo, Cyclo 6 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo |  |
| 7 | ENGLISH | polycomb_newlfo, Cyclo 7 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo |  |
| 8 | ENGLISH 1 | polycomb_newlfo, Cyclo 8 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | variant of Cyclo 5 "ENGLISH 2" (4) |
| 9 | gated test | polycomb_newlfo, Cyclo 9 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | variant of Cyclo 10 "prog jazz" (5) |
| 10 | prog jazz | polycomb_newlfo, Cyclo 10 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | variant of Cyclo 9 "gated test" (5) |
| 11 | 256beta | polycomb_newlfo, Cyclo 11 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 12 "256beta 1" (13) |
| 12 | 256beta 1 | polycomb_newlfo, Cyclo 12 | polycomb_newlfo | high | new, needs newlfo | near of Cyclo 13 "256beta 2" (1) |
| 13 | 256beta 2 | polycomb_newlfo, Cyclo 13 | polycomb_newlfo | high | new, needs newlfo | near of Cyclo 12 "256beta 1" (1) |
| 14 | 256beta 3 | polycomb_newlfo, Cyclo 14 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 15 "blossom" (13) |
| 15 | blossom | polycomb_newlfo, Cyclo 15 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 16 "blossom 1" (6) |
| 16 | blossom 1 | polycomb_newlfo, Cyclo 16 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 15 "blossom" (6) |
| 17 | blossom 2 | polycomb_newlfo, Cyclo 17 | polycomb_newlfo | high | new, needs newlfo | near of Cyclo 18 "blossom 3" (3) |
| 18 | blossom 3 | polycomb_newlfo, Cyclo 18 | polycomb_newlfo | high | new, needs newlfo | near of Cyclo 17 "blossom 2" (3) |
| 19 | mass Cyclo (was "mass") | polycomb_newlfo, Cyclo 19 | polycomb_newlfo | high | new, needs newlfo | name also used by 2018 75 (different content); variant of Cyclo 36 "mass" (4) |
| 20 | 256goooood | polycomb_newlfo, Cyclo 20 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 21 "256goooood 1" (8) |
| 21 | 256goooood 1 | polycomb_newlfo, Cyclo 21 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 20 "256goooood" (8) |
| 22 | 256goooood 2 | polycomb_newlfo, Cyclo 22 | polycomb_newlfo | high | new, needs newlfo | near of Cyclo 23 "256goooood 3" (1) |
| 23 | 256goooood 3 | polycomb_newlfo, Cyclo 23 | polycomb_newlfo | high | new, needs newlfo | near of Cyclo 22 "256goooood 2" (1) |
| 24 | 256goooood 4 | polycomb_newlfo, Cyclo 24 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 37 "256-DEFINITIU" (9) |
| 25 | 256goooood 5 | polycomb_newlfo, Cyclo 25 | polycomb_newlfo | high | new, needs newlfo | near of Cyclo 31 "256goooood 6" (1) |
| 26 | 256-semitonetrans | polycomb_newlfo, Cyclo 26 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 37 "256-DEFINITIU" (5) |
| 27 | drone | polycomb_newlfo, Cyclo 27 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 28 "drone 1" (9) |
| 28 | drone 1 | polycomb_newlfo, Cyclo 28 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 27 "drone" (9) |
| 29 | rain | polycomb_newlfo, Cyclo 29 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 26 "256-semitonetrans" (11) |
| 30 | mass 1 | polycomb_newlfo, Cyclo 30 | polycomb_newlfo | high | new, needs newlfo | variant of Cyclo 36 "mass" (14) |
| 31 | 256goooood 6 | polycomb_newlfo, Cyclo 31 | polycomb_newlfo | high | new, needs newlfo | near of Cyclo 37 "256-DEFINITIU" (1) |
| 32 | 256goooood 6 2 (was "256goooood 6") | polycomb_newlfo, Cyclo 32 | polycomb_newlfo | high | new, needs newlfo | name also used by Cyclo 31 (different content); variant of Cyclo 27 "drone" (9) |
| 33 | whole_arpeggio Cyclo (was "whole_arpeggio") | polycomb_newlfo, 2018 67 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | name also used by 2018 67 (different content) |
| 34 | whole_arpeggio 1 Cyclo (was "whole_arpeggio 1") | polycomb_newlfo, 2018 68 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | name also used by 2018 68 (different content) |
| 35 | whole_rain Cyclo (was "whole_rain") | polycomb_newlfo, 2018 69 | between cyclo and polycomb_newlfo (version not on disk) | low | new, needs newlfo | name also used by 2018 69 (different content); variant of Cyclo 33 "whole_arpeggio" (4) |
| 36 | mass 2 (was "mass") | polycomb_newlfo_choir, Cyclo 19 | polycomb_newlfo_choir | high | new, needs newlfo | name also used by 2018 75 (different content); variant of Cyclo 19 "mass" (4) |
| 37 | 256-DEFINITIU | polycomb_newlfo_choir, Cyclo 33 | polycomb_newlfo_choir | high | new, needs newlfo | near of Cyclo 31 "256goooood 6" (1) |
| 38 | 256-DEFINITIU 1 | polycomb_newlfo_choir, Cyclo 34 | polycomb_newlfo_choir | high | new, needs newlfo | near of Cyclo 37 "256-DEFINITIU" (3) |
| 39 | 256-DEFINITIU 1 2 (was "256-DEFINITIU 1") | polycomb_newlfo_choir, Cyclo 35 | polycomb_newlfo_choir | high | new, needs newlfo | name also used by Cyclo 38 (different content); near of Cyclo 74 "256" (1) |
| 40 | ENGLISH 2 2 (was "ENGLISH 2") | polycomb_newlfo_choir, Cyclo 36 | polycomb_newlfo_choir | high | new, needs newlfo | name also used by Cyclo 5 (different content); variant of 2020 10 "ENGLISH" (5) |
| 41 | partials | polycomb_newlfo_choir, Cyclo 37 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 42 "m9" (4) |
| 42 | m9 | polycomb_newlfo_choir, Cyclo 38 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 41 "partials" (4) |
| 43 | cluster Cyclo (was "cluster") | polycomb_newlfo_choir, Cyclo 39 | polycomb_newlfo_choir | high | new, needs newlfo | name also used by Classic 12 (different content); variant of Cyclo 44 "cluster 1" (7) |
| 44 | cluster 1 | polycomb_newlfo_choir, Cyclo 40 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 43 "cluster" (7) |
| 45 | choir | polycomb_newlfo_choir, Cyclo 41 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 39 "256-DEFINITIU 1" (21) |
| 46 | mediterrani | polycomb_newlfo_choir, Cyclo 42 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 47 "whole" (17) |
| 47 | whole | polycomb_newlfo_choir, Cyclo 44 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 48 "mother" (6) |
| 48 | mother | polycomb_newlfo_choir, Cyclo 45 | polycomb_newlfo_choir | high | new, needs newlfo | near of 2020 4 "I AM THE MOTHER" (1) |
| 49 | atonal | polycomb_newlfo_choir, Cyclo 46 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Whoosh 10 "ATONAL" (9) |
| 50 | desfases Cyclo (was "desfases") | polycomb_newlfo_choir, Cyclo 47 | polycomb_newlfo_choir | high | new, needs newlfo | name also used by 2019 86 (different content); near of Cyclo 64 "desfases3" (2) |
| 51 | pad | polycomb_newlfo_choir, Cyclo 48 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 52 "pad 1" (12) |
| 52 | pad 1 | polycomb_newlfo_choir, Cyclo 49 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 53 "pad 2" (4) |
| 53 | pad 2 | polycomb_newlfo_choir, Cyclo 50 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 52 "pad 1" (4) |
| 54 | cluster_startrek | polycomb_newlfo_choir, Cyclo 51 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 43 "cluster" (8) |
| 55 | CHOIR_1 | polycomb_newlfo_choir, Cyclo 52 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 74 "256" (4) |
| 56 | CHOIR_2 | polycomb_newlfo_choir, Cyclo 53 | polycomb_newlfo_choir | high | new, needs newlfo | near of Cyclo 57 "CHOIR_PETRUSHKA" (3) |
| 57 | CHOIR_PETRUSHKA | polycomb_newlfo_choir, Cyclo 54 | polycomb_newlfo_choir | high | new, needs newlfo | near of Cyclo 56 "CHOIR_2" (3) |
| 58 | CHOIR_PETRUSHKA 1 | polycomb_newlfo_choir, Cyclo 55 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 56 "CHOIR_2" (9) |
| 59 | CHOIR_PETRUSHKA 2 | polycomb_newlfo_choir, Cyclo 56 | polycomb_newlfo_choir | high | new, needs newlfo | near of Cyclo 60 "CHOIR_PETRUSHKA 3" (2) |
| 60 | CHOIR_PETRUSHKA 3 | polycomb_newlfo_choir, Cyclo 57 | polycomb_newlfo_choir | high | new, needs newlfo | near of Cyclo 59 "CHOIR_PETRUSHKA 2" (2) |
| 61 | arp Cyclo (was "arp") | polycomb_newlfo3, Cyclo 54 | polycomb_newlfo_choir | high | new, needs newlfo | name also used by Artilleria 60 (different content); variant of Cyclo 56 "CHOIR_2" (10) |
| 62 | mass choir | polycomb_newlfo3, Cyclo 55 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 36 "mass" (5) |
| 63 | jamesblake | polycomb_newlfo2, Cyclo 54 | polycomb_newlfo_choir | high | new, needs newlfo | variant of Cyclo 56 "CHOIR_2" (11) |
| 64 | desfases3 | polycomb_newlfo4, Cyclo 55 | polycomb_newlfo4 | high | new, needs newlfo | near of Cyclo 50 "desfases" (2) |
| 65 | jamesblake 1 | polycomb_newlfo4, Cyclo 56 | polycomb_newlfo4 | high | new, needs newlfo | near of Cyclo 67 "EILLISH" (1) |
| 66 | desfases4 | polycomb_newlfo4, Cyclo 57 | polycomb_newlfo4 | high | new, needs newlfo | near of 2020 1 "DESFASES-NOTCH" (2) |
| 67 | EILLISH | polycomb_newlfo4, Cyclo 58 | polycomb_newlfo4 | high | new, needs newlfo | near of Cyclo 65 "jamesblake 1" (1) |
| 68 | Reese | polycomb_newlfo4, Cyclo 59 | polycomb_newlfo4 | high | new, needs newlfo | variant of Cyclo 70 "Reese 1" (6) |
| 69 | 256-DEFINITIU 2 | polycomb_newlfo4, Cyclo 60 | polycomb_newlfo4 | high | new, needs newlfo | near of Cyclo 74 "256" (3) |
| 70 | Reese 1 | polycomb_newlfo4, Cyclo 61 | polycomb_newlfo4 | high | new, needs newlfo | variant of 2020 3 "REEZE EXCITER" (6) |
| 71 | mother 1 | polycomb_newlfo4, Cyclo 62 | polycomb_newlfo4 | high | new, needs newlfo | near of 2020 4 "I AM THE MOTHER" (1) |
| 72 | desfases 1 | polycomb_newlfo4, Cyclo 63 | polycomb_newlfo4 | high | new, needs newlfo | variant of Cyclo 50 "desfases" (4) |
| 73 | HOLST PLANETS | polycomb_newlfo4, Cyclo 64 | polycomb_newlfo4 | high | new, needs newlfo | variant of Cyclo 67 "EILLISH" (14) |
| 74 | 256 Cyclo (was "256") | polycomb_newlfo5_stereo, Cyclo 60 | polycomb_newlfo4 | high | new, needs newlfo | name also used by Selected 66 (different content); near of Cyclo 39 "256-DEFINITIU 1" (1) |
| 75 | desfases 1 2 (was "desfases 1") | polycomb_newlfo5_stereo, Cyclo 63 | polycomb_newlfo4 | high | new, needs newlfo | name also used by Cyclo 72 (different content); variant of 2020 5 "D E S F A S E S" (4) |
| 76 | IRIDISCENCE | polycomb_newlfo5_stereo, Cyclo 65 | polycomb_newlfo4 | high | new, needs newlfo | variant of Cyclo 77 "IRIDISCENCE" (5) |
| 77 | IRIDISCENCE 2 (was "IRIDISCENCE") | polycomb_newlfo5, Cyclo 65 | polycomb_newlfo4 | high | new, needs newlfo | name also used by Cyclo 76 (different content); variant of Cyclo 76 "IRIDISCENCE" (5) |
| 78 | IRIDISCENCE 1 | polycomb_newlfo5, Cyclo 66 | polycomb_newlfo4 | high | new, needs newlfo | variant of Cyclo 77 "IRIDISCENCE" (10) |
| 79 | ADDITIVESAWS | polycomb_newlfo5, Cyclo 67 | polycomb_newlfo4 | high | new, needs newlfo | variant of 2020 24 "PERLIN PARTIAL WAVES" (9) |
| 80 | MASS-COMPLEX | polycomb_newlfo5, Cyclo 68 | polycomb_newlfo4 | high | new, needs newlfo | variant of Cyclo 81 "DISTORT" (10) |
| 81 | DISTORT | polycomb_newlfo5, Cyclo 69 | polycomb_newlfo4 | high | new, needs newlfo | variant of Cyclo 82 "BASS" (9) |
| 82 | BASS Cyclo (was "BASS") | polycomb_newlfo5, Cyclo 70 | polycomb_newlfo4 | high | new, needs newlfo | name also used by Selected 78 (different content); variant of Cyclo 81 "DISTORT" (9) |
| 83 | CLAVINOISE | polycomb_newlfo5, Cyclo 71 | polycomb_newlfo4 | high | new, needs newlfo | variant of Cyclo 82 "BASS" (12) |
| 84 | Atonal ambience | polycomb_newlfo3_midi, Cyclo 56 | polycomb_newlfo3_midi | high | new, needs newlfo | variant of Cyclo 85 "Tonal Ambience" (11) |
| 85 | Tonal Ambience | polycomb_newlfo3_midi, Cyclo 57 | polycomb_newlfo3_midi | high | new, needs newlfo | variant of Cyclo 84 "Atonal ambience" (11) |
| 86 | Tonal Ambience 1 | polycomb_newlfo3_midi, Cyclo 58 | polycomb_newlfo3_midi | high | new, needs newlfo | variant of Cyclo 90 "wholetone" (13) |
| 87 | lsd | polycomb_newlfo3_midi, Cyclo 59 | polycomb_newlfo3_midi | high | new, needs newlfo | variant of Cyclo 88 "lsd2" (4) |
| 88 | lsd2 | polycomb_newlfo3_midi, Cyclo 60 | polycomb_newlfo3_midi | high | new, needs newlfo | variant of Cyclo 87 "lsd" (4) |
| 89 | lsd3 | polycomb_newlfo3_midi, Cyclo 61 | polycomb_newlfo3_midi | high | new, needs newlfo | variant of Cyclo 88 "lsd2" (9) |
| 90 | wholetone | polycomb_newlfo3_midi, Cyclo 62 | polycomb_newlfo3_midi | high | new, needs newlfo | variant of Cyclo 91 "sin" (4) |
| 91 | sin | polycomb_newlfo3_midi, Cyclo 63 | polycomb_newlfo3_midi | high | new, needs newlfo | variant of Cyclo 90 "wholetone" (4) |

### 2020 (28)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | DESFASES-NOTCH | polycomb_newlfo6_stereo, OCTOBER 2020 1 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | near of Cyclo 66 "desfases4" (2) |
| 2 | MASS 2020 (was "MASS") | polycomb_newlfo6_stereo, OCTOBER 2020 3 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | name also used by 2018 75 (different content); variant of Cyclo 68 "Reese" (17) |
| 3 | REEZE EXCITER | polycomb_newlfo6_stereo, OCTOBER 2020 5 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of Cyclo 70 "Reese 1" (6) |
| 4 | I AM THE MOTHER | polycomb_newlfo6_stereo, OCTOBER 2020 6 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | near of Cyclo 48 "mother" (1) |
| 5 | D E S F A S E S | polycomb_newlfo6_stereo, OCTOBER 2020 7 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of Cyclo 75 "desfases 1" (4) |
| 6 | GEIGER 2020 (was "GEIGER") | polycomb_newlfo6_stereo, OCTOBER 2020 16 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | name also used by Artilleria 76 (different content); variant of 2020 7 "GEIGER-TONAL" (10) |
| 7 | GEIGER-TONAL | polycomb_newlfo6_stereo, OCTOBER 2020 17 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of 2020 6 "GEIGER" (10) |
| 8 | GEIGER_WIDER | polycomb_newlfo6_stereo, OCTOBER 2020 18 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | near of 2020 9 "CANIQUES" (3) |
| 9 | CANIQUES | polycomb_newlfo6_stereo, OCTOBER 2020 19 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | near of 2020 8 "GEIGER_WIDER" (3) |
| 10 | ENGLISH 2020 (was "ENGLISH") | polycomb_newlfo6_stereo, OCTOBER 2020 20 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | name also used by Cyclo 7 (different content); variant of Cyclo 40 "ENGLISH 2" (5) |
| 11 | OVERTONES | polycomb_newlfo6_stereo, OCTOBER 2020 21 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of 2020 14 "TREMOLO PARTIALS" (16) |
| 12 | CAVE | polycomb_newlfo6_stereo, OCTOBER 2020 22 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of 2020 13 "MYSTIC CAVE" (11) |
| 13 | MYSTIC CAVE | polycomb_newlfo6_stereo, OCTOBER 2020 23 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of 2020 12 "CAVE" (11) |
| 14 | TREMOLO PARTIALS | polycomb_newlfo6_stereo, OCTOBER 2020 24 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of 2020 11 "OVERTONES" (16) |
| 15 | MANRESA BELLS | polycomb_newlfo6_stereo, OCTOBER 2020 25 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 |  |
| 16 | MANRESA BELLS COMPLEX | polycomb_newlfo6_stereo, OCTOBER 2020 26 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 |  |
| 17 | CLAVE CLEAN | polycomb_newlfo6_stereo, OCTOBER 2020 27 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of Cyclo 83 "CLAVINOISE" (15) |
| 18 | NIGHT CLUB | polycomb_newlfo6_stereo, OCTOBER 2020 28 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of 2020 17 "CLAVE CLEAN" (18) |
| 19 | DOOM FANFARE | polycomb_newlfo6_stereo, OCTOBER 2020 29 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of 2020 21 "DOOM ARPEGGIOS" (20) |
| 20 | DOOM WHISTLE | polycomb_newlfo6_stereo, OCTOBER 2020 30 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of 2020 19 "DOOM FANFARE" (22) |
| 21 | DOOM ARPEGGIOS | polycomb_newlfo6_stereo, OCTOBER 2020 31 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | near of 2020 22 "DOOM PAD" (3) |
| 22 | DOOM PAD | polycomb_newlfo6_stereo, OCTOBER 2020 32 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | near of 2020 21 "DOOM ARPEGGIOS" (3) |
| 23 | DOOM PAD - FORGIVENESS | polycomb_newlfo6_stereo, OCTOBER 2020 33 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | near of 2020 27 "SAPIENS_MELODRAMA" (1) |
| 24 | PERLIN PARTIAL WAVES | polycomb_newlfo6_stereo, OCTOBER 2020 34 | polycomb_newlfo6_stereo | high | new, needs newlfo6/2025 | variant of Cyclo 79 "ADDITIVESAWS" (9) |
| 25 | JUNGLIST | polycomb_newlfo6, OCTOBER 2020 35 | polycomb_newlfo6 | high | new, needs newlfo6/2025 | variant of Cyclo 82 "BASS" (10) |
| 26 | IRIDISCENCE 2020 (was "IRIDISCENCE") | PolyComb_Morph2, OCTOBER 2020 37 | PolyComb_Morph2 | high | new, needs newlfo6/2025 | name also used by Cyclo 76 (different content); variant of 2020 25 "JUNGLIST" (24) |
| 27 | SAPIENS_MELODRAMA | POLYCOMB_2025, OCTOBER 2020 35 | POLYCOMB_2025 | high | new, needs newlfo6/2025 | near of 2020 23 "DOOM PAD - FORGIVENESS" (1) |
| 28 | 256_2 | POLYCOMB_2025, Bank 3 6 | POLYCOMB_2025 | high | new, needs newlfo6/2025 | near of Cyclo 69 "256-DEFINITIU 2" (3) |

### Whoosh (38)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | ENGLISH 3 | PolyComb_Morph, Cyclo 56 | PolyComb_Morph | high | new, needs morph | variant of Cyclo 40 "ENGLISH 2" (11) |
| 2 | ENGLISH 4 | PolyComb_Morph, Cyclo 57 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 1 "ENGLISH 3" (13) |
| 3 | LONDON | PolyComb_Morph, WHOOSH 1 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 4 "OVERTONE" (9) |
| 4 | OVERTONE | PolyComb_Morph, WHOOSH 2 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 3 "LONDON" (9) |
| 5 | NOTCH | PolyComb_Morph, WHOOSH 3 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 8 "NOTCH MASS" (9) |
| 6 | NOISE Whoosh (was "NOISE") | PolyComb_Morph, WHOOSH 4 | PolyComb_Morph | high | new, needs morph | name also used by 2019 3 (different content); variant of Whoosh 4 "OVERTONE" (9) |
| 7 | MASS Whoosh (was "MASS") | PolyComb_Morph, WHOOSH 5 | PolyComb_Morph | high | new, needs morph | name also used by 2018 75 (different content); variant of Whoosh 6 "NOISE" (10) |
| 8 | NOTCH MASS | PolyComb_Morph, WHOOSH 6 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 5 "NOTCH" (9) |
| 9 | SINFM | PolyComb_Morph, WHOOSH 7 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 3 "LONDON" (17) |
| 10 | ATONAL Whoosh (was "ATONAL") | PolyComb_Morph, WHOOSH 8 | PolyComb_Morph | high | new, needs morph | name also used by Cyclo 49 (different content); variant of Cyclo 49 "atonal" (9) |
| 11 | Mm | PolyComb_Morph, WHOOSH 9 | PolyComb_Morph | high | new, needs morph | variant of Artilleria 32 "PleasantMajMin_Clean" (4) |
| 12 | MASS OVERTONE | PolyComb_Morph, WHOOSH 10 | PolyComb_Morph | high | new, needs morph | near of Whoosh 13 "WNOISE" (1) |
| 13 | WNOISE | PolyComb_Morph, WHOOSH 11 | PolyComb_Morph | high | new, needs morph | near of Whoosh 12 "MASS OVERTONE" (1) |
| 14 | OBJEKTBASS | PolyComb_Morph, WHOOSH 12 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 15 "SAWBASS" (11) |
| 15 | SAWBASS | PolyComb_Morph, WHOOSH 13 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 14 "OBJEKTBASS" (11) |
| 16 | MASSBASS | PolyComb_Morph, WHOOSH 14 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 15 "SAWBASS" (12) |
| 17 | SINFMBASS | PolyComb_Morph, WHOOSH 15 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 16 "MASSBASS" (16) |
| 18 | XYLO | PolyComb_Morph, WHOOSH 16 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 19 "XYLO2" (5) |
| 19 | XYLO2 | PolyComb_Morph, WHOOSH 17 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 20 "XYLO3" (4) |
| 20 | XYLO3 | PolyComb_Morph, WHOOSH 18 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 19 "XYLO2" (4) |
| 21 | ACIDBASS | PolyComb_Morph, WHOOSH 19 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 22 "ACIDBASS 1" (6) |
| 22 | ACIDBASS 1 | PolyComb_Morph, WHOOSH 20 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 21 "ACIDBASS" (6) |
| 23 | ACIDBASS 2 | PolyComb_Morph, WHOOSH 21 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 22 "ACIDBASS 1" (9) |
| 24 | PAD Whoosh (was "PAD") | PolyComb_Morph, WHOOSH 22 | PolyComb_Morph | high | new, needs morph | name also used by Cyclo 51 (different content); variant of Whoosh 25 "PAD2" (14) |
| 25 | PAD2 | PolyComb_Morph, WHOOSH 23 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 26 "Arabian Nights" (6) |
| 26 | Arabian Nights | PolyComb_Morph, WHOOSH 24 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 25 "PAD2" (6) |
| 27 | drone Whoosh (was "drone") | PolyComb_Morph, WHOOSH 25 | PolyComb_Morph | high | new, needs morph | name also used by Cyclo 27 (different content); variant of Whoosh 28 "drone 1" (4) |
| 28 | drone 1 Whoosh (was "drone 1") | PolyComb_Morph, WHOOSH 26 | PolyComb_Morph | high | new, needs morph | name also used by Cyclo 28 (different content); variant of Whoosh 27 "drone" (4) |
| 29 | drone 2 | PolyComb_Morph, WHOOSH 27 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 30 "weird" (5) |
| 30 | weird | PolyComb_Morph, WHOOSH 28 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 29 "drone 2" (5) |
| 31 | weird 1 | PolyComb_Morph, WHOOSH 29 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 30 "weird" (7) |
| 32 | evolving | PolyComb_Morph, WHOOSH 30 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 33 "evolving 1" (4) |
| 33 | evolving 1 | PolyComb_Morph, WHOOSH 31 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 32 "evolving" (4) |
| 34 | evolving 2 | PolyComb_Morph, WHOOSH 32 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 35 "evolving 3" (16) |
| 35 | evolving 3 | PolyComb_Morph, WHOOSH 33 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 36 "evolving adsr" (4) |
| 36 | evolving adsr | PolyComb_Morph, WHOOSH 34 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 35 "evolving 3" (4) |
| 37 | eillish Whoosh (was "eillish") | PolyComb_Morph, WHOOSH 35 | PolyComb_Morph | high | new, needs morph | name also used by Cyclo 67 (different content); variant of Whoosh 38 "coolkeys" (9) |
| 38 | coolkeys | PolyComb_Morph, WHOOSH 36 | PolyComb_Morph | high | new, needs morph | variant of Whoosh 37 "eillish" (9) |

### 2021 (29)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | 11 INCEPTION | PolyComb_Espills_REAPER, Espills EC 1 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 27 "39 FLUORnoisy2" (22) |
| 2 | 27 DUXAclicks | PolyComb_Espills_REAPER, Espills EC 2 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 26 "27 DUXAclicks" (4) |
| 3 | 39 FLUORnoisy2 | PolyComb_Espills_REAPER, Espills EC 3 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 27 "39 FLUORnoisy2" (10) |
| 4 | 16 FOLLOWPARTIALS | PolyComb_Espills_REAPER, Espills EC 4 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 10 "30 CROSSpartials" (19) |
| 5 | 17 BLOB | PolyComb_Espills_REAPER, Espills EC 5 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 9 "28 EITISsaws" (17) |
| 6 | 19 QUADRADOTSAWbp | PolyComb_Espills_REAPER, Espills EC 6 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 9 "28 EITISsaws" (15) |
| 7 | 33 DOMINOnoise | PolyComb_Espills_REAPER, Espills EC 7 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 8 "26 PLEXUSbpnoisecomb" (9) |
| 8 | 26 PLEXUSbpnoisecomb | PolyComb_Espills_REAPER, Espills EC 8 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 26 "27 DUXAclicks" (5) |
| 9 | 28 EITISsaws | PolyComb_Espills_REAPER, Espills EC 9 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 10 "30 CROSSpartials" (5) |
| 10 | 30 CROSSpartials | PolyComb_Espills_REAPER, Espills EC 10 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 9 "28 EITISsaws" (5) |
| 11 | 34 DIAMANTvidre | PolyComb_Espills_REAPER, Espills EC 11 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 21 "35 DIAMANTSiridiscencia" (16) |
| 12 | 36 BOUNCEpilota | PolyComb_Espills_REAPER, Espills EC 12 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 8 "26 PLEXUSbpnoisecomb" (12) |
| 13 | 12 INCEPTIONmass | PolyComb_Espills_REAPER, Espills EC 13 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 19 "29 EITISmass" (4) |
| 14 | 40 DUXAarp | PolyComb_Espills_REAPER, Espills EC 14 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | near of 2021 18 "25 PLEXUSconnect" (1) |
| 15 | 05 FLUORmass | PolyComb_Espills_REAPER, Espills EC 15 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 28 "05 FLUORmass" (4) |
| 16 | 20 QUADRADOTSclac | PolyComb_Espills_REAPER, Espills EC 16 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 9 "28 EITISsaws" (17) |
| 17 | 23 DOMINObass | PolyComb_Espills_REAPER, Espills EC 17 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 7 "33 DOMINOnoise" (13) |
| 18 | 25 PLEXUSconnect | PolyComb_Espills_REAPER, Espills EC 18 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | near of 2021 14 "40 DUXAarp" (1) |
| 19 | 29 EITISmass | PolyComb_Espills_REAPER, Espills EC 19 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 13 "12 INCEPTIONmass" (4) |
| 20 | 31 CROSSpartialssaws | PolyComb_Espills_REAPER, Espills EC 20 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 19 "29 EITISmass" (7) |
| 21 | 35 DIAMANTSiridiscencia | PolyComb_Espills_REAPER, Espills EC 21 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 11 "34 DIAMANTvidre" (16) |
| 22 | 36 BOUNCEpong | PolyComb_Espills_REAPER, Espills EC 22 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | variant of 2021 29 "36 BOUNCEpong" (7) |
| 23 | Black Seashore 1 | PolyComb_Espills_REAPER, Espills EC 23 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | near of 2022 3 "Black Seashore 2" (1) |
| 24 | Black Seashore 2 | PolyComb_Espills_REAPER, Espills EC 24 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 |  |
| 25 | indextest | PolyComb_Espills_REAPER, Espills EC 25 | PolyComb_Espills_REAPER | high | new, needs reaper/2022 | near of 2021 23 "Black Seashore 1" (3) |
| 26 | 27 DUXAclicks 2 (was "27 DUXAclicks") | PolyComb_Espills_REAPER_2, Espills EC 2 | PolyComb_Espills_REAPER_2 | high | new, needs reaper/2022 | name also used by 2021 2 (different content); variant of 2021 2 "27 DUXAclicks" (4) |
| 27 | 39 FLUORnoisy2 2 (was "39 FLUORnoisy2") | PolyComb_Espills_REAPER_2, Espills EC 3 | PolyComb_Espills_REAPER_2 | high | new, needs reaper/2022 | name also used by 2021 3 (different content); variant of 2021 3 "39 FLUORnoisy2" (10) |
| 28 | 05 FLUORmass 2 (was "05 FLUORmass") | PolyComb_Espills_REAPER_2, Espills EC 15 | PolyComb_Espills_REAPER_2 | high | new, needs reaper/2022 | name also used by 2021 15 (different content); variant of 2021 15 "05 FLUORmass" (4) |
| 29 | 36 BOUNCEpong 2 (was "36 BOUNCEpong") | PolyComb_Espills_REAPER_2, Espills EC 22 | PolyComb_Espills_REAPER_2 | high | new, needs reaper/2022 | name also used by 2021 22 (different content); variant of 2021 22 "36 BOUNCEpong" (7) |

### 2022 (54)

| slot | name | origin (file, bank slot) | made by | conf | status | note |
|---|---|---|---|---|---|---|
| 1 | manresas | PolyComb_2022, Espills EC 26 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 2 "bass" (17) |
| 2 | bass 2022 (was "bass") | PolyComb_2022, Espills EC 27 | PolyComb_2022 | high | new, needs reaper/2022 | name also used by Selected 78 (different content); variant of 2022 1 "manresas" (17) |
| 3 | Black Seashore 2 2022 (was "Black Seashore 2") | PolyComb_2022, Espills EC 28 | PolyComb_2022 | high | new, needs reaper/2022 | name also used by 2021 24 (different content); near of 2021 23 "Black Seashore 1" (1) |
| 4 | BP RESO | PolyComb_2022, Bank 3 1 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 18 "SIMPLENOISE<" (9) |
| 5 | SAW BP | PolyComb_2022, Bank 3 2 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 34 "INPUT" (1) |
| 6 | SAW FM | PolyComb_2022, Bank 3 3 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 7 "DRUNKETS" (17) |
| 7 | DRUNKETS | PolyComb_2022, Bank 3 4 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 6 "SAW FM" (17) |
| 8 | HARMONICSERIES | PolyComb_2022, Bank 3 5 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 9 "MONOBASS" (21) |
| 9 | MONOBASS | PolyComb_2022, Bank 3 6 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 10 "MONOBASS_B" (5) |
| 10 | MONOBASS_B | PolyComb_2022, Bank 3 7 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 9 "MONOBASS" (5) |
| 11 | MONOSQUARE | PolyComb_2022, Bank 3 8 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 12 "MONOSQUARE2" (2) |
| 12 | MONOSQUARE2 | PolyComb_2022, Bank 3 9 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 11 "MONOSQUARE" (2) |
| 13 | PIAZZOLA | PolyComb_2022, Bank 3 10 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 14 "REESE" (5) |
| 14 | REESE 2022 (was "REESE") | PolyComb_2022, Bank 3 11 | PolyComb_2022 | high | new, needs reaper/2022 | name also used by Cyclo 68 (different content); variant of 2022 13 "PIAZZOLA" (5) |
| 15 | REESE2 | PolyComb_2022, Bank 3 12 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 14 "REESE" (16) |
| 16 | METAL | PolyComb_2022, Bank 3 13 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 17 "MASSBP" (2) |
| 17 | MASSBP | PolyComb_2022, Bank 3 14 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 16 "METAL" (2) |
| 18 | SIMPLENOISE< | PolyComb_2022, Bank 3 15 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 5 "SAW BP" (7) |
| 19 | FMTERRORR | PolyComb_2022, Bank 3 16 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 5 "SAW BP" (19) |
| 20 | RESONANT | PolyComb_2022, Bank 3 17 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 21 "FMRESONANT" (3) |
| 21 | FMRESONANT | PolyComb_2022, Bank 3 18 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 20 "RESONANT" (3) |
| 22 | FMRESONANT2 | PolyComb_2022, Bank 3 19 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 21 "FMRESONANT" (6) |
| 23 | MELAW | PolyComb_2022, Bank 3 20 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 38 "ATMOS_OSC" (9) |
| 24 | SIMPLENOISEBP | PolyComb_2022, Bank 3 21 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 36 "NIUSE" (2) |
| 25 | SIMPLESIN | PolyComb_2022, Bank 3 22 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 23 "MELAW" (28) |
| 26 | STEPHANSAW | PolyComb_2022, Bank 3 23 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 29 "NEWTONSAW" (8) |
| 27 | STROBO | PolyComb_2022, Bank 3 24 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 4 "BP RESO" (12) |
| 28 | NEWTONRES | PolyComb_2022, Bank 3 25 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 21 "FMRESONANT" (6) |
| 29 | NEWTONSAW | PolyComb_2022, Bank 3 26 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 26 "STEPHANSAW" (8) |
| 30 | NEWTONBASS | PolyComb_2022, Bank 3 27 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 12 "MONOSQUARE2" (7) |
| 31 | FROGGER_GAMELAN | PolyComb_2022, Bank 3 28 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 32 "FROGGER_GAMELAN 1" (6) |
| 32 | FROGGER_GAMELAN 1 | PolyComb_2022, Bank 3 29 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 31 "FROGGER_GAMELAN" (6) |
| 33 | FROGGERBASS | PolyComb_2022, Bank 3 30 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 32 "FROGGER_GAMELAN 1" (13) |
| 34 | INPUT | PolyComb_2022, Bank 3 31 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 5 "SAW BP" (1) |
| 35 | STROBEFROGBASS | PolyComb_2022, Bank 3 32 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 33 "FROGGERBASS" (18) |
| 36 | NIUSE | PolyComb_2022, Bank 3 33 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 24 "SIMPLENOISEBP" (2) |
| 37 | ATMOS_NOOSC | PolyComb_2022, Bank 3 34 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 38 "ATMOS_OSC" (1) |
| 38 | ATMOS_OSC | PolyComb_2022, Bank 3 35 | PolyComb_2022 | high | new, needs reaper/2022 | near of 2022 37 "ATMOS_NOOSC" (1) |
| 39 | BPNOISE | PolyComb_2022, Bank 3 36 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 36 "NIUSE" (5) |
| 40 | BPNOISE 1 | PolyComb_2022, Bank 3 37 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 39 "BPNOISE" (9) |
| 41 | SAW_BLACKSHORE | PolyComb_2022, Bank 3 38 | PolyComb_2022 | high | new, needs reaper/2022 |  |
| 42 | LEV_BP | PolyComb_DUOMO_L, Bank 3 38 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 17 "MASSBP" (8) |
| 43 | LEV_BP 1 | PolyComb_LEV, Bank 3 39 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 44 "LEV_BP 2" (7) |
| 44 | LEV_BP 2 | PolyComb_LEV, Bank 3 40 | PolyComb_2022 | high | new, needs reaper/2022 | variant of 2022 43 "LEV_BP 1" (7) |
| 45 | RESOPAD | PolyComb_Parallels, Bank 3 41 | PolyComb_Parallels | high | new, needs reaper/2022 | variant of 2022 46 "RESOHARMS" (14) |
| 46 | RESOHARMS | PolyComb_Parallels, Bank 3 42 | PolyComb_Parallels | high | new, needs reaper/2022 | variant of 2022 45 "RESOPAD" (14) |
| 47 | RESOHARMS 1 | PolyComb_Parallels, Bank 3 43 | PolyComb_Parallels | high | new, needs reaper/2022 | variant of 2022 48 "RESOHARMS 2" (9) |
| 48 | RESOHARMS 2 | PolyComb_Parallels, Bank 3 44 | PolyComb_Parallels | high | new, needs reaper/2022 | variant of 2022 47 "RESOHARMS 1" (9) |
| 49 | MEMO | PolyComb_Parallels, Bank 3 45 | PolyComb_Parallels | high | new, needs reaper/2022 |  |
| 50 | Black Seashore 1 2022 (was "Black Seashore 1") | PolyComb_Astral, Bank 1 1 | PolyComb_Astral | high | new, needs astral/arp | name also used by 2021 23 (different content); near of 2022 52 "BLACKSHORESAW" (2) |
| 51 | Black Seashore 2 2 (was "Black Seashore 2") | PolyComb_Astral, Bank 1 2 | PolyComb_Astral | high | new, needs astral/arp | name also used by 2021 24 (different content); near of 2022 53 "BLACKSHOREMASS" (2) |
| 52 | BLACKSHORESAW | PolyComb_Astral, BEAMS 3 | PolyComb_Astral | high | new, needs astral/arp | near of 2022 50 "Black Seashore 1" (2) |
| 53 | BLACKSHOREMASS | PolyComb_Astral, BEAMS 4 | PolyComb_Astral | high | new, needs astral/arp | near of 2022 51 "Black Seashore 2" (2) |
| 54 | BLACKSHORESAW2 | PolyComb_Astral_saws, BEAMS 5 | PolyComb_Astral_saws | high | new, needs astral/arp |  |

## T6. One preset in two Beta slots (identical stored values on the shared controls; kept in both)

| Beta slot | name | same as |
|---|---|---|
| SELECTED 57 | horney | Selected 19 |
| Bank 2 6 | atmospheres1 (hold) | Selected 50 |
| Bank 2 14 | subbbbbb | Selected 45 |
| Bank 2 72 | diamond age | Selected 39 |
| Bank 2 80 | drops | Selected 42 |
| Bank 2 109 | cymbals | Selected 31 |
| Bank 2 118 | DMT | Selected 41 |
| Bank 2 123 | harmonic_drone | Selected 29 |
| Bank 2 128 | magic | Selected 7 |

## T7. New presets left out of the layout

| preset | origin | line | reason | of |
|---|---|---|---|---|
| clean | PolyComb_1.7, SELECTED 81 | 1.7 | near-duplicate (1 control differ) | clean (Selected 81) |
| dust | PolyComb_1.7, SELECTED 82 | 1.7 | near-duplicate (1 control differ) | dust (Selected 82) |
| magic | PolyComb_1.7, Bank 2 128 | 1.7 | near-duplicate (1 control differ) | magic (Selected 7) |
| AUTO-BRIAN | PolyComb_6_beta_Espills, Bank 1 1 | 6 | near-duplicate (1 control differ) | Auto-BRIAN (Selected 94) |
| ENO | PolyComb_6_beta_Espills, Bank 1 2 | 6 | near-duplicate (1 control differ) | ENO (Selected 90) |
| diamond age | PolyComb_6_beta_Espills, Bank 2 72 | 6 | near-duplicate (1 control differ) | diamond age (Selected 39) |
| VENT | PolyComb_6_beta_Espills, Bank 3 1 | 6 | near-duplicate (2 controls differ) | VENT (Selected 121) |
| sinecluster_rand | PolyComb_8_beta_Espills, 2018 70 | 8-10 | near-duplicate (1 control differ) | sinecluster_rand (2018 70) |
| soundtracks_tri | PolyComb_8_beta_Espills, 2018 71 | 8-10 | near-duplicate (2 controls differ) | soundtracks_tri (2018 71) |
| jazzy-jeffy | PolyComb_8_beta_Espills, 2018 73 | 8-10 | near-duplicate (3 controls differ) | jazzy-jeffy (2018 73) |
| soundtracks_atonal | PolyComb_9_32OSC, 2018 82 | 8-10 | near-duplicate (1 control differ) | soundtracks_atonal (2018 82) |
| xespills | PolyComb_9_32OSC, 2018 86 | 8-10 | near-duplicate (1 control differ) | xespills (2018 86) |
| init | PolyComb_4osc_sonificator_2, Espills 14 | sonificator | init / test snapshot |  |
| init | PolyComb_4osc_sonificator_2, Espills 14 | sonificator | init / test snapshot |  |
| init | PolyComb_4osc_sonificator_2, Espills 14 | sonificator | init / test snapshot |  |
| tonetests | PolyComb_4osc_sonificator_2, 2018 36 | sonificator | init / test snapshot |  |
| harmonics | PolyComb_4osc_sonificator_2, 2018 54 | sonificator | near-duplicate (1 control differ) | harmonics (2018 54) |
| whole_arpeggio | PolyComb_4osc_sonificator_2, 2018 67 | sonificator | near-duplicate (2 controls differ) | whole_arpeggio (2018 67) |
| whole_arpeggio 1 | PolyComb_4osc_sonificator_2, 2018 68 | sonificator | near-duplicate (2 controls differ) | whole_arpeggio 1 (2018 68) |
| whole_rain | PolyComb_4osc_sonificator_2, 2018 69 | sonificator | near-duplicate (2 controls differ) | whole_rain (2018 69) |
| esmouen_amb_envelopes_ballenes | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 21 | sonificator | near-duplicate (1 control differ) | esmouen_amb_envelopes_ballenes (Espills 53) |
| esmouen_amb_envelopes_ballenes 1 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 22 | sonificator | near-duplicate (1 control differ) | esmouen_amb_envelopes_ballenes 1 (Espills 56) |
| esmouen_amb_envelopes_ballenes 1 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 22 | sonificator | near-duplicate (1 control differ) | esmouen_amb_envelopes_ballenes 1 (Espills 57) |
| esmouen_amb_envelopes_ballenes 1 | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 22 | sonificator | near-duplicate (1 control differ) | esmouen_amb_envelopes_ballenes 1 (Espills 58) |
| kandinsky | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), Espills 23 | sonificator | near-duplicate (2 controls differ) | kandinsky (Espills 60) |
| resoclicks | PolyComb_4osc_sonificator_4_minimal (Playmodes Playmodes's conflicted copy 2018-08-27), 2018 96 | sonificator | near-duplicate (3 controls differ) | resoclicks (Espills 74) |
| rellotge eloi 1 | ESPILLS_reaktor_bank.ssf, Espills 25 | sonificator | near-duplicate (1 control differ) | rellotge eloi 1 (Espills 67) |
| pujabaixa | ESPILLS_reaktor_bank.ssf, Espills 30 | sonificator | near-duplicate (2 controls differ) | pujabaixa (Espills 81) |
| freaggae | ESPILLS_reaktor_bank.ssf, Espills 41 | sonificator | near-duplicate (1 control differ) | freaggae (Espills 110) |
| 2triangles | ESPILLS_reaktor_bank.ssf, Espills 43 | sonificator | near-duplicate (1 control differ) | 2triangles (Espills 115) |
| 2triangles | ESPILLS_reaktor_bank.ssf, Espills 43 | sonificator | near-duplicate (1 control differ) | 2triangles (Espills 116) |
| 2triangles | ESPILLS_reaktor_bank.ssf, Espills 43 | sonificator | near-duplicate (1 control differ) | 2triangles (Espills 117) |
| diamonds | ESPILLS_reaktor_bank.ssf, Espills 44 | sonificator | near-duplicate (1 control differ) | diamonds (Espills 118) |
| diamonds | ESPILLS_reaktor_bank.ssf, Espills 44 | sonificator | near-duplicate (1 control differ) | diamonds (Espills 119) |
| diamonds | ESPILLS_reaktor_bank.ssf, Espills 44 | sonificator | near-duplicate (1 control differ) | diamonds (Espills 120) |
| rellotge eloi 1 | PolyComb_4osc_sonificator_4_minimal, Espills 25 | sonificator | near-duplicate (1 control differ) | rellotge eloi 1 (Espills 125) |
| pujabaixa | PolyComb_4osc_sonificator_4_minimal, Espills 30 | sonificator | near-duplicate (1 control differ) | pujabaixa (Espills 82) |
| pendols complex 1 | PolyComb_4osc_sonificator_4_minimal, Espills 61 | sonificator | near-duplicate (2 controls differ) | pendols complex 1 (Sonificator 42) |
| rellotge eloi 1 | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 25 | sonificator | near-duplicate (2 controls differ) | rellotge eloi 1 (Espills 67) |
| rellotge eloi 1 | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 25 | sonificator | near-duplicate (2 controls differ) | rellotge eloi 1 (Espills 126) |
| electrics | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 40 | sonificator | near-duplicate (1 control differ) | electrics (Espills 108) |
| electrics | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 40 | sonificator | near-duplicate (1 control differ) | electrics (Espills 109) |
| diamonds | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 44 | sonificator | near-duplicate (3 controls differ) | diamonds (Espills 118) |
| quadrats | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 51 | sonificator | near-duplicate (3 controls differ) | quadrats (Sonificator 18) |
| quadrats | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 51 | sonificator | near-duplicate (1 control differ) | quadrats (Sonificator 20) |
| fade | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 57 | sonificator | near-duplicate (2 controls differ) | fade (Sonificator 32) |
| fade | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 57 | sonificator | near-duplicate (1 control differ) | fade (Sonificator 33) |
| fade | PolyComb_4osc_sonificator_4_minimal-GLORIETA, Espills 57 | sonificator | near-duplicate (2 controls differ) | fade (Sonificator 34) |
| INIT TEST | desfases, BEAMS 1 | desfases | init / test snapshot |  |
| DEBUG | desfases, BEAMS 5 | desfases | init / test snapshot |  |
| kandinsky | desfases, Espills 23 | desfases | near-duplicate (2 controls differ) | kandinsky (Espills 59) |
| INIT | desfases, BEAMS 1 | desfases | init / test snapshot |  |
| TEST-CHANS | desfases, BEAMS 2 | desfases | init / test snapshot |  |
| moiree6 | desfases, Manresa 29 | desfases | near-duplicate (2 controls differ) | moiree6 (2019 91) |
| moiree6 | polycomb32_octa, Bank 4 1 | desfases | near-duplicate (1 control differ) | moiree6 (2019 91) |
| init | polycomb32_16, Bank 4 2 | desfases | init / test snapshot |  |
| TEST-CHANS | PolycombCyclo_3OSC_GlobalH, BEAMS 2 | cyclo | init / test snapshot |  |
| 256goooood 5 | polycomb_newlfo_choir, Cyclo 25 | newlfo | near-duplicate (1 control differ) | 256goooood 5 (Cyclo 25) |
| CHOIR_2 | polycomb_newlfo3, Cyclo 53 | newlfo | near-duplicate (3 controls differ) | CHOIR_2 (Cyclo 56) |
| ENGLISH 2 | polycomb_newlfo4, Cyclo 36 | newlfo | near-duplicate (1 control differ) | ENGLISH 2 (Cyclo 40) |
| m9 | polycomb_newlfo4, Cyclo 38 | newlfo | near-duplicate (2 controls differ) | m9 (Cyclo 42) |
| desfases | polycomb_newlfo4, Cyclo 47 | newlfo | near-duplicate (3 controls differ) | desfases (Cyclo 50) |
| cluster_startrek | polycomb_newlfo4, Cyclo 51 | newlfo | near-duplicate (1 control differ) | cluster_startrek (Cyclo 54) |
| sparks 1 | polycomb_newlfo3_midi, Artilleria 23 | newlfo | near-duplicate (1 control differ) | sparks 1 (Artilleria 21) |
| MinChords | polycomb_newlfo3_midi, Artilleria 24 | newlfo | near-duplicate (1 control differ) | MinChords (Artilleria 22) |
| wetcrackle 2 | polycomb_newlfo3_midi, Artilleria 28 | newlfo | near-duplicate (1 control differ) | wetcrackle 2 (Artilleria 25) |
| Manresa2 | polycomb_newlfo3_midi, Artilleria 47 | newlfo | near-duplicate (1 control differ) | Manresa2 (Artilleria 43) |
| Clicks4 | polycomb_newlfo3_midi, Artilleria 84 | newlfo | near-duplicate (1 control differ) | Clicks4 (Artilleria 77) |
| NEW1 | polycomb_newlfo3_midi, Cyclo 1 | newlfo | near-duplicate (1 control differ) | NEW1 (Cyclo 1) |
| NEW2 | polycomb_newlfo3_midi, Cyclo 2 | newlfo | near-duplicate (1 control differ) | NEW2 (Cyclo 2) |
| ENGLISH | polycomb_newlfo3_midi, Cyclo 7 | newlfo | near-duplicate (1 control differ) | ENGLISH (Cyclo 7) |
| gated test | polycomb_newlfo3_midi, Cyclo 9 | newlfo | near-duplicate (1 control differ) | gated test (Cyclo 9) |
| prog jazz | polycomb_newlfo3_midi, Cyclo 10 | newlfo | near-duplicate (1 control differ) | prog jazz (Cyclo 10) |
| cluster | polycomb_newlfo3_midi, Cyclo 39 | newlfo | near-duplicate (1 control differ) | cluster (Cyclo 43) |
| cluster 1 | polycomb_newlfo3_midi, Cyclo 40 | newlfo | near-duplicate (1 control differ) | cluster 1 (Cyclo 44) |
| mediterrani | polycomb_newlfo3_midi, Cyclo 42 | newlfo | near-duplicate (1 control differ) | mediterrani (Cyclo 46) |
| ADDITIVESAWS | polycomb_newlfo6_stereo, OCTOBER 2020 11 | newlfo6/2025 | near-duplicate (3 controls differ) | ADDITIVESAWS (Cyclo 79) |
| MASS-COMPLEX | polycomb_newlfo6_stereo, OCTOBER 2020 12 | newlfo6/2025 | near-duplicate (1 control differ) | MASS-COMPLEX (Cyclo 80) |
| BASS | polycomb_newlfo6_stereo, OCTOBER 2020 14 | newlfo6/2025 | near-duplicate (1 control differ) | BASS (Cyclo 82) |
| CLAVINOISE | polycomb_newlfo6_stereo, OCTOBER 2020 15 | newlfo6/2025 | near-duplicate (2 controls differ) | CLAVINOISE (Cyclo 83) |
| INIT | PolyComb_Morph2, OCTOBER 2020 36 | newlfo6/2025 | init / test snapshot |  |
| 256 | POLYCOMB_2025_8ch, OCTOBER 2020 4 | newlfo6/2025 | near-duplicate (2 controls differ) | 256 (Cyclo 74) |
| aranya | PolyComb_Morph, Manresa 1 | morph | near-duplicate (1 control differ) | aranya (2019 68) |
| aranya | PolyComb_Morph, Manresa 2 | morph | near-duplicate (1 control differ) | aranya (2019 69) |
| whole_magma | PolyComb_Morph, Manresa 4 | morph | near-duplicate (1 control differ) | whole_magma (2019 71) |
| whole_magma 1 | PolyComb_Morph, Manresa 5 | morph | near-duplicate (1 control differ) | whole_magma 1 (2019 72) |
| whole_magma 2 | PolyComb_Morph, Manresa 6 | morph | near-duplicate (1 control differ) | whole_magma 2 (2019 73) |
| sparks | PolyComb_Morph, Manresa 7 | morph | near-duplicate (1 control differ) | sparks (2019 74) |
| wetcrackle | PolyComb_Morph, Manresa 8 | morph | near-duplicate (1 control differ) | wetcrackle (2019 75) |
| wetcrackle 1 | PolyComb_Morph, Manresa 9 | morph | near-duplicate (1 control differ) | wetcrackle 1 (2019 76) |
| whole magma 3 | PolyComb_Morph, Manresa 10 | morph | near-duplicate (1 control differ) | whole magma 3 (2019 77) |
| whole magma 4 | PolyComb_Morph, Manresa 11 | morph | near-duplicate (1 control differ) | whole magma 4 (2019 78) |
| terremoto | PolyComb_Morph, Manresa 12 | morph | near-duplicate (1 control differ) | terremoto (2019 79) |
| terremoto 1 | PolyComb_Morph, Manresa 13 | morph | near-duplicate (1 control differ) | terremoto 1 (2019 80) |
| mass choir | PolyComb_Morph, Cyclo 55 | morph | near-duplicate (1 control differ) | mass choir (Cyclo 62) |
| whole_arpeggio | PolyComb_Morph, 2018 67 | morph | near-duplicate (1 control differ) | whole_arpeggio (Cyclo 33) |
| whole_arpeggio 1 | PolyComb_Morph, 2018 68 | morph | near-duplicate (1 control differ) | whole_arpeggio 1 (Cyclo 34) |
| whole_rain | PolyComb_Morph, 2018 69 | morph | near-duplicate (1 control differ) | whole_rain (Cyclo 35) |
| Black Seashore 1 | PolyComb_Espills_REAPER, Bank 1 1 | reaper/2022 | near-duplicate (1 control differ) | Black Seashore 1 (2021 23) |
| TEST-CHANS | PolyComb_Espills_REAPER, BEAMS 2 | reaper/2022 | init / test snapshot |  |
| 11 INCEPTION | PolyComb_Espills_REAPER_2, Espills EC 1 | reaper/2022 | near-duplicate (1 control differ) | 11 INCEPTION (2021 1) |
| 16 FOLLOWPARTIALS | PolyComb_Espills_REAPER_2, Espills EC 4 | reaper/2022 | near-duplicate (1 control differ) | 16 FOLLOWPARTIALS (2021 4) |
| 17 BLOB | PolyComb_Espills_REAPER_2, Espills EC 5 | reaper/2022 | near-duplicate (1 control differ) | 17 BLOB (2021 5) |
| 19 QUADRADOTSAWbp | PolyComb_Espills_REAPER_2, Espills EC 6 | reaper/2022 | near-duplicate (1 control differ) | 19 QUADRADOTSAWbp (2021 6) |
| 33 DOMINOnoise | PolyComb_Espills_REAPER_2, Espills EC 7 | reaper/2022 | near-duplicate (2 controls differ) | 33 DOMINOnoise (2021 7) |
| 34 DIAMANTvidre | PolyComb_Espills_REAPER_2, Espills EC 11 | reaper/2022 | near-duplicate (2 controls differ) | 34 DIAMANTvidre (2021 11) |
| 36 BOUNCEpilota | PolyComb_Espills_REAPER_2, Espills EC 12 | reaper/2022 | near-duplicate (3 controls differ) | 36 BOUNCEpilota (2021 12) |
| 25 PLEXUSconnect | PolyComb_Espills_REAPER_2, Espills EC 18 | reaper/2022 | near-duplicate (2 controls differ) | 25 PLEXUSconnect (2021 18) |
| 29 EITISmass | PolyComb_Espills_REAPER_2, Espills EC 19 | reaper/2022 | near-duplicate (1 control differ) | 29 EITISmass (2021 19) |
| 35 DIAMANTSiridiscencia | PolyComb_Espills_REAPER_2, Espills EC 21 | reaper/2022 | near-duplicate (2 controls differ) | 35 DIAMANTSiridiscencia (2021 21) |
| 11 INCEPTION | PolyComb_2022, Espills EC 1 | reaper/2022 | near-duplicate (3 controls differ) | 11 INCEPTION (2021 1) |
| 39 FLUORnoisy2 | PolyComb_2022, Espills EC 3 | reaper/2022 | near-duplicate (3 controls differ) | 39 FLUORnoisy2 (2021 3) |
| 17 BLOB | PolyComb_2022, Espills EC 5 | reaper/2022 | near-duplicate (1 control differ) | 17 BLOB (2021 5) |
| 12 INCEPTIONmass | PolyComb_2022, Espills EC 13 | reaper/2022 | near-duplicate (1 control differ) | 12 INCEPTIONmass (2021 13) |
| 23 DOMINObass | PolyComb_2022, Espills EC 17 | reaper/2022 | near-duplicate (1 control differ) | 23 DOMINObass (2021 17) |
| 31 CROSSpartialssaws | PolyComb_2022, Espills EC 20 | reaper/2022 | near-duplicate (1 control differ) | 31 CROSSpartialssaws (2021 20) |
| Black Seashore 1 | PolyComb_2022, Espills EC 23 | reaper/2022 | near-duplicate (1 control differ) | Black Seashore 1 (2021 23) |
| Black Seashore 2 | PolyComb_2022, Espills EC 24 | reaper/2022 | near-duplicate (1 control differ) | Black Seashore 2 (2021 24) |

---

## 9. Decisions (the user, 2026-12-25: "Use your answers")

1. Bank names as proposed: Selected, Classic, 2018, Espills, Sonificator, 2019, Artilleria, Cyclo, 2020, Whoosh, 2021, 2022.
2. The 9 Beta slots that repeat another slot are removed (the first occurrence stays).
3. Near-duplicates under another name (1-3 controls apart) are kept.
4. Same-name re-saves: the earliest is kept.
5. The 12 init / test snapshots stay out.
6. Port order: 2025 / newlfo6 first (with the pitch work's Harmony steps), then the sonificator line.
To apply after pitch design step 3 (which rewrites the three existing bank files): rename SELECTED -> Selected, Bank 2 -> Classic,
keep 2018, drop the 9 repeats, add the 15 presets playable now (converted from their own files by their version's rules); the
other banks are created as their versions are ported.
