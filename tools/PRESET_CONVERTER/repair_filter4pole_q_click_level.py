#!/usr/bin/env python3
"""Repair two mistakes oceanode_preset_converter.py made before 2027-01-01.

1. Filter4Pole13 -> Filter4Pole*: Q was written as 1 - q, the rule meant for
   Filter13 -> MultimodeFilter (whose Q runs the other way). Filter4Pole's Q is
   the old q unchanged (reciprocal Q, 1 = flat, small = whistling), so a q of 1
   became 0 and the filter rang at its cutoff. A cable into q got an inverting
   Transformations node in front of it, which is removed here.
2. Click13 / ClickMono / Click -> Click*: the new Click has a Levels control
   that defaults to 0 and the old one had none, so converted clicks were silent.

A converted file the app has not saved since is recognised by its key order
(the converter writes "N_Chan" last, the app sorts keys). A file saved since is
repaired only when the legacy original is found in the sibling *_OLD bank and
the value is still exactly 1 - q.

Usage: repair_filter4pole_q_click_level.py DATA_DIR [DATA_DIR ...] [--dry-run]
Changed files are first copied to DATA_DIR/_backups/converter_repair_2027-01-01/.
"""
import json, os, shutil, sys

SKIP = ("Presets_backup", "_backups", "_OLD", "UPGRADED_PRESETS", "Supercollider")
BACKUP = "_backups/converter_repair_2027-01-01"


def inv(v):
    return [1.0 - x for x in v] if isinstance(v, list) else 1.0 - v


def close(a, b):
    if isinstance(a, list) != isinstance(b, list):
        return False
    if isinstance(a, list):
        return len(a) == len(b) and all(abs(x - y) < 1e-4 for x, y in zip(a, b))
    return isinstance(a, (int, float)) and isinstance(b, (int, float)) and abs(a - b) < 1e-4


def load(p):
    try:
        with open(p, encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return None


class Repair:
    def __init__(self, data, dry):
        self.data, self.dry, self.log, self.saved = data, dry, [], set()

    def backup(self, p):
        if self.dry or p in self.saved:
            return
        self.saved.add(p)
        dst = os.path.join(self.data, BACKUP, os.path.relpath(p, self.data))
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(p, dst)

    def write(self, p, j):
        self.backup(p)
        if not self.dry:
            with open(p, "w", encoding="utf-8") as f:
                json.dump(j, f, indent=4, ensure_ascii=False)
                f.write("\n")

    def old_q(self, p):
        d, f = os.path.split(p)
        parts = d.split(os.sep)
        for i, part in enumerate(parts):
            cand = os.sep.join(parts[:i] + [part + "_OLD"] + parts[i + 1:])
            if os.path.isdir(cand):
                o = load(os.path.join(cand, f.replace("Filter4Pole*", "Filter4Pole13")))
                if o is not None:
                    return o.get("q", o.get("Q"))
        return None

    def drop_inverter(self, d, node):
        """An inverting Transformations node the converter put in front of Q."""
        cp = os.path.join(d, "connections.json")
        c = load(cp)
        if not isinstance(c, dict):
            return
        tr = [a for a, outs in c.items() if a.startswith("Transformations_")
              and list(outs.get("Output", {}).get(node, {})) == ["Q"]]
        for t in tr:
            tj = load(os.path.join(d, t + ".json"))
            if not tj or str(tj.get("Trans")) != "1" or list(c[t].get("Output", {})) != [node]:
                continue
            for a, outs in c.items():
                for o, dests in outs.items():
                    if t in dests:
                        del dests[t]
                        dests.setdefault(node, {})["Q"] = None
            del c[t]
            self.write(cp, c)
            mp = os.path.join(d, "modules.json")
            m = load(mp)
            num = "%02d" % int(t.rsplit("_", 1)[1])
            if m and num in m.get("Transformations", {}):
                del m["Transformations"][num]
                if not m["Transformations"]:
                    del m["Transformations"]
                self.write(mp, m)
            tp = os.path.join(d, t + ".json")
            self.backup(tp)
            if not self.dry:
                os.remove(tp)
            self.log.append(("inverter removed", os.path.join(d, t)))

    def run(self):
        for d, dirs, files in os.walk(self.data):
            dirs[:] = [x for x in dirs if not any(s in x for s in SKIP)]
            for f in files:
                p = os.path.join(d, f)
                if f.startswith("SC_Filter4Pole*_") and f.endswith(".json"):
                    j = load(p)
                    if not j or "Q" not in j:
                        continue
                    q = j["Q"]
                    untouched = list(j)[-1] == "N_Chan"
                    if not untouched:
                        oq = self.old_q(p)
                        if oq is None or not close(q, inv(oq)) or close(q, oq):
                            continue
                    j["Q"] = inv(q)
                    # Sorted like an app save: the key order is what marks a
                    # file as not yet repaired, so a second run changes nothing.
                    j = dict(sorted(j.items()))
                    self.write(p, j)
                    self.log.append(("Q %s -> %s" % (str(q)[:8], str(j["Q"])[:8]), p))
                    self.drop_inverter(d, f[:-5])
                elif f.startswith("SC_Click*_") and f.endswith(".json"):
                    j = load(p)
                    if j is None or "Levels" in j:
                        continue
                    out = {}
                    for k, v in j.items():
                        if k in ("expanded", "N_Chan") and "Levels" not in out:
                            out["Levels"] = 1.0
                        out[k] = v
                    out.setdefault("Levels", 1.0)
                    self.write(p, out)
                    self.log.append(("Click Levels 1", p))
        return self.log


if __name__ == "__main__":
    dry = "--dry-run" in sys.argv
    for data in [a for a in sys.argv[1:] if not a.startswith("--")]:
        log = Repair(os.path.abspath(data), dry).run()
        for what, p in log:
            print("%-22s %s" % (what, os.path.relpath(p, data)))
        print("%s: %d repairs%s" % (data, len(log), " (dry run)" if dry else ""))
