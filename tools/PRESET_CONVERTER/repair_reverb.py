#!/usr/bin/env python3
"""Legacy Reverb13/Reverb6 was converted to RichReverb, whose tail is 22 to 50 dB
too quiet a second after the sound (scsynth -N, 2027-01-01). LongReverb is the
legacy algorithm with the same parameters, so the node becomes that one.

Mix: the legacy node mixed linearly, LongReverb at equal power; the value is
remapped to keep the dry/wet ratio. (The level then stays up to 3 dB above the
legacy one around mix 0.5, as it already was with RichReverb.) A cabled Mix is
left as it is and reported.

Only nodes the app has not saved since the conversion are changed (the
converter wrote "N_Chan" after "expanded", the app sorts its keys).
Usage: repair_reverb.py DATA_DIR [--dry-run]
Backups: DATA_DIR/_backups/converter_repair_reverb_2027-01-01/
"""
import json, math, os, shutil, sys

SKIP = ("Presets_backup", "_backups", "_OLD", "UPGRADED_PRESETS", "Supercollider", "ZZ_CLAUDE_TMP")
BACKUP = "_backups/converter_repair_reverb_2027-01-01"
OLD, NEW = "SC_RichReverb*_", "SC_LongReverb*_"


def load(p):
    with open(p, encoding="utf-8") as f:
        return json.load(f)


def remap(m):
    if isinstance(m, list):
        return [remap(x) for x in m]
    m = min(1.0, max(0.0, float(m)))
    return 1.0 if m >= 1.0 else 2 / math.pi * math.atan(m / (1 - m))


def rename(o, names):
    """Node ids anywhere in a json: whole keys/values, or the first part of a path."""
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


def main():
    dry = "--dry-run" in sys.argv
    data = os.path.abspath([a for a in sys.argv[1:] if not a.startswith("--")][0])
    done = saved = wide = 0

    def backup(p):
        q = os.path.join(data, BACKUP, os.path.relpath(p, data))
        if not os.path.exists(q):
            os.makedirs(os.path.dirname(q), exist_ok=True)
            shutil.copy2(p, q)

    def write(p, j):
        with open(p, "w", encoding="utf-8") as f:
            json.dump(j, f, indent=4, ensure_ascii=False)
            f.write("\n")

    for d, dirs, files in os.walk(data):
        dirs[:] = [x for x in dirs if not any(s in x for s in SKIP)]
        names, edits = {}, []
        for f in sorted(files):
            if not (f.startswith(OLD) and f.endswith(".json")):
                continue
            p = os.path.join(d, f)
            j = load(p)
            keys = list(j)
            rel = os.path.relpath(p, data)
            if "N_Chan" not in keys or "expanded" not in keys or keys.index("N_Chan") < keys.index("expanded"):
                saved += 1; print("RE-SAVED, left alone  ", rel); continue
            if int(j["N_Chan"]) > 16:
                wide += 1; print("NO WIDE BUILD, left   ", rel); continue
            used = {int(x[len(NEW):-5]) for x in files if x.startswith(NEW) and x.endswith(".json")} | \
                   {int(b[len(NEW):]) for b in names.values()}
            k = next(n for n in range(1, 1000) if n not in used)
            names[f[:-5]] = NEW + str(k)
            edits.append((p, j, k))
        if not edits:
            continue
        mods, cabs = os.path.join(d, "modules.json"), os.path.join(d, "connections.json")
        m, c = load(mods), load(cabs)
        for p, j, k in edits:
            old = os.path.basename(p)[:-5]
            num = "%02d" % int(old[len(OLD):])
            cabled = any("Mix" in dests.get(old, {}) for outs in c.values() for dests in outs.values())
            new = {}
            for key, v in j.items():
                new["Inputlevel" if key == "Send" else key] = remap(v) if key == "Mix" and not cabled else v
            pos = m["SC RichReverb*"].pop(num)
            m.setdefault("SC LongReverb*", {})["%02d" % k] = pos
            done += 1
            print("%s mix %s%s" % (os.path.relpath(p, data), str(j.get("Mix"))[:7], "  (Mix is cabled: not remapped)" if cabled else ""))
            if not dry:
                backup(p)
                write(os.path.join(d, NEW + str(k) + ".json"), dict(sorted(new.items())))
                os.remove(p)
        if not m["SC RichReverb*"]:
            del m["SC RichReverb*"]

        def cables(c):
            out = rename(c, names)
            for outs in out.values():
                for dests in outs.values():
                    for n in names.values():
                        if n in dests and "Send" in dests[n]:
                            dests[n]["Inputlevel"] = dests[n].pop("Send")
            return out
        if not dry:
            backup(mods); backup(cabs)
            write(mods, m); write(cabs, cables(c))
            for f in ("custom_guis.json", "midi.json", "scope_config.json", ".oceanode-node-files.json"):
                q = os.path.join(d, f)
                if os.path.exists(q) and "RichReverb" in open(q, encoding="utf-8").read():
                    backup(q)
                    j = rename(load(q), dict(names, **{a + ".json": b + ".json" for a, b in names.items()}))
                    write(q, j)
    print("%d repaired, %d re-saved left alone, %d too wide left alone%s" % (done, saved, wide, " (dry run)" if dry else ""))


main()
