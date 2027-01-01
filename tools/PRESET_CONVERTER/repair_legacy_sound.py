#!/usr/bin/env python3
"""Put the saved levels and the converted legacy nodes back to the sound they were mixed with.

Two things went wrong between 2024 and 2027-01-01:

1. Level controls were linear (legacy SynthDefs), then ran through lincurve(0, 1, 0, 1, 4) (the March-2025 builds: .5
   played as .119), then linear again, synth by synth and channel count by channel count. The user's decision: every level
   is linear. So a level saved while the build it used was curved is rewritten through the curve, y = (e^4x - 1) / (e^4 - 1),
   and a level driven by a cable gets that curve in a Formula node right before the input (an audio cable: SC Mapper,
   SC Conversions, SC Mapper). Classes "curve" (the build is still curved: goes with the linear builds, run both or
   neither) and "flip" (the build was made linear after the preset was last saved: the preset is too loud today).
2. oceanode_preset_converter.py mapped some legacy nodes onto synths that read the same numbers differently (resonance the
   other way round, linear mixes now at equal power, an LFO exponent, a dropped cable ...). Class "legacy": only nodes the
   converter made and the app has not saved since. Class "renamed": a control was renamed and its saved value or cable no
   longer arrives.

What to do is in repair_legacy_sound_plan.json (written by comparing every converted node with its legacy original, and the
preset's last save with the date of each build). This script only carries the plan out. An edit is made only if the node
still holds the value or the cable the plan saw; otherwise it is reported as CHANGED SINCE and left. A node is never
repaired twice: each edit is entered in the ledger in the backup folder. Presets are edited in place, library macros once.

Usage: repair_legacy_sound.py DATA_DIR [--dry-run] [--only curve,flip,legacy,renamed] [--list]
Backups and ledger: DATA_DIR/_backups/legacy_sound_2027-01-01/
"""
import collections, hashlib, json, os, re, shutil, sys

BACKUP = "_backups/legacy_sound_2027-01-01"
HERE = os.path.dirname(os.path.abspath(__file__))
E4 = 53.598150033144236      # e^4 - 1


def load(p):
    with open(p, encoding="utf-8") as f:
        return json.load(f)


def same(a, b):
    if isinstance(a, list) or isinstance(b, list):
        return isinstance(a, list) and isinstance(b, list) and len(a) == len(b) and all(same(x, y) for x, y in zip(a, b))
    try:
        return abs(float(a) - float(b)) <= 1e-6 * max(1.0, abs(float(a)))
    except (TypeError, ValueError):
        return a == b


def rename(o, names):
    """Node ids anywhere in a json: whole keys / values, or the first part of a path."""
    def fix(s):
        for a, b in names.items():
            if s == a or s.startswith(a + "/"):
                return b + s[len(a):]
        return s
    if isinstance(o, dict):
        return {fix(k): rename(v, names) for k, v in o.items()}
    if isinstance(o, list):
        return [rename(v, names) for v in o]
    return fix(o) if isinstance(o, str) else o


class Canvas:
    """One folder of node files with its modules.json and connections.json, edited in memory."""
    def __init__(self, tool, d):
        self.tool, self.d = tool, d
        self.files, self.removed, self.swaps = {}, set(), {}
        self.m, self.c = self.get("modules"), self.get("connections")

    def path(self, name):
        return os.path.join(self.d, name + ".json")

    def get(self, name):
        if name not in self.files:
            self.files[name] = load(self.path(name)) if os.path.exists(self.path(name)) else None
            self.tool.before[self.path(name)] = json.dumps(self.files[name], sort_keys=True)
        return self.files[name]

    def payload(self, src, out, node, param):
        de = self.c.get(src, {}).get(out, {}).get(node, {})
        return param in de

    def cut(self, src, out, node, param):
        de = self.c[src][out][node]
        v = de.pop(param)
        if not de:
            del self.c[src][out][node]
        return v

    def wire(self, src, out, node, param, v=None):
        self.c.setdefault(src, {}).setdefault(out, {}).setdefault(node, {})[param] = v

    def pos(self, node):
        model, n = node.rsplit("_", 1)
        for k, v in self.m.items():
            if k.replace(" ", "_") == model and "%02d" % int(n) in v:
                return v["%02d" % int(n)][:2]
        raise KeyError(node)

    def new(self, model, data, x, y):
        base = model.replace(" ", "_")
        used = {int(n) for n in self.m.get(model, {})}
        n = next(i for i in range(1, 10000) if i not in used and not os.path.exists(self.path("%s_%d" % (base, i)))
                 and "%s_%d" % (base, i) not in self.files)
        spots = [xy for v in self.m.values() if isinstance(v, dict) for xy in v.values()]
        while any(abs(x - s[0]) < 200 and abs(y - s[1]) < 100 for s in spots):
            y -= 110.0
        self.m.setdefault(model, {})["%02d" % n] = [x, y]
        name = "%s_%d" % (base, n)
        self.files[name] = data
        return name

    # ------------------------------------------------------------ the edits; each returns None or why it was not made
    def set(self, o):
        j = self.get(o["node"])
        if j is None:
            return "node gone"
        if not same(j.get(o["key"]), o["old"]):
            return "%s is %s, not %s" % (o["key"], str(j.get(o["key"]))[:20], str(o["old"])[:20])
        for k, v in o.get("drop", {}).items():
            if not same(j.get(k), v):
                return "%s changed" % k
        for k in o.get("drop", {}):
            del j[k]
        j[o["key"]] = o["new"]

    def cables_there(self, cables, node):
        gone = [c for c in cables if not self.payload(c[0], c[1], node, c[2])]
        return "cable gone: %s" % gone[0][0] if gone else None

    def recable(self, o):
        why = self.cables_there([(o["src"], o["out"], o["frm"])], o["node"])
        if why:
            return why
        self.wire(o["src"], o["out"], o["node"], o["to"], self.cut(o["src"], o["out"], o["node"], o["frm"]))

    def uncable(self, o):
        why = self.cables_there([(o["src"], o["out"], o["param"])], o["node"])
        if why:
            return why
        self.cut(o["src"], o["out"], o["node"], o["param"])

    def addcable(self, o):
        if self.get(o["node"]) is None or self.get(o["src"]) is None:
            return "node gone"
        if any(o["param"] in de.get(o["node"], {}) for outs in self.c.values() for de in outs.values()):
            return "already cabled"
        self.wire(o["src"], o["out"], o["node"], o["param"])

    def formula(self, o):
        if self.get(o["node"]) is None:
            return "node gone"
        why = self.cables_there(o["uncable"], o["node"])
        if why:
            return why
        for a, out in o["inputs"]:
            if self.get(a) is None and not a.startswith("Macro_"):
                return "source gone"
        x, y = self.pos(o["node"])
        data = {"Editor_Font_Size": "28", "Editor_Lines": "3", "Formula": o["expr"], "Output": 0.0, "expanded": False}
        for i in range(len(o["inputs"])):
            data["$%d" % (i + 1)] = 0.0
        f = self.new("Formula", dict(sorted(data.items())), x - 230.0, y - 60.0)
        for c in o["uncable"]:
            self.cut(c[0], c[1], o["node"], c[2])
        for i, (a, out) in enumerate(o["inputs"]):
            self.wire(a, out, f, "$%d" % (i + 1))
        self.wire(f, "Output", o["node"], o["param"])

    def chain(self, o, nodes):
        """src -> nodes ... -> node.param, all with the channel count (value or cable) of the node."""
        j = self.get(o["node"])
        if j is None:
            return "node gone"
        why = self.cables_there([(o["src"], o["out"], o["frm"])], o["node"])
        if why:
            return why
        x, y = self.pos(o["node"])
        count = [(a, out, p, v) for a, outs in self.c.items() for out, de in outs.items()
                 for p, v in de.get(o["node"], {}).items() if p.replace("_", " ") == "N Chan"]
        v = self.cut(o["src"], o["out"], o["node"], o["frm"])
        a, out = o["src"], o["out"]
        for i, (model, data) in enumerate(nodes):
            n = self.new(model, dict(sorted(dict(data, N_Chan=str(j.get("N_Chan", "1")), expanded=False).items())),
                         x - 230.0 * (len(nodes) - i), y - 120.0)
            self.wire(a, out, n, "In" if model != "SC Conversions*" else "Input", v)
            for ca, co, cp, cv in count:
                self.wire(ca, co, n, cp, cv)
            a, out, v = n, "Out", None
        self.wire(a, out, o["node"], o["param"])

    def audiocurve(self, o):
        import math
        k = 1.0 / E4
        lo, hi = 20 * math.log10(k), 20 * math.log10(k * (E4 + 1))
        return self.chain(o, [
            ("SC Mapper*", {"Iquantize": 0, "Mininput": 0.0, "Maxinput": 1.0, "Minoutput": lo, "Maxoutput": hi}),
            ("SC Conversions*", {"Bpm": 120.0, "Conversion": 7, "Input": 0.0}),
            ("SC Mapper*", {"Iquantize": 0, "Mininput": k, "Maxinput": 1.0 + k, "Minoutput": 0.0, "Maxoutput": 1.0})])

    def audiogain(self, o):
        return self.chain(o, [("SC LinearGain*", {"Gain": o["gain"]})])

    def swap(self, o):
        old, model = o["node"], o["model"]
        j = self.get(old)
        if j is None:
            return "node gone"
        x, y = self.pos(old)
        om = old.rsplit("_", 1)[0]
        for k, v in list(self.m.items()):
            if k.replace(" ", "_") == om:
                del v["%02d" % int(old.rsplit("_", 1)[1])]
                if not v:
                    del self.m[k]
        data = {o["keys"].get(k, k): v for k, v in j.items() if k not in o.get("drop", [])}
        data.update(o.get("extra", {}))
        base = model.replace(" ", "_")
        used = {int(n) for n in self.m.get(model, {})}
        n = next(i for i in range(1, 10000) if i not in used and not os.path.exists(self.path("%s_%d" % (base, i)))
                 and "%s_%d" % (base, i) not in self.files)
        name = "%s_%d" % (base, n)
        self.m.setdefault(model, {})["%02d" % n] = [x, y]
        self.files[name] = data
        self.files[old] = None
        self.removed.add(old)
        self.swaps[old] = name
        c = rename(self.c, {old: name})
        for outs in c.values():
            for de in outs.values():
                if name in de:
                    de[name] = {o["keys"].get(p, p): v for p, v in de[name].items()}
        self.c = self.files["connections"] = c

    def finish(self):
        self.files["connections"] = {a: {out: {n: p for n, p in de.items() if p} for out, de in outs.items()} for a, outs in self.c.items()}
        self.files["connections"] = {a: {out: de for out, de in outs.items() if de} for a, outs in self.files["connections"].items()}
        self.files["connections"] = {a: outs for a, outs in self.files["connections"].items() if outs}
        self.files["modules"] = self.m
        for name, j in self.files.items():
            p = self.path(name)
            if j is not None and json.dumps(j, sort_keys=True) != self.tool.before.get(p):
                self.tool.write(p, dict(sorted(j.items())))
        for name in self.removed:
            self.tool.remove(self.path(name))
        if self.swaps:
            both = dict(self.swaps, **{a + ".json": b + ".json" for a, b in self.swaps.items()})
            for f in ("custom_guis", "midi", "scope_config", ".oceanode-node-files", "timeline", "layout", "router_sort_order", "snapshots"):
                p = self.path(f)
                if os.path.exists(p):
                    j = load(p)
                    k = rename(j, both)
                    if k != j:
                        self.tool.write(p, k)


class Tool:
    def __init__(self, data, dry):
        self.data, self.dry, self.before = data, dry, {}
        self.ledger_path = os.path.join(data, BACKUP, "ledger.json")
        self.ledger = load(self.ledger_path) if os.path.exists(self.ledger_path) else {}

    def backup(self, p):
        q = os.path.join(self.data, BACKUP, os.path.relpath(p, self.data))
        if os.path.exists(p) and not os.path.exists(q):
            os.makedirs(os.path.dirname(q), exist_ok=True)
            shutil.copy2(p, q)

    def write(self, p, j):
        if self.dry:
            return
        self.backup(p)
        t = p + ".repairing"
        with open(t, "w", encoding="utf-8") as f:
            json.dump(j, f, indent=4, ensure_ascii=False)
            f.write("\n")
        os.replace(t, p)

    def remove(self, p):
        if not self.dry and os.path.exists(p):
            self.backup(p)
            os.remove(p)

    def run(self, plan, only, listing):
        done, left, again = collections.Counter(), [], 0
        for d in sorted(plan):
            if re.search(r"_OLD|ZZ_CLAUDE_TMP|_backups|Presets_backup", d) or not os.path.isdir(os.path.join(self.data, d)):
                left += [(d, o["node"], "folder gone") for o in plan[d]]
                continue
            edits = []
            for o in sorted(plan[d], key=lambda o: o["op"] == "swap"):
                if only and o["cls"] not in only:
                    continue
                key = hashlib.sha1((d + json.dumps(o, sort_keys=True)).encode()).hexdigest()[:16]
                if key in self.ledger:
                    again += 1
                    continue
                edits.append((key, o))
            if not edits:
                continue
            c = Canvas(self, os.path.join(self.data, d))
            # a node whose edits belong together (a mix and its send ...) is repaired whole or not at all
            groups = collections.OrderedDict()
            for key, o in edits:
                groups.setdefault((o["cls"], o["node"]), []).append((key, o))
            finished = {}
            for (cls, node), g in groups.items():
                saved = (json.dumps(c.files), set(c.removed), dict(c.swaps))
                why = None
                for key, o in g:
                    why = getattr(c, o["op"])(o)
                    if why:
                        break
                if why:
                    c.files = json.loads(saved[0])
                    c.removed, c.swaps, c.m, c.c = saved[1], saved[2], c.files["modules"], c.files["connections"]
                    left.append((d, node, why))
                    continue
                for key, o in g:
                    finished[key] = d + "/" + node
                    done[(cls, o["op"], o["why"])] += 1
                    if listing:
                        what = ("%s %s -> %s" % (o["key"], str(o["old"])[:12], str(o["new"])[:12]) if o["op"] == "set"
                                else "%s through a curve" % o["param"] if o["op"] == "audiocurve"
                                else "%s = %s" % (o["param"], o["expr"][:70]) if o["op"] == "formula" else o["op"])
                        print("%-8s %s/%s  %s" % (cls, d, node, what))
            c.finish()
            if not self.dry:
                self.ledger.update(finished)
                os.makedirs(os.path.dirname(self.ledger_path), exist_ok=True)
                with open(self.ledger_path, "w", encoding="utf-8") as f:
                    json.dump(self.ledger, f, indent=0)
        for k, n in sorted(done.items()):
            print("%5d  %-8s %-10s %s" % (n, *k))
        for x in left:
            print("CHANGED SINCE, left alone  %s/%s: %s" % x)
        print("%d edits%s, %d made before, %d nodes left alone" % (sum(done.values()), " (dry run)" if self.dry else "", again, len(left)))


if __name__ == "__main__":
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    only = None
    if "--only" in sys.argv:
        only = set(sys.argv[sys.argv.index("--only") + 1].split(","))
        args = [a for a in args if set(a.split(",")) != only]
    Tool(os.path.abspath(args[0]), "--dry-run" in sys.argv).run(
        load(os.path.join(HERE, "repair_legacy_sound_plan.json"))["plan"], only, "--list" in sys.argv)
