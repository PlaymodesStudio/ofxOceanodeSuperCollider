#!/usr/bin/env python3
"""Move presets from the fixed-size synths to the ones that take their size as a variable.

2026-12-15. Each old synth is the new one at one size: the node is renamed and its size goes into the
node's own file as the variable ("Bands": "256"), where N Chan already is. Every other value, cable and
position stays.

  BandPassBank256, BandPassBank1024              -> BandPassBank            Bands
  MonoBandPassBank6 ... MonoBandPassBank1200_    -> MonoBandPassBank        Bands
  MonoBandPassBank128PanX, 256PanX               -> MonoBandPassBankPanX    Bands
  Additive32_ ... Additive1200_                  -> AdditiveBank            Partials
  CustomResonator_8_, _16_, _32_                 -> CustomResonator         Partials
  CustomResonator_128                            -> CustomResonatorFreqs    Partials
  CustomResonator256_, 512_                      -> CustomResonatorPan      Partials
  Cymbal                                         -> CymbalBank              Resonators 100
  CymbalResonator                                -> CymbalResonatorBank     Resonators 100
  spectralPanner32                               -> spectralPanner          Bands 32
  SlinkFilter                                    -> SlinkFilterBank         Bands 32

Each pair was rendered in scsynth -N from OceanAudio's installed build of the old synth and a build of
the new one at that size: the samples are the same. Not moved, because their installed builds (2025) are
older than changes in the prelude and the new synth does not sound the same: BandPassBank32 / 64 / 128,
MultibandPanaz. CustomResonator_64_ has no new synth (a curve on its levels and send).

Presets store a node by its name:
  modules.json                "SC MonoBandPassBank256*": {"01": [x, y]}
  connections.json and others "SC_MonoBandPassBank256*_1"
  SC_MonoBandPassBank256*_1.json    the node's own values
Two old synths of one family in the same preset (MonoBandPassBank64 number 1 and MonoBandPassBank256
number 1) would both become MonoBandPassBank number 1: the second gets the next free number, everywhere.

Finds every preset and reusable macro under the data folders given (or every apps/Playmodes/*/bin/data),
copies each folder it changes to <data>/Presets_backup_VariableSize/<its path> first. Running it twice is
harmless. The app needs the new synths installed (Sync with SynthDefs Git) to open a migrated preset.

  tools/migrate_variable_size_synths.py [data folder ...] [--dry-run]
"""
import glob
import json
import os
import re
import shutil
import sys

# old name: (new name, variable, value)
MAP = {}
for size in (256, 1024):
    MAP["BandPassBank%d" % size] = ("BandPassBank", "Bands", size)
for old, size in (("6", 6), ("21", 21), ("64", 64), ("128", 128), ("256", 256), ("1080", 1080), ("1200_", 1200)):
    MAP["MonoBandPassBank" + old] = ("MonoBandPassBank", "Bands", size)
for size in (128, 256):
    MAP["MonoBandPassBank%dPanX" % size] = ("MonoBandPassBankPanX", "Bands", size)
for size in (32, 64, 128, 256, 512, 1080, 1200):
    MAP["Additive%d_" % size] = ("AdditiveBank", "Partials", size)
for size in (8, 16, 32):
    MAP["CustomResonator_%d_" % size] = ("CustomResonator", "Partials", size)
MAP["CustomResonator_128"] = ("CustomResonatorFreqs", "Partials", 128)
for size in (256, 512):
    MAP["CustomResonator%d_" % size] = ("CustomResonatorPan", "Partials", size)
MAP["Cymbal"] = ("CymbalBank", "Resonators", 100)
MAP["CymbalResonator"] = ("CymbalResonatorBank", "Resonators", 100)
MAP["spectralPanner32"] = ("spectralPanner", "Bands", 32)
MAP["SlinkFilter"] = ("SlinkFilterBank", "Bands", 32)

BACKUP = "Presets_backup_VariableSize"
MODULE = re.compile(r"^SC (.+?)(\*?)$")


def node_ids(modules, key):
    """The numbers of the nodes of one model: {int: the key as written}."""
    return {int(k): k for k in modules.get(key, {})}


def plan(folder):
    """What changes in one preset folder: None, or (new modules.json, {old id text: new id text},
    {old node file: (new node file, variable, value)}, moved nodes)."""
    path = os.path.join(folder, "modules.json")
    try:
        with open(path, encoding="utf-8") as fh:
            modules = json.load(fh)
    except (OSError, ValueError, UnicodeDecodeError):
        return None
    if not isinstance(modules, dict):
        return None
    moves = []   # (old model key, new model key, old number, new number, key text, value)
    taken = {}   # new model key -> numbers in use
    for key in list(modules):
        match = MODULE.match(key)
        if not match or match.group(1) not in MAP or not isinstance(modules[key], dict):
            continue
        new, variable, value = MAP[match.group(1)]
        star = match.group(2)
        target = "SC " + new + star
        used = taken.setdefault(target, set(node_ids(modules, target)))
        for number, text in sorted(node_ids(modules, key).items()):
            free = number
            while free in used:
                free += 1
            used.add(free)
            moves.append((key, target, number, free, text, modules[key][text], match.group(1), new, star, variable, value))
    if not moves:
        return None
    ids, files = {}, {}
    for key, target, number, free, text, position, old, new, star, variable, value in moves:
        entry = modules.setdefault(target, {})
        # the number written as the old one was ("01" stays two digits)
        entry[str(free).zfill(len(text)) if text.isdigit() else str(free)] = position
        del modules[key][text]
        ids["SC_%s%s_%d" % (old, star, number)] = "SC_%s%s_%d" % (new, star, free)
        files["SC_%s%s_%d.json" % (old, star, number)] = ("SC_%s%s_%d.json" % (new, star, free), variable, value)
    for key in [k for k in modules if MODULE.match(k) and MODULE.match(k).group(1) in MAP and not modules[k]]:
        del modules[key]
    return modules, ids, files, moves


def rewrite_ids(text, ids):
    # longest first, and never inside a longer id (SC_X*_1 is not part of SC_X*_12)
    for old in sorted(ids, key=len, reverse=True):
        text = re.sub(r"(?<![A-Za-z0-9])" + re.escape(old) + r"(?![0-9])", lambda m, new=ids[old]: "\0" + new, text)
    return text.replace("\0", "")


def migrate(data, dry):
    folders = nodes = renumbered = 0
    counts = {}
    roots = [os.path.join(data, name) for name in ("Presets", "Macros")]
    for root, dirs, files in (entry for tree in roots if os.path.isdir(tree) for entry in os.walk(tree)):
        if "backup" in root.lower():
            dirs[:] = []
            continue
        if "modules.json" not in files:
            continue
        planned = plan(root)
        if planned is None:
            continue
        modules, ids, node_files, moves = planned
        # Everything is worked out before anything is written
        contents = {"modules.json": json.dumps(modules, indent=4) + "\n"}
        renames = {}
        for filename in sorted(files):
            path = os.path.join(root, filename)
            if not filename.endswith(".json") or filename == "modules.json":
                continue
            with open(path, encoding="utf-8") as fh:
                original = fh.read()
            updated = rewrite_ids(original, ids)
            if filename in node_files:
                target, variable, value = node_files[filename]
                if os.path.exists(os.path.join(root, target)):
                    raise ValueError("node file already there: " + os.path.join(root, target))
                values = json.loads(updated)
                if not isinstance(values, dict):
                    raise ValueError("unexpected node file: " + path)
                values[variable] = str(value)   # as N_Chan is stored
                updated = json.dumps(values, indent=4)
                renames[filename] = target
            if updated != original:
                contents[filename] = updated
        missing = [f for f in node_files if f not in files]
        folders += 1
        nodes += len(moves)
        renumbered += sum(1 for m in moves if m[2] != m[3])
        for m in moves:
            counts[m[6]] = counts.get(m[6], 0) + 1
        print(("would migrate " if dry else "migrating ") + root
              + ("  (no file for " + ", ".join(missing) + ": the node takes the size from here on)" if missing else ""))
        if dry:
            continue
        backup = os.path.join(data, BACKUP, os.path.relpath(root, data))
        if not os.path.exists(backup):
            os.makedirs(os.path.dirname(backup), exist_ok=True)
            shutil.copytree(root, backup, ignore=lambda d, names: [n for n in names if os.path.isdir(os.path.join(d, n))])
        for filename, text in contents.items():
            with open(os.path.join(root, filename), "w", encoding="utf-8") as fh:
                fh.write(text)
        for filename, target in renames.items():
            os.rename(os.path.join(root, filename), os.path.join(root, target))
    return folders, nodes, renumbered, counts


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    dry = "--dry-run" in sys.argv
    here = os.path.dirname(os.path.abspath(__file__))
    datas = args or sorted(glob.glob(os.path.join(here, "..", "..", "..", "apps", "Playmodes", "*", "bin", "data")))
    total = {}
    for data in datas:
        data = os.path.abspath(data)
        folders, nodes, renumbered, counts = migrate(data, dry)
        if folders:
            print("%s: %d folders, %d nodes%s" % (data, folders, nodes, ", %d given a new number" % renumbered if renumbered else ""))
        for name, count in counts.items():
            total[name] = total.get(name, 0) + count
    for name in sorted(total):
        print("  %-26s %4d  -> %s %s %s" % ((name, total[name]) + MAP[name]))
    print(("Would migrate" if dry else "Migrated") + " %d nodes." % sum(total.values()))


if __name__ == "__main__":
    main()
