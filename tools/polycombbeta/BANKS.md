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

A file `banks/SELECTED.json` appears as **SELECTED** in the window's **Bank**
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
  the control's display name with `_` for spaces** (`Comb_Mix`, `LFO_1_Beats`).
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
path, problems = write_bank("SELECTED", slots,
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

Three banks of the ensemble (SELECTED 128, Bank 2 128, 2018 96) fit as three
files, one bank each.

## The pitch map (since 2026-12-25)

A slot's pitch is the pitch map's settings (`Osc_Map_*`, `Comb_Map_*`, `Pitch_*`: the table `fields()` in
`src/nodes/boxSynths/polycombBetaBox/scPolycombBetaPitch.h`; `python3 pitchdesign/mapbanks.py` lists them through
`pitchlib.run('fields')`) plus `"Pitch_Map_Version": 1`. A slot without that key is older: the node migrates its
Tonal Mode / Mapping / Sequence / legacy sequencer keys, Incoming Pitches and User Scale A / B into map settings when
it loads it, and adds Global Pitch Knob to Transpose (`scPolycombBetaBox::migrateSaved`, the same as
`pitchdesign/mapbanks.py migrate_slot`). `bank.py write_bank` takes map settings by their keys (booleans as JSON
booleans); `convert/convert.py` migrates the converters' older pitch controls before writing. Old bank files:
`bin/data/Supercollider/_backups/PolycombBetaBox-pitch-step3/banks`.
