#!/usr/bin/env python3
"""Snapshot bank files for the polycombBetaBox node (see BANKS.md).

    from bank import write_bank, key_of
    write_bank("SELECTED", [
        {"name": "espills", "controls": {key_of("cut"): 0.4, key_of("combtype"): 1}},
        None,                                        # an empty slot
        {"name": "glass", "controls": {...}, "importNote": "PolyComb 10, SELECTED 3"},
    ], "/path/to/app/bin/data/nodeSnapshots/PolycombBetaBox/banks")

The control keys are the ones the node saves: the display names of
src/nodes/boxSynths/polycombBetaBox/scPolycombBetaBoxData.h with "_" for
spaces. key_of() maps a SynthDef control name to its key from that same file,
so run gen_controls.py first when the .scd changed.

The node's effect stages (Compressor, EQ, Echo, Reverb: PolyCombBox's
controls, scPolycombBetaBoxFx.inl) are C++-side controls, not in that file:
FX_CONTROLS below mirrors them. A slot takes them by key ("Comp_On": True,
"Echo_Beats": 0.75, "Reverb_Mix": 0.2); key_of() also takes such a key, its
display name ("Echo Beats") or its "<SynthDef>.<control>" where that names
one control ("mixerProRvb.decay").

    python3 tools/polycombbeta/bank.py --keys       # sc name, key, range, default
    python3 tools/polycombbeta/bank.py --check FILE # read a bank back, report problems
    python3 tools/polycombbeta/bank.py --check-node # FX_CONTROLS against the node's source
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
DATA = os.path.join(ROOT, "src", "nodes", "boxSynths", "polycombBetaBox", "scPolycombBetaBoxData.h")
FX_SOURCE = os.path.join(ROOT, "src", "nodes", "boxSynths", "polycombBetaBox", "scPolycombBetaBoxFx.inl")

SLOTS = 128                  # scSnapshots::SLOTS: what a bank may hold
RESERVED = {"factory"}       # banks/Factory.json is rewritten by the node on every start
MOD_PREFIX = "polycombBetaMod"   # the shared modulation's state (optional in a slot)
# Controls of the node itself that a snapshot also holds (not SynthDef controls)
TABLE_NAMES = "Pitch_Table_Names"   # (scPolycombBetaBox::capture: the global bank tables' names; their notes are map settings)
NODE_KEYS = {"Tempo_Sync": bool, "Drone": bool, "Engine": int, "Mod_Voices": int, "Delta_LFO_A": int, "Delta_LFO_B": int}
LFO_MARKER = "LFO_Version"   # 2: the ensemble's LFOs as the shared modulation (lfobanks.py); absent: the node migrates them   # (Engine: 0 PolyComb, 1 PolycombBox; Mod Voices: 0 24 across, 1 one per voice)



def _fx(group, name, default, lo, hi, sc, mode="slider", **more):
    c = {"name": name, "key": name.replace(" ", "_"), "label": name.split(" ", 1)[1], "sc": sc, "group": group,
         "mode": mode, "def": default, "min": lo, "max": hi, "fx": True}
    c.update(more)
    return c


def _fx_controls():
    """The node's own effect controls: scPolycombBetaBoxFx.inl's setupEffects(), which
    takes them from PolyCombBox (scPolyComb.cpp). mode: "bool" (true / false),
    "switch" (an int: an option's index), "slider" (a float). sc: the stage's
    SynthDef and the control the value goes to (see "note" where it is not 1:1)."""
    out = []
    comp, eq, echo, rvb = "mixerProComp", "mixerProEQ", "mixerProEcho", "mixerProRvb"
    out += [
        _fx("Compressor", "Comp On", False, 0, 1, comp + ".on", "bool"),
        _fx("Compressor", "Comp Threshold", -18.0, -60.0, 0.0, comp + ".threshold", unit="dB"),
        _fx("Compressor", "Comp Ratio", 3.0, 1.0, 20.0, comp + ".ratio"),
        _fx("Compressor", "Comp Knee", 6.0, 0.0, 48.0, comp + ".knee", unit="dB"),
        _fx("Compressor", "Comp Attack", 10.0, 0.1, 200.0, comp + ".attack", unit="ms"),
        _fx("Compressor", "Comp Release", 150.0, 5.0, 2000.0, comp + ".release", unit="ms"),
        _fx("Compressor", "Comp Makeup", 0.0, -24.0, 24.0, comp + ".makeup", unit="dB"),
        _fx("Compressor", "Comp Auto Makeup", False, 0, 1, comp + ".automakeup", "bool"),
        _fx("Compressor", "Comp RMS", 0.0, 0.0, 1.0, comp + ".rms", note="0 peak .. 1 RMS detector"),
        _fx("Compressor", "Comp SC HPF", 20.0, 20.0, 1000.0, comp + ".schpf", unit="Hz"),
        _fx("Compressor", "Comp Mix", 1.0, 0.0, 1.0, comp + ".mix"),
        _fx("EQ", "EQ On", False, 0, 1, eq + ".b1gain..b5gain", "bool",
            note="no \\on is sent: the stage runs while on and the five gains are sent x On"),
    ]
    for band, (name, freq) in enumerate((("Low", 80.0), ("Lo Mid", 250.0), ("Mid", 1000.0), ("Hi Mid", 4000.0), ("High", 12000.0))):
        shelf = band in (0, 4)
        b = "%s.b%d" % (eq, band + 1)
        out += [
            _fx("EQ", "EQ " + name, 0.0, -24.0, 24.0, b + "gain", unit="dB"),
            _fx("EQ", "EQ " + name + " Freq", freq, 20.0, 20000.0, b + "freq", unit="Hz"),
            _fx("EQ", "EQ " + name + (" Slope" if shelf else " Q"), 1.0, 0.1, 4.0 if shelf else 20.0,
                b + ("slope" if shelf else "rq"), note="sent as 1 / value"),
        ]
    out += [
        _fx("Echo", "Echo On", False, 0, 1, echo + ".on", "bool"),
        _fx("Echo", "Echo Delay", 0.375, 0.005, 4.0, echo + ".delay", unit="s", note="the delay while Echo Sync is off"),
        _fx("Echo", "Echo Sync", True, 0, 1, echo + ".delay", "bool",
            note="node-side: on, the delay is Echo Beats x 60 / tempo (clamped 0.005 .. 4 s); off, Echo Delay"),
        _fx("Echo", "Echo Beats", 0.75, 0.0625, 4.0, echo + ".delay", unit="beats", note="the delay while Echo Sync is on"),
        _fx("Echo", "Echo Feed", 0.45, 0.0, 0.98, echo + ".feed"),
        _fx("Echo", "Echo Cutoff", 84.0, 12.0, 130.0, echo + ".cutoff", unit="MIDI note", note="Echo Model 0"),
        _fx("Echo", "Echo Resonance", 0.2, 0.0, 0.9, echo + ".resonance", note="Echo Model 0"),
        _fx("Echo", "Echo Filter", 0, 0, 3, echo + ".filtertype", "switch",
            options=["LowPass", "HighPass", "BandPass", "PeakEQ"], note="Echo Model 0"),
        _fx("Echo", "Echo Ping-pong", 0.5, 0.0, 1.0, echo + ".pingpong", note="Echo Model 0"),
        _fx("Echo", "Echo Mix", 0.3, 0.0, 1.0, echo + ".mix"),
        _fx("Echo", "Echo Model", 0, 0, 1, "mixerProEcho|PCEchoR", "switch", options=["MixerPro", "PolyComb 1.7"],
            note="which SynthDef the stage is: 0 mixerProEcho, 1 PCEchoR (the PolyComb 1.7 ensemble's delay; "
                 "delay, feed, mix and on go to it by the same names)"),
        _fx("Echo", "Echo Hi", 6000.0, 20.0, 20000.0, "PCEchoR.hi", unit="Hz", note="Echo Model 1: the loop's lowpass"),
        _fx("Echo", "Echo Lo", 40.0, 1.0, 4000.0, "PCEchoR.lo", unit="Hz", note="Echo Model 1: the loop's highpass"),
        _fx("Echo", "Echo Res", 0.0, -1.0, 0.98, "PCEchoR.res", note="Echo Model 1: the lowpass's resonance"),
        _fx("Echo", "Echo Spread", 0.0, -0.33, 0.33, "PCEchoR.spread", note="Echo Model 1: L / R time offset"),
        _fx("Reverb", "Reverb On", False, 0, 1, rvb + ".on", "bool"),
        _fx("Reverb", "Reverb Mix", 0.3, 0.0, 1.0, rvb + ".mix"),
        _fx("Reverb", "Reverb Decay", 3.0, 0.05, 30.0, rvb + ".decay", unit="s"),
        _fx("Reverb", "Reverb Size", 30.0, 0.0, 60.0, rvb + ".size"),
        _fx("Reverb", "Reverb Predelay", 20.0, 0.0, 500.0, rvb + ".predelay", unit="ms"),
        _fx("Reverb", "Reverb Late", 0.8, 0.0, 1.0, rvb + ".position"),
        _fx("Reverb", "Reverb Spread", 0.15, -1.0, 1.0, rvb + ".spread"),
        _fx("Reverb", "Reverb Lowpass", 10000.0, 20.0, 20000.0, rvb + ".lowpass", unit="Hz"),
        _fx("Reverb", "Reverb Hi Damp", 6.0, 0.0, 60.0, rvb + ".highdamp", unit="dB"),
        _fx("Reverb", "Reverb Lo Damp", 0.0, 0.0, 60.0, rvb + ".lowdamp", unit="dB"),
        _fx("Reverb", "Reverb Mod Rate", 0.2, 0.001, 20.0, rvb + ".modfreq", unit="Hz"),
        _fx("Reverb", "Reverb Spin", 1.0, 0.0, 20.0, rvb + ".spin"),
        _fx("Reverb", "Reverb Wander", 0.25, 0.0, 20.0, rvb + ".wander"),
    ]
    return out


FX_CONTROLS = _fx_controls()

_controls = None


def sound_controls():
    """The generated control list (the SynthDef's): [{name, key, sc, def, min, max, mode, ...}]."""
    with open(DATA) as f:
        text = f.read()
    m = re.search(r'controls\s*=\s*R"PCBETA\((.*?)\)PCBETA"', text, re.S)
    if not m:
        raise RuntimeError("no control list in " + DATA + ": run tools/polycombbeta/gen_controls.py")
    return json.loads(m.group(1))


def legacy_pitch_controls():
    """The older pitch controls (Tonal Mode, Mapping, Sequence ..., Global Pitch Knob): no longer the node's, but what an
    older sound's keys mean and their defaults (the node migrates them into its pitch map: scPolycombBetaPitch.h)."""
    with open(DATA) as f:
        text = f.read()
    m = re.search(r'legacyPitch\s*=\s*R"PCBETA\((.*?)\)PCBETA"', text, re.S)
    return json.loads(m.group(1)) if m else []


def legacy_lfo_controls():
    """The ensemble's own LFO controls and amounts (LFO 1 / 2, Mono LFO 1 / 2, ... Shares): no longer the node's since
    2026-12-25, but what an older sound's keys mean and their defaults (the node turns them into its shared modulation:
    scPolycombBetaBox.h migrateLfos, lfobanks.py)."""
    with open(DATA) as f:
        text = f.read()
    m = re.search(r'legacyLfo\s*=\s*R"PCBETA\((.*?)\)PCBETA"', text, re.S)
    return json.loads(m.group(1)) if m else []


def controls():
    """Every control a slot may hold: the SynthDef's (generated), then the node's
    effect controls (FX_CONTROLS, marked "fx": True)."""
    global _controls
    if _controls is None:
        sound = sound_controls()
        taken = {c["key"] for c in sound}
        shared = sorted(c["key"] for c in FX_CONTROLS if c["key"] in taken)
        if shared:
            raise RuntimeError("SynthDef controls named like the node's effect controls: " + ", ".join(shared))
        _controls = sound + FX_CONTROLS
    return _controls


def control_of(name):
    """A control by its SynthDef control name ("combmix"); an effect control by
    its key ("Echo_Beats"), display name ("Echo Beats") or "<SynthDef>.<control>"
    where that names one control ("mixerProRvb.decay")."""
    for c in controls():
        if not c.get("fx") and c["sc"] == name:
            return c
    for c in FX_CONTROLS:
        if name in (c["key"], c["name"]):
            return c
    found = [c for c in FX_CONTROLS if c["sc"] == name]
    if len(found) == 1:
        return found[0]
    if found:
        raise KeyError("%s is where several effect controls go (%s): name one by its key"
                       % (name, ", ".join(c["key"] for c in found)))
    raise KeyError("no control \\%s: not in the SynthDef (run gen_controls.py if the .scd changed) nor an effect control" % name)


def key_of(name):
    """The key the node saves a control under: key_of("combmix") -> "Comb_Mix",
    key_of("mixerProRvb.decay") -> "Reverb_Decay", key_of("Echo_Beats") -> "Echo_Beats"."""
    return control_of(name)["key"]


def defaults():
    """Every control at its default, by key (what a slot's missing keys mean)."""
    return {c["key"]: c["def"] for c in controls()}


def map_fields():
    """The pitch map's parameters (scPolycombBetaPitch.h fields(), via pitchdesign/mapbanks.py): {key: (kind, min, max)},
    kind 0 float, 1 int, 2 bool; and the marker key a slot with them carries"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "pitchdesign"))
    import mapbanks
    return {k: (kind, lo, hi) for k, kind, lo, hi, _ in mapbanks.fields()}, mapbanks.MARKER


# the pitch map's keys retired on 2026-12-26 (never read by the SynthDef): write_bank drops them, check_bank reports them
RETIRED_MAP_KEYS = ('Osc_Map_Key_Start', 'Comb_Map_Tr_Random', 'Comb_Map_Tr_Q', 'Comb_Map_Tr_Clock')


def map_vectors():
    """the pitch map's Custom lists (24 values each): {key: (min, max)}"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "pitchdesign"))
    import mapbanks
    return {k: (lo, hi) for k, lo, hi in mapbanks.vector_fields()}


def _sound(slot, index, problems):
    by_key = {c["key"]: c for c in controls()}
    pitch_map, marker = map_fields()
    vectors = map_vectors()
    out = {"name": str(slot.get("name") or "Snapshot %d" % (index + 1))}
    for key, value in (slot.get("controls") or {}).items():
        if key in NODE_KEYS:
            out[key] = NODE_KEYS[key](value)
            continue
        if key.startswith(MOD_PREFIX):
            out[key] = value
            continue
        if key == marker:
            out[key] = int(value)
            continue
        if key == TABLE_NAMES:    # the names of the tables picked from the global scale / chord bank (labels only)
            out[key] = {str(k): str(v) for k, v in dict(value).items()}
            continue
        if key in vectors:        # a Custom list of the pitch map (the single law: 24 values)
            lo, hi = vectors[key]
            out[key] = [min(max(float(x), lo), hi) for x in list(value)[:24]] + [0.0] * max(0, 24 - len(list(value)))
            continue
        if key in RETIRED_MAP_KEYS:   # (a map key retired on 2026-12-26: the node ignores it)
            continue
        if key in pitch_map:      # a pitch map setting (since 2026-12-25)
            kind, lo, hi = pitch_map[key]
            if kind == 2: out[key] = bool(value)
            else:
                v = min(max(float(value), lo), hi)
                if v != float(value): problems.append("slot %d (%s): %s = %s outside %s .. %s" % (index + 1, out["name"], key, value, lo, hi))
                out[key] = int(round(v)) if kind == 1 else v
            continue
        c = by_key.get(key)
        if c is None:
            raise KeyError("slot %d (%s): '%s' is not a control key (use key_of(sc name))" % (index + 1, out["name"], key))
        if c["mode"] == "bool":
            # the node reads a JSON boolean and nothing else for these
            if not isinstance(value, (bool, int, float)):
                raise ValueError("slot %d (%s): %s must be true / false" % (index + 1, out["name"], key))
            out[key] = bool(value)
            continue
        if isinstance(value, bool) or not isinstance(value, (int, float)):
            raise ValueError("slot %d (%s): %s must be a number" % (index + 1, out["name"], key))
        if c["mode"] == "switch":
            value = int(round(value))
        if not (c["min"] <= value <= c["max"]):
            clamped = min(max(value, c["min"]), c["max"])
            problems.append("slot %d (%s): %s = %s outside %s .. %s, written as %s"
                            % (index + 1, out["name"], key, value, c["min"], c["max"], clamped))
            value = clamped
        out[key] = value
    if slot.get("importNote"):
        out["importNote"] = str(slot["importNote"])   # the Snapshot list's tooltip
    return out


def write_bank(name, slots, folder, complete=False):
    """Write <folder>/<name>.json, a bank the node lists by that name.

    slots: up to 128 of {"name": str, "controls": {control key: value}} (None:
    an empty slot); optional "importNote": a tooltip in the Snapshot list.
    A slot holds only what differs from the defaults: the node fills the rest
    (complete=True writes every control). "Tempo_Sync": False among a slot's
    controls makes it play at its own Tempo instead of the patch's (BANKS.md).
    The effect stages' controls go in by their keys ("Comp_On": True,
    "Echo_Beats": 0.75 ...: FX_CONTROLS); the stages are off unless a slot
    turns them on. Values outside a control's range are clamped and reported.
    Returns (path, problems).
    """
    name = str(name).strip()
    if not name or os.path.basename(name) != name or "\\" in name or name in (".", ".."):
        raise ValueError("a bank name without folders")
    if name.lower().endswith(".json"):
        name = name[:-5]
    if name.lower() in RESERVED:
        raise ValueError("'%s' is reserved" % name)
    if len(slots) > SLOTS:
        raise ValueError("a bank holds %d snapshots at most (%d given)" % (SLOTS, len(slots)))
    problems, written = [], []
    for index, slot in enumerate(slots):
        if slot is None:
            written.append(None)
            continue
        sound = _sound(slot, index, problems)
        if complete:
            for key, value in defaults().items():
                sound.setdefault(key, value)
        written.append(sound)
    while written and written[-1] is None:
        written.pop()
    bank = {"snapshotBank": 1, "active": -1, "slots": written}
    os.makedirs(folder, exist_ok=True)
    path = os.path.join(folder, name + ".json")
    temporary = path + ".tmp"
    with open(temporary, "w") as f:
        json.dump(bank, f, indent=4)
        f.write("\n")
    os.replace(temporary, path)
    return path, problems


def check_bank(path):
    """Problems of a bank file as the node would read it (empty: fine)."""
    problems = []
    with open(path) as f:
        bank = json.load(f)
    slots = bank.get("slots") if isinstance(bank, dict) else None
    if not isinstance(slots, list):
        return ["no \"slots\" array"]
    if len(slots) > SLOTS:
        problems.append("%d slots: the node reads the first %d" % (len(slots), SLOTS))
    by_key = {c["key"]: c for c in controls()}
    pitch_map, marker = map_fields()
    vectors = map_vectors()
    for index, slot in enumerate(slots[:SLOTS]):
        if slot is None:
            continue
        if not isinstance(slot, dict):
            problems.append("slot %d is not an object (skipped by the node)" % (index + 1))
            continue
        if not isinstance(slot.get("name"), str):
            problems.append("slot %d has no name" % (index + 1))
        for key, value in slot.items():
            if key in ("name", "importNote", "_morphAudio") or key in NODE_KEYS or key.startswith(MOD_PREFIX) or key.startswith("@"):
                continue
            if key == LFO_MARKER:
                if value != 2 or isinstance(value, bool):
                    problems.append("slot %d: %s = %s (2 expected)" % (index + 1, key, value))
                continue
            if key == marker:
                if not isinstance(value, int) or isinstance(value, bool):
                    problems.append("slot %d: %s = %s is not a whole number" % (index + 1, key, value))
                elif value != 2:
                    problems.append("slot %d: %s = %s: saved before the single law (the node migrates it when it loads)" % (index + 1, key, value))
                continue
            if key in vectors:        # a Custom list: 24 numbers in range
                lo, hi = vectors[key]
                if not isinstance(value, list) or len(value) != 24 or not all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in value):
                    problems.append("slot %d: %s is not a list of 24 numbers" % (index + 1, key))
                elif not all(lo <= x <= hi for x in value):
                    problems.append("slot %d: %s has values outside %s .. %s" % (index + 1, key, lo, hi))
                continue
            if key == TABLE_NAMES:    # {table prefix: name}: the label of a table picked from the global bank
                if not isinstance(value, dict) or not all(isinstance(v, str) for v in value.values()):
                    problems.append("slot %d: %s is not an object of names" % (index + 1, key))
                continue
            if key in pitch_map:      # a pitch map setting (since 2026-12-25): the node reads booleans as JSON booleans
                kind, lo, hi = pitch_map[key]
                if kind == 2:
                    if not isinstance(value, bool):
                        problems.append("slot %d: %s = %s is not true / false" % (index + 1, key, value))
                elif isinstance(value, bool) or not isinstance(value, (int, float)):
                    problems.append("slot %d: %s = %s is not a number" % (index + 1, key, value))
                elif not (lo <= value <= hi):
                    problems.append("slot %d: %s = %s outside %s .. %s" % (index + 1, key, value, lo, hi))
                continue
            if key in RETIRED_MAP_KEYS:
                problems.append("slot %d: %s is no longer a parameter (ignored by the node)" % (index + 1, key))
                continue
            c = by_key.get(key)
            if c is None:
                # the shared modulation's own parameters (LFO1_..., Env1_...) are fine; others are ignored by the node
                if not re.match(r"^(LFO|Env|Ext)_?\d", key):
                    problems.append("slot %d: unknown key %s (ignored by the node)" % (index + 1, key))
            elif c["mode"] == "bool":
                if not isinstance(value, bool):
                    problems.append("slot %d: %s = %s is not true / false (ignored by the node)" % (index + 1, key, value))
            elif isinstance(value, (int, float)) and not (c["min"] <= value <= c["max"]):
                problems.append("slot %d: %s = %s outside %s .. %s" % (index + 1, key, value, c["min"], c["max"]))
    return problems


def check_node():
    """FX_CONTROLS against the node's source (the literal .set("Name", default, min, max)
    lines of scPolycombBetaBoxFx.inl; the EQ bands are built in a loop there and
    are only counted). Returns the differences (empty: the same)."""
    with open(FX_SOURCE) as f:
        text = f.read()
    number = r"(-?[0-9.]+)f?"
    found = {}
    for m in re.finditer(r'\.set\("([^"]+)",\s*(true|false|' + number[1:-3] + r')f?(?:,\s*' + number + r',\s*' + number + r')?\)', text):
        name, default = m.group(1), m.group(2)
        found[name] = (default, m.group(3), m.group(4))
    problems = []
    listed = {c["name"]: c for c in FX_CONTROLS}
    for name, (default, lo, hi) in found.items():
        c = listed.get(name)
        if c is None:
            problems.append("%s: in the node, not in FX_CONTROLS" % name)
        elif default in ("true", "false"):
            if c["mode"] != "bool" or c["def"] != (default == "true"):
                problems.append("%s: the node has %s" % (name, default))
        elif (float(default), float(lo), float(hi)) != (float(c["def"]), float(c["min"]), float(c["max"])):
            problems.append("%s: the node has %s, %s .. %s; FX_CONTROLS %s, %s .. %s"
                            % (name, default, lo, hi, c["def"], c["min"], c["max"]))
    eq_bands = [c["name"] for c in FX_CONTROLS if c["group"] == "EQ" and c["name"] != "EQ On"]
    for name in listed:
        if name not in found and name not in eq_bands:
            problems.append("%s: in FX_CONTROLS, not in the node" % name)
    if len(eq_bands) != 15 or 'std::string("EQ ")' not in text:
        problems.append("the EQ bands: 15 expected (5 x gain, Freq, Slope / Q)")
    return problems


if __name__ == "__main__":
    if "--keys" in sys.argv:
        for c in controls():
            extra = "  " + ":".join(c["options"]) if "options" in c else ""
            if c["mode"] == "bool":
                print("%-22s %-22s %10s .. %-8s default %s" % (c["sc"], c["key"], "false", "true", str(c["def"]).lower()))
            else:
                width = 22 if c.get("fx") else 14
                print("%-*s %-22s %10g .. %-8g default %g%s" % (width, c["sc"], c["key"], c["min"], c["max"], c["def"], extra))
    elif "--check-node" in sys.argv:
        found = check_node()
        print("\n".join(found) if found else "ok: %d effect controls, as the node has them" % len(FX_CONTROLS))
        sys.exit(1 if found else 0)
    elif "--check" in sys.argv and len(sys.argv) > sys.argv.index("--check") + 1:
        found = check_bank(sys.argv[sys.argv.index("--check") + 1])
        print("\n".join(found) if found else "ok")
        sys.exit(1 if found else 0)
    else:
        print(__doc__)
