#!/usr/bin/env python3
"""Retire the channel/variable builds of ~synthCreator SynthDefs that nothing uses.

    tools/synthdef_prune/prune_unused_builds.py <data folder> [--only NAME ...] [--scan DIR ...] [--apply]

Every server loads every build under <data>/Supercollider/Synthdefs, so a
folder of builds compiled as full grids (DBAP: every channel count x 32
speaker counts; XPanAz up to 80 x 32) costs gigabytes of RAM per server for
builds no preset asks for. This moves such builds to
<data>/Supercollider/_retired_synthdefs/<same path>, the folder the sync
retires into, from where they can be put back.

Kept:
  - everything under Synthdefs/Defaults (C++ nodes and Boxes ask for those by name)
  - folders without a <Name>.txarcmeta (not a ~synthCreator synth, e.g. BeatRepeatPro)
  - the metadata build <Name>.scsyndef and every build of 1 or 2 channels
  - every build a node uses: SC_<Name>*_<id>.json files under the data folder,
    under the macro folders their MacroPath points to, and under --scan folders
    (N_Chan and the synth's variables, 1 when not saved, as the node does)

A build retired by mistake is compiled again on demand, from the current
source, when a node asks for it.

--only limits it to the named synths (repeat it). Use it: presets often point
at macros of other projects that are not on this disk, whose nodes cannot be
read, so pruning everything could retire builds a show still needs.

Without --apply it only reports.
"""

import json
import os
import re
import shutil
import sys
from collections import defaultdict

NODE_FILE = re.compile(r"^SC_(.+)\*_\d+\.json$")


def variable_names(txarcmeta):
    """The synth's variable names, in order, from its archived description."""
    text = open(txarcmeta, encoding="utf-8", errors="ignore").read()
    start = text.find("o = [")
    end = text.find("];", start)
    if start < 0 or end < 0:
        return []
    tokens = re.findall(r'"((?:[^"\\]|\\.)*)"|([A-Za-z_][\w.]*(?:\(\d+\))?)|(-?\d+(?:\.\d+)?)', text[start + 5:end])
    objects = [t[0] if t[0] or (not t[1] and not t[2]) else (t[1] or t[2]) for t in tokens]
    found = re.search(r"'variables',\s*o\[(\d+)\]", text)
    if not found:
        return []
    index = int(found.group(1))
    if index >= len(objects):
        return []
    value = objects[index]
    return [v for v in value.split(":") if v] if value else []


def resolve_macro(path, data, home):
    """MacroPath values are relative to the app's data folder, which may not be this one."""
    candidates = [os.path.normpath(os.path.join(data, path))]
    rest = re.sub(r"^(\.\./)+", "", path)
    candidates.append(os.path.join(home, rest))
    for c in candidates:
        if os.path.isdir(c):
            return c
    return None


def collect_uses(roots, data, synthdefs_dir):
    uses = defaultdict(list)          # name -> [node json dicts]
    seen = set()
    pending = list(roots)
    home = os.path.expanduser("~")
    unresolved = set()
    while pending:
        root = os.path.realpath(pending.pop())
        if root in seen or not os.path.isdir(root):
            continue
        seen.add(root)
        for folder, dirs, files in os.walk(root):
            if os.path.realpath(folder).startswith(os.path.realpath(synthdefs_dir) + os.sep) or \
               os.path.realpath(folder) == os.path.realpath(synthdefs_dir):
                dirs[:] = []
                continue
            dirs[:] = [d for d in dirs if d not in ("_retired_synthdefs",)]
            for name in files:
                if not name.endswith(".json"):
                    continue
                path = os.path.join(folder, name)
                match = NODE_FILE.match(name)
                if match:
                    try:
                        uses[match.group(1)].append(json.load(open(path, encoding="utf-8")))
                    except (ValueError, OSError):
                        uses[match.group(1)].append({})
                    continue
                if name.startswith("Macro_") or name == "modules.json":
                    try:
                        text = open(path, encoding="utf-8", errors="ignore").read()
                    except OSError:
                        continue
                    for macro in re.findall(r'"MacroPath"\s*:\s*"([^"]+)"', text):
                        target = resolve_macro(macro, data, home)
                        if target:
                            pending.append(target)
                        else:
                            unresolved.add(macro)
    return uses, seen, unresolved


def build_name(name, node, variables):
    def value(key):
        for k in (key, key.replace(" ", "_")):
            if k in node:
                try:
                    return int(float(node[k]))
                except (TypeError, ValueError):
                    return 1
        return 1
    return name + str(value("N_Chan")) + "".join("_" + str(value(v)) for v in variables) + ".scsyndef"


def main():
    args = sys.argv[1:]
    if not args or args[0].startswith("-"):
        sys.exit(__doc__)
    data = os.path.abspath(args[0])
    apply = "--apply" in args
    scans = [os.path.abspath(args[i + 1]) for i, a in enumerate(args) if a == "--scan" and i + 1 < len(args)]
    only = {args[i + 1] for i, a in enumerate(args) if a == "--only" and i + 1 < len(args)}
    synthdefs = os.path.join(data, "Supercollider", "Synthdefs")
    retired_root = os.path.join(data, "Supercollider", "_retired_synthdefs")
    if not os.path.isdir(synthdefs):
        sys.exit("no Supercollider/Synthdefs in " + data)

    uses, scanned, unresolved = collect_uses([data] + scans, data, synthdefs)

    report = []
    total_retire = 0
    for folder, dirs, files in os.walk(synthdefs):
        rel = os.path.relpath(folder, synthdefs)
        if rel == "Defaults" or rel.startswith("Defaults" + os.sep):
            dirs[:] = []
            continue
        metas = [f for f in files if f.endswith(".txarcmeta")]
        for meta in metas:
            name = meta[:-len(".txarcmeta")]
            if only and name not in only:
                continue
            variables = variable_names(os.path.join(folder, meta))
            pattern = re.compile(re.escape(name) + r"(\d+)((?:_\d+)*)\.scsyndef$")
            used = {build_name(name, node, variables) for node in uses.get(name, [])}
            retire, keep_size, retire_size = [], 0, 0
            for f in files:
                m = pattern.match(f)
                path = os.path.join(folder, f)
                size = os.path.getsize(path)
                if not m:
                    continue
                if int(m.group(1)) <= 2 or f in used:
                    keep_size += size
                    continue
                retire.append(f)
                retire_size += size
            if retire:
                report.append((retire_size, os.path.join(rel, name), len(retire), sorted(used)))
                total_retire += retire_size
                if apply:
                    for f in retire:
                        source = os.path.join(folder, f)
                        target = os.path.join(retired_root, rel, f)
                        os.makedirs(os.path.dirname(target), exist_ok=True)
                        if os.path.exists(target):
                            os.remove(target)
                        shutil.move(source, target)

    report.sort(reverse=True)
    for size, name, count, used in report:
        print(f"{size / 1048576:8.1f} MB  {count:5d} builds  {name}" + (f"   (kept, in use: {', '.join(used)})" if used else ""))
    print(f"\n{total_retire / 1048576:.1f} MB in {sum(r[2] for r in report)} builds of {len(report)} synths "
          + ("retired to " + retired_root if apply else "would be retired (dry run; --apply to move them)"))
    print(f"scanned {len(scanned)} folders for nodes")
    if unresolved:
        print(f"{len(unresolved)} MacroPath(s) not found (their nodes were not scanned):")
        for m in sorted(unresolved)[:20]:
            print("   ", m)


if __name__ == "__main__":
    main()
