#!/usr/bin/env python3
"""Converted nodes whose controls changed meaning, found in 47--pulseHole (2027-01-01):

- SatFMFilter: LpRes and HpRes were 1 / resonance and are resonance now, so a
  saved 1 (none) became endless: a saturated whistle. Both turn round.
- Noise: legacy types 2 and 3 were Crackle and Dust; today's 2 and 3 are Brown
  and Gray. They become Crackle 2 and Dust 2, the same generators.
- TB303: its note no longer waited for the gate's end: Envmode One shot.
- Distort: a straight cross-fade: Mixlaw Linear.
- Kick808: the old one fell by itself and took a hundredth of its Attack. Held
  by a gate that only dips between hits it was a drone: Envmode One shot.
- PolyMixer, in pulseHole, HARDSYNC and emptySet only: no limiter (its mixes peak at 6 before the
  filters and distortions that follow).
- Limiter, in the same three: the wider DC filter it had (emptySet came out 2 dB
  louder without).

Only 13 and 78 channel nodes the app has not saved again since the conversion.
Usage: repair_legacy_modes.py DATA_DIR [--dry-run]
Backups: DATA_DIR/_backups/legacy_modes_2027-01-01/; a file with a backup is done."""
import json, os, re, shutil, sys

SKIP = ("Presets_backup", "CONVERTED", "_backups", "_OLD", "UPGRADED_PRESETS", "Supercollider", "ZZ_CLAUDE_TMP")
turn = lambda v: [1 - x for x in v] if isinstance(v, list) else 1 - float(v)


def load(p):
    with open(p, encoding="utf-8") as f: return json.load(f)


TURN = {"SatFMFilter": "1-$1", "Noise": "$1+6*clamp($1-1,0,1)"}


def formula(d, node, control, text, keep):
    path = lambda n: os.path.join(d, n)
    def save(name, j):
        keep(name)
        with open(path(name), "w", encoding="utf-8") as g: json.dump(j, g, indent=4, ensure_ascii=False); g.write("\n")
    c, m = load(path("connections.json")), load(path("modules.json"))
    k = next(i for i in range(1, 999) if not os.path.exists(path("Formula_%d.json" % i)))
    new = "Formula_%d" % k
    for a, outs in c.items():
        for o, w in outs.items():
            if control in (w.get(node) or {}):
                del w[node][control]
                if not w[node]: del w[node]
                w.setdefault(new, {})["$1"] = None
    c[new] = {"Output": {node: {control: None}}}
    model, i = node.rsplit("_", 1)
    x, y = m[model.replace("SC_", "SC ", 1)]["%02d" % int(i)]
    m.setdefault("Formula", {})["%02d" % k] = [x - 230.0, y - 60.0]
    save(new + ".json", {"$1": 0.0, "Editor_Font_Size": "28", "Editor_Lines": "3", "Formula": text, "Output": 0.0, "expanded": False})
    save("modules.json", m); save("connections.json", c)


def main():
    dry, data = "--dry-run" in sys.argv, os.path.abspath([a for a in sys.argv[1:] if a[0] != "-"][0])
    done = {}
    for d, dirs, files in os.walk(data):
        dirs[:] = [x for x in dirs if not any(s in x for s in SKIP)]
        if "modules.json" not in files: continue
        cables = None
        for f in sorted(files):
            k = re.match(r"SC_(SatFMFilter|Noise|TB303|Distort|PolyMixer|Kick808|Limiter)\*_(\d+)\.json$", f)
            if not k: continue
            p = os.path.join(d, f); rel = os.path.relpath(p, data); q = os.path.join(data, "_backups/legacy_modes_2027-01-01", rel)
            j, kind = load(p), k[1]
            if str(j.get("N_Chan")) not in (("2",) if kind == "Kick808" else ("13", "78")) or "On" in j or "Mute_When_Stopped" in j or os.path.exists(q): continue
            if cables is None:
                cables = {}
                for outs in load(os.path.join(d, "connections.json")).values():
                    for w in outs.values():
                        for b, ins in w.items(): cables.setdefault(b, set()).update(ins or {})
            change = {}
            if kind == "SatFMFilter": change = {c: turn(j.get(c, 0.7)) for c in ("Lpres", "Hpres")}
            elif kind == "Noise" and "Type" in cables.get(f[:-5], ()): change = {"Type": 0}
            elif kind == "Noise" and j.get("Type") in (2, 3): change = {"Type": j["Type"] + 6}
            elif kind == "TB303": change = {"Envmode": 1}
            elif kind == "Distort": change = {"Mixlaw": 1}
            elif kind == "Kick808" and j.get("Decay") == 1.5 and "Release" in j and "Envmode" not in j:   # as legacy Kick_808 was converted
                change = {"Envmode": 1, "Decay": j["Release"], "Attack": [x / 100 for x in j["Attack"]] if isinstance(j.get("Attack"), list) else j.get("Attack", 0.1) / 100}
            elif kind == "Limiter" and re.search("pulseHole|/68--HARDSYNC/|/29--emptySet/", rel): change = {"Dcfilter": 1}
            elif kind == "PolyMixer" and re.search("pulseHole|/68--HARDSYNC/|/29--emptySet/", rel): change = {"Limiter": 1}
            if not change: continue
            # a cabled control turns round in a Formula node on its way
            live = sorted(cables.get(f[:-5], set()) & set(change)) if kind in TURN else []
            done[kind] = done.get(kind, 0) + 1
            print("%-12s %-60s %s %s" % (kind, rel, {a: (round(b, 3) if isinstance(b, float) else b) for a, b in change.items()}, "cabled: " + ", ".join(live) if live else ""))
            if dry: continue
            def keep(name, d=d):
                a = os.path.join(d, name); b = os.path.join(data, "_backups/legacy_modes_2027-01-01", os.path.relpath(a, data))
                if os.path.exists(a) and not os.path.exists(b): os.makedirs(os.path.dirname(b), exist_ok=True); shutil.copy2(a, b)
            keep(f)
            j.update({a: b for a, b in change.items() if a not in live})
            for c in live: formula(d, f[:-5], c, TURN[kind], keep)
            with open(p, "w", encoding="utf-8") as g: json.dump(dict(sorted(j.items())), g, indent=4, ensure_ascii=False); g.write("\n")
    print(done, "(dry run)" if dry else "")


main()
