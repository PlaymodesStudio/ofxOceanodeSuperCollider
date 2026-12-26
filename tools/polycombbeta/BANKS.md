# polycombBetaBox snapshot banks

The node keeps its sounds with the Boxes' shared snapshot system
(`src/nodes/boxSynths/shared/scSnapshots.h`), folder `PolycombBetaBox`.

## Where bank files go

In the application's data folder:

```text
bin/data/nodeSnapshots/PolycombBetaBox/
    library.json            {"snapshots": 1, "bank": "<current bank file or empty>"}
    snapshot_<k>.json       the working collection, one file per used slot (k = 0..127)
    banks/<name>.json       a bank; the file name without .json is the name shown
    banks/Factory.json      written by the node on every start (one snapshot, "Init"): reserved
```

A file `banks/Selected.json` appears as **Selected** in the window's **Bank**
chooser (header row) and in the snapshot bar's **Banks > Load bank**. The
folder is read while the menu is open: a new file shows up without a restart.

Choosing a bank copies its slots into the working collection (the Snapshot
list, shared by every polycombBetaBox node) and makes it the current bank.
The node rewrites that bank's file at once (the same slots, in its own
formatting, top-level keys other than `snapshotBank` / `active` / `slots`
dropped), and again on every **Store**, rename, reorder and delete. Keep a
copy of a generated bank elsewhere if it must stay as generated, or write it
again with `bank.py`.

## Format

```json
{
    "snapshotBank": 1,
    "active": -1,
    "slots": [
        { "name": "espills", "Cut": 0.4, "Comb_Type": 1, "Comb_Mix": 0.55 },
        null,
        { "name": "glass", "importNote": "PolyComb 10, SELECTED 3", "Osc_Map_Wave": 1 }
    ]
}
```

- `slots`: an array of up to **128** entries (`scSnapshots::SLOTS`); entries
  after the 128th are not read. The index is the slot (Snapshot 1 = index 0).
  `null` (or anything that is not an object) is an empty slot.
- A slot is a flat object: `"name"` plus one entry per control, **key =
  the control's display name with `_` for spaces** (`Comb_Mix`, `Comb_Gain`).
  Values are numbers; a dropdown is its option's index (0-based). The effect
  stages' switches are JSON booleans (see "Effect stages" below).
- A slot may hold only what differs from the defaults: the node fills every
  missing control with the SynthDef's default, and a slot without modulation
  state (`polycombBetaModMatrix` ...) gets none: no LFOs, no envelopes, an
  empty matrix. A sound never inherits from the one played before it.
- **Tempo**: the node's **Tempo Sync** switch is on by default, and then the
  SynthDef's `\bpm` is the patch's tempo: a slot's `Tempo` value is not heard.
  A sound that must run at its own tempo carries `"Tempo_Sync": false` next
  to its `Tempo` (a missing `Tempo_Sync` means on, like every missing key).
- Optional per slot: `"importNote"` (a string, shown as the tooltip of the
  slot in the Snapshot list); the shared
  modulation's state as the node saves it (`polycombBetaModMatrix`,
  `polycombBetaModLfos`, `polycombBetaModEnvs`, `polycombBetaModExts`,
  `polycombBetaModParams`, `polycombBetaModRandomShared`, and its `LFO1_...` /
  `Env1_...` parameters). Unknown keys are ignored.
- **The ensemble's LFOs** (since 2026-12-25): LFO 1 / 2 and the Mono LFOs are
  LFOs of the shared modulation (`LFO1_...` parameters, matrix routes), marked
  `"LFO_Version": 2`. A slot without that marker holds the older keys
  (`LFO_1_Beats`, `Osc_LFO_1_Share`, `Mono_LFO_1_Destination` ...): the node
  turns them into LFOs and routes when it loads it (`scPolycombBetaBox.h`
  `migrateLfos`); `lfobanks.py` does the same to bank files. Delta is a matrix
  source reading two LFOs (`Delta_LFO_A`, `Delta_LFO_B`: their numbers, 0 none).
- `active`: the slot shown as selected after loading, or -1.

The SynthDef's keys come from `scPolycombBetaBoxData.h`, generated from the
`.scd` by `gen_controls.py`. List them (and the effect stages' below) with
`python3 tools/polycombbeta/bank.py --keys`. A display name changed in the
generator's table changes its key: banks written before must be written again.

## Effect stages

After the synth the node has four stages, off by default, at its Channels
count: **Compressor -> EQ -> Echo -> Reverb**. Their controls are the node's
own (C++, `src/nodes/boxSynths/polycombBetaBox/scPolycombBetaBoxFx.inl`), not
the SynthDef's, so they are not in the generated header: `bank.py` mirrors
them in `FX_CONTROLS` (`python3 tools/polycombbeta/bank.py --check-node`
compares that list with the node's source). They are PolyCombBox's controls
for the same stages: the same names, ranges, defaults and SynthDef controls,
so a value means the same in both nodes.

| Stage | SynthDef | Keys |
| --- | --- | --- |
| Compressor | `mixerProComp<C>` | `Comp_On`, `Comp_Threshold` (dB), `Comp_Ratio`, `Comp_Knee` (dB), `Comp_Attack` (ms), `Comp_Release` (ms), `Comp_Makeup` (dB), `Comp_Auto_Makeup`, `Comp_RMS`, `Comp_SC_HPF` (Hz), `Comp_Mix` |
| EQ | `mixerProEQ<C>` | `EQ_On`; per band `EQ_Low`, `EQ_Lo_Mid`, `EQ_Mid`, `EQ_Hi_Mid`, `EQ_High` (gain, dB) with `..._Freq` (Hz) and `..._Slope` (the two shelves) or `..._Q` (the three peaks) |
| Echo | `mixerProEcho<C>`, or `PCEchoR<C>` with `Echo_Model` 1 | `Echo_On`, `Echo_Model` (0 MixerPro, 1 PolyComb 1.7: the ensemble's own delay), `Echo_Sync`, `Echo_Beats`, `Echo_Delay` (s), `Echo_Feed`, `Echo_Mix`; model 0: `Echo_Cutoff` (MIDI note), `Echo_Resonance`, `Echo_Filter` (0 LowPass, 1 HighPass, 2 BandPass, 3 PeakEQ), `Echo_Ping-pong`; model 1: `Echo_Hi` (Hz), `Echo_Lo` (Hz), `Echo_Res`, `Echo_Spread` |
| Reverb | `mixerProRvb<C>` | `Reverb_On`, `Reverb_Mix`, `Reverb_Decay` (s), `Reverb_Size`, `Reverb_Predelay` (ms), `Reverb_Late`, `Reverb_Spread`, `Reverb_Lowpass` (Hz), `Reverb_Hi_Damp` (dB), `Reverb_Lo_Damp` (dB), `Reverb_Mod_Rate` (Hz), `Reverb_Spin`, `Reverb_Wander` |

- `Comp_On`, `Comp_Auto_Makeup`, `EQ_On`, `Echo_On`, `Echo_Sync` and
  `Reverb_On` are **JSON booleans** (`true` / `false`): the node ignores a
  number there. `write_bank` turns 0 / 1 into a boolean.
- A slot without these keys has its stages off (every missing key is its
  default), so a bank written before the stages existed plays as it did.
- **Echo time**: `Echo_Sync` is on by default and then the delay is
  `Echo_Beats` beats of the patch's tempo (0.75 = a dotted eighth, 1 = a
  quarter note); the window shows the nearest note value, the stored number is
  what plays. With `"Echo_Sync": false` the delay is `Echo_Delay` seconds.
  Either way it is held between 0.005 and 4 s.
- `key_of()` takes these keys as they are, their display names
  (`"Echo Beats"`) and `"<SynthDef>.<control>"` where that names one control
  (`key_of("mixerProRvb.decay")` -> `Reverb_Decay`).

## Writing one

```python
import sys; sys.path.insert(0, "tools/polycombbeta")
from bank import write_bank, key_of

slots = [
    {"name": "A", "controls": {key_of("cut"): 0.17, key_of("combtype"): 0}},
    {"name": "B", "controls": {key_of("combmix"): 0.9}, "importNote": "bank 2, program 14"},
]
path, problems = write_bank("Selected", slots,
                            "<app>/bin/data/nodeSnapshots/PolycombBetaBox/banks")
```

A slot with effects: the same `controls` object, the stages' keys beside the
sound's.

```python
{"name": "C", "controls": {key_of("cut"): 0.3,
                           "Echo_On": True, "Echo_Model": 1, "Echo_Beats": 0.75, "Echo_Feed": 0.5, "Echo_Mix": 0.35,
                           "Reverb_On": True, "Reverb_Mix": 0.2, "Reverb_Decay": 4.0}}
```

`write_bank(name, slots, folder, complete=False)` returns the path and a list
of problems (values clamped into their control's range). It refuses more than
128 slots, unknown control keys and the name `Factory`. `complete=True` writes
every control into every slot, the effect stages' too. `python3
tools/polycombbeta/bank.py --check FILE` reads a bank back and reports what
the node would not take.

## The installed banks (layout of 2026-12-25)

The layout the user approved from the snapshot inventory (`inventory/REPORT.md` sections 6 and 9, table T5). Only the
banks whose presets the Box can already play exist so far:

| bank file | from | presets | slots |
| --- | --- | --- | --- |
| `Selected.json` | PolyComb 10's bank SELECTED (was `SELECTED.json`) | 127 | 1-128, slot 57 (mallet = horney, slot 19) empty |
| `Classic.json` | PolyComb 10's Bank 2 (was `Bank 2.json`) | 120 | 1-127; slots 6, 14, 72, 80, 109, 118, 123 empty (and 128): the same presets as Selected 50, 45, 39, 42, 31, 41, 29 (and 7) |
| `2018.json` | PolyComb 10's bank 2018 (1-96) + 15 presets added from other files (97-111) | 111 | 1-111 |

Every other slot keeps its number and its contents. The nine emptied slots are inventory table T6 (the same preset as an
earlier slot in the ensemble files; the first occurrence stays). Slots 97-111 of 2018, each converted from its own file
and slot by the rules of the version that made it (`convert/added_presets.json`, built by `convert/extract_added.py`):

| slot | name | source | made by | path |
| --- | --- | --- | --- | --- |
| 97 | ELECTRIC MOON 2018 | PolyComb_6_beta_Espills, Bank 1 3 | between 1.7 and 6 | B' (1.7 structure, as SELECTED 83-128) |
| 98 | VENT 1 | PolyComb_6_beta_Espills, Bank 3 2 | between 1.7 and 6 | B' |
| 99 | WIND | PolyComb_6_beta_Espills, Bank 3 3 | between 1.7 and 6 | B' |
| 100 | 256 2018 | PolyComb_6_beta_Espills, Bank 3 4 | between 1.7 and 6 | B' |
| 101 | mmin9 | PolyComb_6_beta_Espills, Bank 3 5 | between 1.7 and 6 | B' |
| 102 | Espills-atonal3 3 | PolyComb_6_beta_Espills, 2018 33 | PolyComb 6 | B (L11) |
| 103 | drama 2 | PolyComb_7_beta_Espills, 2018 43 | PolyComb 7 | C (C3) |
| 104-111 | analog, sonifica1-5, epic, artemisa | PolyComb_16osc_sonificator, 2018 87-94 | PolyComb 16osc | D, "pc16": 16 voices, its own DELTA / SubOSC / Compressor / Delay / Micro Space / Volume |

`2020.json` (added 2026-12-26): the layout's 28 presets of bank 2020 (OCTOBER 2020 of newlfo6 / Morph2 / POLYCOMB_2025,
SAPIENS_MELODRAMA, 256_2), in the inventory's order, converted from POLYCOMB_2025 by `convert2025/` (`build2020.py`;
JUNGLIST and IRIDISCENCE 2020 read from PolyComb_Morph2 with the 2025 tables). Not exact recreations (the user's rules):
the 2025 effects on the Box's stages, the Harmony instrument on the Harmony steps, the 2025 pitch law's notes at rest
baked into the map (Custom steps / offsets); `study.py` measures the pitch gaps, `render2020.py` renders every slot,
each slot's importNote lists its gaps. Before it: `bin/data/Supercollider/_backups/PolycombBetaBox-2020-20261226/`.
Updated the same day for two map settings added for it (neutral by default: every other bank plays as before): the
random transpose's direction (`Osc_Map_Tr_Dir`: 2025's |x| = up only; ENGLISH 2020) and the resonators taking it in
semitones (`Comb_Map_Tr_Semitones`; ENGLISH 2020, the four DOOM presets that draw it), and the Transpose target moving
the resonators too (`Comb_Map_Transpose_Target`: 2025's modulated Global Inv; GEIGER_WIDER, CANIQUES, DOOM ARPEGGIOS).
Before it: `bin/data/Supercollider/_backups/PolycombBetaBox-transpose-20261226/`.

The other eight banks of the layout (Espills, Sonificator, 2019, Artilleria, Cyclo, Whoosh, 2021, 2022) come
as their versions are ported. `convert/convert.py` writes the three files of this layout (it needs the PolyComb 10
snapshot pickle: `POLYCOMB_SNAPSHOTS`, rebuilt from the extractor's decode of
`PolyComb_10_espills_quad_24_cristalls.ens`). On macOS's case-insensitive disk `SELECTED.json` and `Selected.json`
are one file. Files before the layout: `bin/data/Supercollider/_backups/PolycombBetaBox-layout-20261225/` (banks and
the library: `library.json` now names `Classic.json`, its slot files hold Classic's slots).

## The pitch map (since 2026-12-25)

A slot's pitch is the pitch map's settings (`Osc_Map_*`, `Comb_Map_*`, `Pitch_*`: the table `fields()` in
`src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h`; `python3 pitchdesign/mapbanks.py` lists them through
`pitchlib.run('fields')`) plus `"Pitch_Map_Version": 1`. A slot without that key is older: the node migrates its
Tonal Mode / Mapping / Sequence / legacy sequencer keys, Incoming Pitches and User Scale A / B into map settings when
it loads it, and adds Global Pitch Knob to Transpose (`scPolycombBetaBox::migrateSaved`, the same as
`pitchdesign/mapbanks.py migrate_slot`). `bank.py write_bank` takes map settings by their keys (booleans as JSON
booleans); `convert/convert.py` migrates the converters' older pitch controls before writing. Old bank files:
`bin/data/Supercollider/_backups/PolycombBetaBox-pitch-step3/banks`.

Tables from the global bank (`bin/data/Supercollider/Pitchclass/scales.txt`, `chords.txt`, the files ChordBox and
PolycombBox read): a map's or step's `..._Scale` = 63 (`BANK_TABLE`; 0 .. 61 are PolyComb's own tables, now under
"Legacy" in the menu, 62 User) and `..._Bank` = its notes as a bit set (bit k: k semitones above the root, 0 .. 23;
m9 `0 3 7 10 14` = 17545). The notes are what plays, so editing the .txt files never changes a slot. Optional
`"Pitch_Table_Names": {"Osc_Map_": "Chord: m9", "Pitch_Step_3_": ...}` keeps the entry's name for the menu label; a
slot without it is labelled by the first entry with the same notes, or "Custom: ..." when none has them.
