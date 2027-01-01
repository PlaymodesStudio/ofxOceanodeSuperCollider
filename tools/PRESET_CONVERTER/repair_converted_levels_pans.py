#!/usr/bin/env python3
"""Repair four level / panning mistakes oceanode_preset_converter.py made before 2027-01-01.

Each was measured in scsynth -N, the legacy binary against the installed build with the same values:

1. Analog13, AnalogMono -> Analog*: the legacy binaries end in "* 0.1", the new Analog does not: +20 dB.
   (The legacy 78- and 48-channel Analog had no 0.1: nodes of N Chan 78 / 48 are right and are not touched.)
   Repair: Levels x 0.1. A cabled Levels goes through a new "x 0.1" Vector Item Operations node.
2. FORMS -> Additive1080_ (today AdditiveBank, Partials 1080): "/ 100" became "/ 1080": -20.7 dB.
   Repair: Levels x 10.8 (nothing clamps a vector parameter above its slider's range, cabled or saved).
3. StereoPan13 / 78 / 6 (Pan2: -1 left, +1 right) -> PanAz* with 2 speakers, whose left and right are at
   -0.5 and +0.5 and whose -1 and +1 are both the centre: the mix became mono. Repair: Position x 0.5.
4. Panner13 / 6 (PanX: 0..1 runs once from the first speaker to the last) -> PanAz* (a circle, 2 = a full
   turn, orientation 0.5 = half a speaker off). Repair: Orientation 0, Position x 2 (n - 1) / n.
A cabled Position goes through a new scaling Vector Item Operations node: the node that feeds it may feed
other things, so it is never changed.

WHAT IS REPAIRED: only a node file the app has not saved since the conversion, and only in the exact shape
the converter writes.
  - Analog: the converter's key order (unsorted, "N_Chan" after "expanded", then "Fmmode": "1"); the app
    writes keys sorted. A natively made Analog is key-sorted and has no Fmmode 1 from the converter: never
    touched. A key-sorted Analog with Fmmode 1 and 13 or 1 channels is listed as RE-SAVED, not changed.
  - PanAz and AdditiveBank: the converter happens to write their keys in sorted order, so key order says
    nothing. They count as unsaved when the file (for an AdditiveBank: its copy in
    Presets_backup_VariableSize, from before the 2026-12-15 rename) has the modification time, within 5 s,
    of a file with the converter's key-order signature in the same canvas (or, if that canvas has none, in
    the same preset / library macro): the converter wrote a preset in one go, an app save rewrites every
    node of a canvas sorted. With an On key or another time: RE-SAVED. With nothing to compare: AMBIGUOUS.
    An AdditiveBank must also be fed by the Conversions node (Hz -> pitch) the converter put before it.
A repaired file is rewritten key-sorted and has its original in the backup folder; both make a second run
find nothing (a file with a backup there is never looked at again).

A fix lives entirely inside the canvas folder that holds the faulty node: the node's file, a helper beside
it, that folder's connections.json and modules.json. Pin values kept in a parent's Macro_N.json are never
edited. A library macro under Macros/ is one such folder, repaired once; a preset that uses it (LocalPreset
false) has no node files of it, so nothing is corrected twice.

Not touched: Presets/CHANNEL_TRACKS/6.. 11 (listed if they hold a fault), *_OLD, Presets_backup*, _backups.

Usage: repair_converted_levels_pans.py DATA_DIR [DATA_DIR ...] [--dry-run]
Changed files are first copied to DATA_DIR/_backups/converter_repair_2027-01-01/.
"""
import json, os, re, shutil, sys

SKIP = ("Presets_backup", "_backups", "_OLD", "UPGRADED_PRESETS", "Supercollider")
BACKUP = "_backups/converter_repair_2027-01-01"
VARIABLE_BACKUP = "Presets_backup_VariableSize"
PROTECTED = re.compile(r"Presets/CHANNEL_TRACKS/(6|7|8|9|10|11)--")
ANALOG_KEYS = {"Fmamp", "Fmpitch", "Levels", "Pw", "Pitch", "Type", "Trema", "Tremf", "Viba", "Vibf", "expanded", "N_Chan", "Fmmode"}
PANAZ_KEYS = {"Level", "N_Chan", "NumSpeakers", "Orientation", "Position", "Width", "expanded"}
ADDITIVE_KEYS = {"Amparray", "Levels", "N_Chan", "Panarray", "Pitcharray", "Width", "expanded", "Partials"}


def load(p):
    try:
        with open(p, encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return None


def scaled(v, k):
    if isinstance(v, list):
        return [scaled(x, k) for x in v]
    try:
        return float(v) * k
    except (TypeError, ValueError):
        return v


def brief(v):
    if isinstance(v, list):
        return "[%s%s] (%d)" % (", ".join("%.4g" % x for x in v[:3] if isinstance(x, (int, float))), ", ..." if len(v) > 3 else "", len(v))
    return "%.5g" % v if isinstance(v, (int, float)) else repr(v)


def converter_order(j):
    """The converter's own key order: not sorted, N_Chan after expanded."""
    k = list(j)
    return k != sorted(k) and "N_Chan" in k and "expanded" in k and k.index("N_Chan") > k.index("expanded")


class Repair:
    def __init__(self, data, dry):
        self.data, self.dry = data, dry
        self.log, self.resaved, self.ambiguous, self.protected, self.right = [], [], [], [], []
        self.saved, self.cache, self.batch = set(), {}, {}

    # ---------------------------------------------------------------- files
    def rel(self, p):
        return os.path.relpath(p, self.data)

    def has_backup(self, p):
        return os.path.exists(os.path.join(self.data, BACKUP, self.rel(p)))

    def backup(self, p):
        if self.dry or p in self.saved:
            return
        self.saved.add(p)
        dst = os.path.join(self.data, BACKUP, self.rel(p))
        if os.path.exists(dst) or not os.path.exists(p):
            return
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copy2(p, dst)

    def read(self, p):
        if p not in self.cache:
            self.cache[p] = load(p)
        return self.cache[p]

    def write(self, p, j):
        self.cache[p] = j          # a dry run still sees its own earlier changes (helper numbers, places)
        self.backup(p)
        if not self.dry:
            with open(p, "w", encoding="utf-8") as f:
                json.dump(j, f, indent=4, ensure_ascii=False)
                f.write("\n")

    # ---------------------------------------------------------------- "not saved since the conversion"
    def batch_times(self, d):
        """Modification times of the files in d that still have the converter's key order."""
        if d not in self.batch:
            times = []
            if os.path.isdir(d):
                for f in os.listdir(d):
                    if f.startswith("SC_") and f.endswith(".json"):
                        j = load(os.path.join(d, f))
                        if isinstance(j, dict) and converter_order(j):
                            times.append(os.path.getmtime(os.path.join(d, f)))
            self.batch[d] = times
        return self.batch[d]

    def unit(self, d):
        """The preset (Presets/BANK/NAME) or the outermost library macro folder that d is part of."""
        parts = self.rel(d).split(os.sep)
        if parts[0] == VARIABLE_BACKUP:              # Presets_backup_VariableSize/Presets/BANK/NAME, or the folder itself
            return os.path.join(self.data, *parts[:4]) if len(parts) >= 4 and parts[1] == "Presets" else d
        if parts[0] == "Presets":
            return os.path.join(self.data, *parts[:min(len(parts), 3)])
        best, p = d, d
        while os.path.dirname(p) != self.data and len(p) > len(self.data):
            if os.path.exists(os.path.join(p, "modules.json")):
                best = p
            p = os.path.dirname(p)
        return best

    def unsaved(self, p):
        """'yes' / 'no' / 'unknown': does p have the time of the converter's batch?"""
        if not os.path.exists(p):
            return "unknown"
        t, d = os.path.getmtime(p), os.path.dirname(p)
        times = self.batch_times(d)
        if not times:
            times = [x for dd, _dirs, _files in os.walk(self.unit(d)) for x in self.batch_times(dd)]
        if not times:
            return "unknown"
        return "yes" if any(abs(t - x) < 5 for x in times) else "no"

    # ---------------------------------------------------------------- cables and helpers
    def feeders(self, d, node, param):
        c = self.read(os.path.join(d, "connections.json"))
        if not isinstance(c, dict):
            return []
        return [(a, o) for a, outs in c.items() if isinstance(outs, dict) for o, dests in outs.items()
                if isinstance(dests, dict) and isinstance(dests.get(node), dict) and param in dests[node]]

    def insert_helper(self, d, node, param, k):
        """source -> [x k] -> node.param, in place of source -> node.param."""
        cp, mp = os.path.join(d, "connections.json"), os.path.join(d, "modules.json")
        c, m = self.read(cp), self.read(mp)
        kind = "Vector Item Operations"
        used = {int(n) for n in m.get(kind, {})}
        num = next(i for i in range(1, 1000) if i not in used and not os.path.exists(os.path.join(d, "Vector_Item_Operations_%d.json" % i)))
        helper = "Vector_Item_Operations_%d" % num
        model, inst = node.rsplit("_", 1)
        x, y = m[model.replace("_", " ")]["%02d" % int(inst)][:2]
        spots = [xy for v in m.values() if isinstance(v, dict) for xy in v.values()]
        hx, hy = x - 210.0, y - 60.0
        while any(abs(hx - s[0]) < 200 and abs(hy - s[1]) < 100 for s in spots):
            hy -= 110.0
        for a, o in self.feeders(d, node, param):
            payload = c[a][o][node].pop(param)
            if not c[a][o][node]:
                del c[a][o][node]
            c[a][o].setdefault(helper, {})["Input.1"] = payload
        c.setdefault(helper, {}).setdefault("Output", {}).setdefault(node, {})[param] = None
        m.setdefault(kind, {})["%02d" % num] = [hx, hy]
        self.write(cp, c)
        self.write(mp, m)
        hp = os.path.join(d, helper + ".json")
        self.write(hp, {"Input_1": 0.0, "Input_2": k, "Op_": "2", "Output": 0.0, "Trig_In": "0", "expanded": False})
        return helper

    def apply(self, d, f, j, what, param, k, extra=None):
        """Scale the saved value, put a helper on a cable, rewrite the node key-sorted."""
        node, p = f[:-5], os.path.join(d, f)
        cabled = self.feeders(d, node, param)
        if len(cabled) > 1:
            self.ambiguous.append((what, p, "%s has %d cables" % (param, len(cabled))))
            return
        before = j.get(param)
        if param in j:             # (a legacy node may hold no value for a cabled parameter: the cable is all there is)
            j[param] = scaled(before, k)
        j.update(extra or {})
        note = ""
        if cabled:
            note = "; cable from %s through new %s (x %.5g)" % (cabled[0][0], self.insert_helper(d, node, param, k), k)
        self.write(p, dict(sorted(j.items())))
        self.log.append(("%s: %s %s -> %s%s" % (what, param, brief(before), brief(j.get(param)), note), p))

    # ---------------------------------------------------------------- the four faults
    def analog(self, d, f, j, out):
        if str(j.get("Inputmode", "0")) == "1":
            return                                   # Analog13ar: the input is its level
        p, n, fm = os.path.join(d, f), str(j.get("N_Chan")), str(j.get("Fmmode"))
        if converter_order(j) and fm == "1":
            if "Levels" not in j and not self.feeders(d, f[:-5], "Levels"):
                self.right.append(("Analog without a saved or cabled Levels: silent, nothing to scale", p))
            elif n in ("78", "48"):
                self.right.append(("Analog N Chan %s: legacy Analog / Analog48 had no x 0.1" % n, p))
            elif n not in ("13", "1"):
                self.ambiguous.append(("Analog +20 dB", p, "converter key order but N Chan %s: no legacy model with x 0.1 known" % n))
            elif set(j) - ANALOG_KEYS:
                self.ambiguous.append(("Analog +20 dB", p, "keys the converter does not write: %s" % sorted(set(j) - ANALOG_KEYS)))
            else:
                out("Analog%s +20 dB" % ("13" if n == "13" else "Mono"), "Levels", 0.1)
        elif list(j) == sorted(j) and fm == "1" and n in ("13", "1"):
            self.resaved.append(("Analog +20 dB", p, "Levels %s%s" % (brief(j.get("Levels")), ", cabled" if self.feeders(d, f[:-5], "Levels") else "")))

    def additive(self, d, f, j, out):
        node, p = f[:-5], os.path.join(d, f)
        fed = [a for a, _o in self.feeders(d, node, "Pitcharray") if a.startswith("Conversions_")
               and str((self.read(os.path.join(d, a + ".json")) or {}).get("Op")) == "9"]
        if not fed or str(j.get("Partials", "1080")) != "1080" or j.get("Width") != "2":
            return                                   # not the converter's FORMS structure: a natively made bank
        n, value = str(j.get("N_Chan")), "Levels %s" % brief(j.get("Levels"))
        if "On" in j or set(j) - ADDITIVE_KEYS:
            self.resaved.append(("FORMS -20.7 dB", p, value))
            return
        original = p
        if f.startswith("SC_AdditiveBank*_"):        # renamed on 2026-12-15: its time is in the copy made then
            original = os.path.join(self.data, VARIABLE_BACKUP, self.rel(d), f.replace("SC_AdditiveBank*_", "SC_Additive1080_*_"))
        state = self.unsaved(original)
        if state == "no":
            self.resaved.append(("FORMS -20.7 dB", p, value + " (written at another time than the conversion)"))
        elif state == "unknown":
            self.ambiguous.append(("FORMS -20.7 dB", p, "no file of the conversion to compare its time with; " + value))
        elif n == "2":
            self.ambiguous.append(("FORMS -20.7 dB", p, "from FORMS2 (stereo): same / 100 in its source but not rendered, and its pan law differs too; " + value))
        elif n != "1":
            self.ambiguous.append(("FORMS -20.7 dB", p, "N Chan %s: not FORMS" % n))
        elif not isinstance(j.get("Levels"), (int, float)) or abs(j["Levels"] - 1.0) > 1e-6:
            self.ambiguous.append(("FORMS -20.7 dB", p, "Levels is not the converter's 1: " + value))
        else:
            out("FORMS -20.7 dB", "Levels", 10.8)

    def panaz(self, d, f, j, out):
        p, n, sp = os.path.join(d, f), str(j.get("N_Chan")), str(j.get("NumSpeakers"))
        if sp == "2" and n in ("13", "78", "6"):
            what, k, extra = "StereoPan%s mono" % n, 0.5, None
        elif n == "1" and sp in ("13", "6"):
            what, k, extra = "Panner%s speakers" % sp, 2.0 * (int(sp) - 1) / int(sp), {"Orientation": "0"}
        else:
            return
        value = "Position %s, Orientation %s" % (brief(j.get("Position")), j.get("Orientation"))
        if str(j.get("Orientation")) not in ("0.5", "0.50"):
            return                                   # not the converter's template
        if set(j) != PANAZ_KEYS:
            if PANAZ_KEYS <= set(j):
                self.resaved.append((what, p, value))
            return
        state = self.unsaved(p)
        if state == "no":
            self.resaved.append((what, p, value + " (written at another time than the conversion)"))
        elif state == "unknown":
            self.ambiguous.append((what, p, "no file of the conversion to compare its time with; " + value))
        elif extra and any(abs(x) > 1.0 for x in (j["Position"] if isinstance(j["Position"], list) else [j["Position"]]) if isinstance(x, (int, float))):
            self.ambiguous.append((what, p, "a saved Position beyond PanX's 0..1: was it used as a circle? " + value))
        else:
            out(what, "Position", k, extra)

    def run(self):
        for d, dirs, files in os.walk(self.data):
            dirs[:] = sorted(x for x in dirs if not any(s in x for s in SKIP))
            protected = bool(PROTECTED.search(self.rel(d).replace(os.sep, "/") + "/"))
            for f in sorted(files):
                check = (self.analog if f.startswith("SC_Analog*_") else self.panaz if f.startswith("SC_PanAz*_")
                         else self.additive if f.startswith(("SC_AdditiveBank*_", "SC_Additive1080_*_")) else None)
                if not check or not f.endswith(".json"):
                    continue
                p = os.path.join(d, f)
                j = load(p)
                if not isinstance(j, dict) or self.has_backup(p):
                    continue                         # repaired before (by this tool or by hand on 2027-01-01)
                if protected:
                    found, keep = [], (len(self.resaved), len(self.ambiguous), len(self.right))
                    check(d, f, j, lambda what, param, k, extra=None: found.append(what))
                    found += [row[0] + " (re-saved or ambiguous shape)" for row in self.resaved[keep[0]:] + self.ambiguous[keep[1]:]]
                    del self.resaved[keep[0]:], self.ambiguous[keep[1]:], self.right[keep[2]:]
                    self.protected += [(what, p) for what in found]
                    continue
                check(d, f, j, lambda what, param, k, extra=None, d=d, f=f, j=j: self.apply(d, f, j, what, param, k, extra))
        return self.log

    def usage(self, repaired):
        """How many presets use each repaired library macro (LocalPreset false)."""
        units = {}
        for _what, p in repaired:
            r = self.rel(p).replace(os.sep, "/")
            if r.startswith("Macros/"):
                units.setdefault(self.rel(self.unit(os.path.dirname(p))).replace(os.sep, "/"), set())
        for d, dirs, files in os.walk(os.path.join(self.data, "Presets")):
            dirs[:] = [x for x in dirs if not any(s in x for s in SKIP)]
            for f in files:
                if re.fullmatch(r"Macro_\d+\.json", f):
                    j = load(os.path.join(d, f))
                    if isinstance(j, dict) and j.get("LocalPreset") is False and "/Macros/" in str(j.get("MacroPath", "")):
                        u = "Macros/" + str(j["MacroPath"]).split("/Macros/", 1)[1].strip("/")
                        for unit in units:
                            if u == unit or u.startswith(unit + "/"):
                                units[unit].add("/".join(self.rel(d).replace(os.sep, "/").split("/")[:3]))
        return sorted(units.items(), key=lambda x: -len(x[1]))


def kind(what):
    return "Analog" if what.startswith("Analog") else "FORMS" if what.startswith("FORMS") else "StereoPan" if what.startswith("StereoPan") else "Panner"


if __name__ == "__main__":
    dry = "--dry-run" in sys.argv
    for data in [a for a in sys.argv[1:] if not a.startswith("--")]:
        r = Repair(os.path.abspath(data), dry)
        log = r.run()
        for what, p in log:
            print("%s\n    %s" % (r.rel(p), what))
        for title, rows in (("RE-SAVED, LEFT ALONE", r.resaved), ("AMBIGUOUS, LEFT ALONE", r.ambiguous)):
            print("\n%s (%d)" % (title, len(rows)))
            for what, p, why in rows:
                print("%-22s %s\n    %s" % (what, r.rel(p), why))
        print("\nTODAY'S CHANNEL_TRACKS PROJECTS 6..11, NOT TOUCHED: nodes in the faulty shape (%d)" % len(r.protected))
        for what, p in r.protected:
            print("%-22s %s" % (what, r.rel(p)))
        print("\nRIGHT AS CONVERTED, NOT TOUCHED (%d)" % len(r.right))
        print("\nLIBRARY MACROS REPAIRED, by the number of presets that use them")
        for unit, presets in r.usage(log):
            print("%4d  %s" % (len(presets), unit))
        print("\nCOUNTS          repair  re-saved  ambiguous")
        for k in ("Analog", "FORMS", "StereoPan", "Panner"):
            print("%-14s %6d %9d %10d" % (k, sum(kind(w) == k for w, _p in log), sum(kind(w) == k for w, _p, _y in r.resaved),
                                          sum(kind(w) == k for w, _p, _y in r.ambiguous)))
        print("%s: %d repairs%s" % (data, len(log), " (dry run)" if dry else ""))
