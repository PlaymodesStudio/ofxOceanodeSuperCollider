#!/usr/bin/env python3
"""Campaneitor and XPanAzLegacy, kept only for converted presets, become today's
Panner and XPanAz. Same sound, sample for sample:

- Campaneitor folds its channels into rows of 2 x speakers and spreads each row
  with PanX over fixed positions at level / sqrt(places in a row): a Panner whose Position
  lists those places for every channel, with Level scaled.
- XPanAzLegacy is XPanAz at Position x / 2 and Rotation 0.4188.
- PanAzDoppler takes its speakers as a variable since 2027-01-01: a node saved
  before gets as many speakers as channels, and one of 6 channels the law and
  the angle of legacy panazdoppler6 (its old build, unlike the one of 13).

A cable into Level goes through a x1/sqrt(places) Vector Item Operations node.
Usage: repair_legacy_panners.py DATA_DIR [--dry-run]
Backups: DATA_DIR/_backups/legacy_panners_2027-01-01/. A second run finds nothing."""
import json, os, shutil, sys

SKIP = ("Presets_backup", "CONVERTED", "_backups", "_OLD", "UPGRADED_PRESETS", "Supercollider", "ZZ_CLAUDE_TMP")
BACKUP = "_backups/legacy_panners_2027-01-01"


def load(p):
    with open(p, encoding="utf-8") as f: return json.load(f)


def resamp(a, b, n): return [a + (b - a) * i / (n - 1) for i in range(n)]


def places(n, speakers):
    columns = speakers * 2
    rows = max(1, n // columns)
    row = [0.0] + resamp(0, 5.5 / 12, 12) + resamp(6.5 / 12, 1, 12) + [1.0] if speakers == 13 else [0.0] + resamp(0, 1, columns - 1)
    return (row * rows)[:n], columns


def repair(data, dry=False, backups=True):
    """Every preset under data; backups=False makes no backups (the converter works on copies)."""
    done, odd = 0, []
    def backup(p):
        if not backups: return
        q = os.path.join(data, BACKUP, os.path.relpath(p, data))
        if not os.path.exists(q): os.makedirs(os.path.dirname(q), exist_ok=True); shutil.copy2(p, q)
    def write(p, j):
        with open(p, "w", encoding="utf-8") as f: json.dump(j, f, indent=4, ensure_ascii=False); f.write("\n")
    for d, dirs, files in os.walk(data):
        dirs[:] = [x for x in dirs if not any(s in x for s in SKIP)]
        for f in sorted(files):
            if f.startswith(("SC_PanAzDoppler*_", "SC_PanAzDopplerComplex*_")) and f.endswith(".json"):
                p = os.path.join(d, f); j = load(p)
                if "NumSpeakers" in j: continue
                n = int(j.get("N_Chan", 1)); j["NumSpeakers"] = str(n)
                if n == 6 and not f.startswith("SC_PanAzDopplerComplex"): j.update(Law=1, Falloff=40 ** -0.5, Angle=2.0)
                print("%-16s %d speakers  %s" % (f.split("*")[0][3:], n, os.path.relpath(p, data)))
                done += 1
                if not dry: backup(p); write(p, dict(sorted(j.items())))
                continue
            kind = next((k for k in ("Campaneitor", "XPanAzLegacy") if f.startswith("SC_%s*_" % k) and f.endswith(".json")), None)
            if not kind: continue
            rel, j, old = os.path.relpath(os.path.join(d, f), data), load(os.path.join(d, f)), f[:-5]
            new_model = "Panner" if kind == "Campaneitor" else "XPanAz"
            m, c = load(os.path.join(d, "modules.json")), load(os.path.join(d, "connections.json"))
            k = next(i for i in range(1, 999) if not os.path.exists(os.path.join(d, "SC_%s*_%d.json" % (new_model, i))))
            new = "SC_%s*_%d" % (new_model, k)
            n, sp = int(j["N_Chan"]), int(j["NumSpeakers"])
            into = {p for outs in c.values() for w in outs.values() for p in w.get(old, {})}
            out = {"N_Chan": str(n), "NumSpeakers": str(sp), "Width": j.get("Width", 2.0), "expanded": j.get("expanded", True)}
            if kind == "Campaneitor":
                pos, columns = places(n, sp)
                out.update(Position=pos, Level=float(j.get("Level", 1.0)) * columns ** -0.5)
                # (Spread, Position, Center, Orientation did nothing.)
                allowed = {"In", "Level", "Width", "Spread", "Position", "Center", "Orientation"}
            else:
                x = j.get("X", 0.5)
                out.update(Position=[v / 2 for v in x] if isinstance(x, list) else x / 2, Level=1.0, Rotation=0.4188)
                allowed = {"In", "Width", "X"}
            if into - allowed or (kind == "Campaneitor" and n % (sp * 2)):
                odd.append((rel, sorted(into), n, sp)); continue
            dead = {"Spread", "Position", "Center", "Orientation"} if kind == "Campaneitor" else set()
            helper = None
            scaled, target, factor = ("Level", "Level", columns ** -0.5) if kind == "Campaneitor" else ("X", "Position", 0.5)
            if scaled in into:
                h = next(i for i in range(1, 999) if not os.path.exists(os.path.join(d, "Vector_Item_Operations_%d.json" % i)))
                helper = "Vector_Item_Operations_%d" % h
            xy = m["SC %s*" % kind].pop("%02d" % int(old.rsplit("_", 1)[1]))
            if not m["SC %s*" % kind]: del m["SC %s*" % kind]
            m.setdefault("SC %s*" % new_model, {})["%02d" % k] = xy
            if helper: m.setdefault("Vector Item Operations", {})["%02d" % h] = [xy[0] - 210.0, xy[1] - 60.0]
            r = {}
            for a, outs in c.items():
                no = {}
                for o, w in outs.items():
                    nw = {}
                    for b, ins in w.items():
                        if b != old: nw[b] = ins; continue
                        keep = {p: v for p, v in ins.items() if p not in dead}
                        if helper and scaled in keep: del keep[scaled]; nw[helper] = {"Input.1": None}
                        if keep: nw[new] = keep
                    if nw: no[o] = nw
                if no: r[new if a == old else a] = no
            if helper: r[helper] = {"Output": {new: {target: None}}}
            done += 1
            print("%-16s -> %-8s %s%s" % (kind, new_model, rel, "  (%s cabled)" % scaled if helper else ""))
            if dry: continue
            for x in (f, "modules.json", "connections.json"): backup(os.path.join(d, x))
            write(os.path.join(d, new + ".json"), dict(sorted(out.items())))
            if helper: write(os.path.join(d, helper + ".json"), {"Input_1": 1.0, "Input_2": factor, "Op_": "2", "Output": 0.0, "Trig_In": "0", "expanded": False})
            write(os.path.join(d, "modules.json"), m); write(os.path.join(d, "connections.json"), r); os.remove(os.path.join(d, f))
            for g in ("custom_guis.json", "midi.json", "timeline.json"):
                if os.path.exists(os.path.join(d, g)) and old in open(os.path.join(d, g), encoding="utf-8").read(): print("   NOTE: %s names it" % g)
    print("%d converted%s; %d left alone" % (done, " (dry run)" if dry else "", len(odd)))
    for o in odd: print("  LEFT:", *o)


if __name__ == "__main__":
    repair(os.path.abspath([a for a in sys.argv[1:] if a[0] != "-"][0]), "--dry-run" in sys.argv)
