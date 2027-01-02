#!/usr/bin/env python3
"""Old presets whose sequencing nodes work differently since:

- Probabilistic Step Sequencer: until 2025-10-25 each step was a short pulse, now
  Output is held for the step, so active steps in a row strike once. "Pulse" on.
- Noise, in pulseHole and emptySet, where Scale is under 1 with a Seed per voice:
  until 2026-10-18 Seed was multiplied by Scale, which kept the voices close to
  each other. The Seed cable goes through a product by Scale.

Presets saved by the user after the change keep what they have (ESPECTRES,
MAGBA). Usage: repair_legacy_nodes.py DATA_DIR [--dry-run]
Backups: DATA_DIR/_backups/legacy_nodes_2027-01-02/. A second run finds nothing."""
import json, os, shutil, sys

SKIP = ("Presets_backup", "_backups", "_OLD", "UPGRADED_PRESETS", "Supercollider", "ZZ_CLAUDE_TMP", "ESPECTRES", "MAGBA", "CHANNEL_TRACKS")


def load(p):
    with open(p, encoding="utf-8") as f: return json.load(f) or {}


def main():
    dry, data = "--dry-run" in sys.argv, os.path.abspath([a for a in sys.argv[1:] if a[0] != "-"][0])
    done = {"Pulse": 0, "Noise": 0}
    def save(p, j):
        q = os.path.join(data, "_backups/legacy_nodes_2027-01-02", os.path.relpath(p, data))
        if os.path.exists(p) and not os.path.exists(q): os.makedirs(os.path.dirname(q), exist_ok=True); shutil.copy2(p, q)
        with open(p, "w", encoding="utf-8") as f: json.dump(j, f, indent=4, ensure_ascii=False); f.write("\n")
    for root in ("Presets", "Macros"):
        for d, dirs, files in os.walk(os.path.join(data, root)):
            dirs[:] = [x for x in dirs if not any(s in x for s in SKIP)]
            if "modules.json" not in files: continue
            m = load(os.path.join(d, "modules.json")); rel = os.path.relpath(d, data)
            for i in m.get("Probabilistic Step Sequencer") or {}:
                p = os.path.join(d, "Probabilistic_Step_Sequencer_%d.json" % int(i))
                j = load(p) if os.path.exists(p) else None
                if j is None or "Pulse" in j: continue
                j["Pulse"] = "1"; done["Pulse"] += 1; print("Pulse ", rel, os.path.basename(p))
                if not dry: save(p, dict(sorted(j.items())))
            if not (rel.endswith(("47--pulseHole", "29--emptySet", "1--PULSEHOLE", "3--EMPTYSET"))): continue
            c = load(os.path.join(d, "connections.json")); changed = False
            for i in m.get("Noise") or {}:
                node = "Noise_%d" % int(i)
                if not os.path.exists(os.path.join(d, node + ".json")): continue
                scale = float(load(os.path.join(d, node + ".json")).get("Scale", 1))
                src = [(a, o) for a, x in c.items() for o, w in x.items() if "Seed" in (w.get(node) or {})]
                if not src or scale >= 1 or src[0][0].startswith("Vector_Item_Operations") and load(os.path.join(d, src[0][0] + ".json")).get("Seed_Times_Scale"): continue
                k = next(n for n in range(1, 999) if not os.path.exists(os.path.join(d, "Vector_Item_Operations_%d.json" % n)) and "%02d" % n not in m.get("Vector Item Operations", {}))
                h = "Vector_Item_Operations_%d" % k; a, o = src[0]
                del c[a][o][node]["Seed"]
                if not c[a][o][node]: del c[a][o][node]
                c[a][o][h] = {"Input.1": None}; c[h] = {"Output": {node: {"Seed": None}}}
                x, y = m["Noise"][i]; m.setdefault("Vector Item Operations", {})["%02d" % k] = [x - 210.0, y - 60.0]
                done["Noise"] += 1; changed = True; print("Noise ", rel, node, "Seed x", round(scale, 4))
                if not dry: save(os.path.join(d, h + ".json"), {"Input_1": 0.0, "Input_2": scale, "Op_": "2", "Output": 0.0, "Seed_Times_Scale": True, "Trig_In": "0", "expanded": False})
            if changed and not dry: save(os.path.join(d, "connections.json"), c); save(os.path.join(d, "modules.json"), m)
    print(done, "(dry run)" if dry else "")


main()
