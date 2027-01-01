#!/usr/bin/env python3
"""WoodBlock nodes after its fix of 2027-01-01 (its envelopes lost their decay and
12 to 25 dB; Ampmode Strike is the synth of 2022-24). Three kinds change:

- converted from legacy Woodblock13 (13 channels, no Mode saved): Strike, the
  legacy Amp (it had been raised x 8) and the low-pass that followed Pitch and
  Hollow, through a Formula node when either is cabled;
- converted from legacy WoodenBar13 (no Thickness either): the nearest WoodBlock;
- made with today's synth in Trigger mode: shorter and softer, as they sounded.

Usage: repair_woodblock.py DATA_DIR [--dry-run]
Backups: DATA_DIR/_backups/woodblock_2027-01-01/. A second run finds nothing."""
import json, math, os, shutil, sys

SKIP = ("Presets_backup", "CONVERTED", "_backups", "_OLD", "UPGRADED_PRESETS", "Supercollider", "ZZ_CLAUDE_TMP")
CUTOFF = "clamp(163.516*exp(%s*0.057762265)*(1-0.3*%s),20,20000)"


def load(p):
    with open(p, encoding="utf-8") as f: return json.load(f)


def main():
    dry, data = "--dry-run" in sys.argv, os.path.abspath([a for a in sys.argv[1:] if a[0] != "-"][0])
    done = 0
    def write(p, j):
        q = os.path.join(data, "_backups/woodblock_2027-01-01", os.path.relpath(p, data))
        if os.path.exists(p) and not os.path.exists(q): os.makedirs(os.path.dirname(q), exist_ok=True); shutil.copy2(p, q)
        with open(p, "w", encoding="utf-8") as f: json.dump(j, f, indent=4, ensure_ascii=False); f.write("\n")
    for d, dirs, files in os.walk(data):
        dirs[:] = [x for x in dirs if not any(s in x for s in SKIP)]
        for f in sorted(files):
            if not (f.startswith("SC_WoodBlock*_") and f.endswith(".json")): continue
            p, node = os.path.join(d, f), f[:-5]
            j = load(p)
            if "Ampmode" in j: continue
            scale = lambda key, default, k: [x * k for x in j[key]] if isinstance(j.get(key), list) else float(j.get(key, default)) * k
            formula = None
            if "Mode" in j:
                if j["Mode"] != 0: continue
                kind = "made with the faulty one"
                j.update(Amp=scale("Amp", 0.5, 0.6), Decay=scale("Decay", 1.0, 0.264), Ampmode=0)
            elif j.get("N_Chan") != "13": continue
            elif "Thickness" not in j:
                kind = "legacy WoodenBar13"
                j.update(Amp=scale("Amp", 0.95, 1.3 / 2.5), Pitch=float(j.get("Pitch", 60.0)) + 20.7, Decay=0.5, Hollow=0.0, Bright=0.95, Lpf=5000.0, Ampmode=1)
            else:
                kind = "legacy Woodblock13"
                j.update(Amp=scale("Amp", 4.0, 1 / 8), Ampmode=1)
                c = load(os.path.join(d, "connections.json"))
                routes = [(a, o, t) for a, outs in c.items() for o, w in outs.items() for t in w.get(node, {}) if t in ("Pitch", "Hollow")]
                pitch, hollow = j.get("Pitch", 48.0), j.get("Hollow", 0.97)
                if routes:
                    k = next(i for i in range(1, 999) if not os.path.exists(os.path.join(d, "Formula_%d.json" % i)))
                    formula = "Formula_%d" % k
                    names = [t for _, _, t in routes]
                    term = lambda t, v: "$%d" % (names.index(t) + 1) if t in names else "%.9g" % v
                    fj = {"Editor_Font_Size": "28", "Editor_Lines": "3", "Formula": CUTOFF % (term("Pitch", pitch), term("Hollow", hollow)), "Output": 0.0, "expanded": False}
                    fj.update({"$%d" % (i + 1): 0.0 for i in range(len(names))})
                    for i, (a, o, t) in enumerate(routes): c[a][o].setdefault(formula, {})["$%d" % (i + 1)] = None
                    c[formula] = {"Output": {node: {"Lpf": None}}}
                    m = load(os.path.join(d, "modules.json"))
                    xy = m["SC WoodBlock*"]["%02d" % int(node.rsplit("_", 1)[1])]
                    m.setdefault("Formula", {})["%02d" % k] = [xy[0] - 230.0, xy[1] - 60.0]
                else: j["Lpf"] = min(20000.0, 163.516 * math.exp(pitch * 0.057762265) * (1 - 0.3 * hollow))
            done += 1
            print("%-26s %s%s" % (kind, os.path.relpath(p, data), "  (Lpf follows its cables)" if formula else ""))
            if dry: continue
            write(p, dict(sorted(j.items())))
            if formula:
                write(os.path.join(d, formula + ".json"), fj); write(os.path.join(d, "modules.json"), m); write(os.path.join(d, "connections.json"), c)
    print("%d nodes%s" % (done, " (dry run)" if dry else ""))


main()
