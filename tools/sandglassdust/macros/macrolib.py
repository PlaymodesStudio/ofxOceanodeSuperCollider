# Helpers shared by make_macros.py and the gen.py snippet: a canvas writer for library macros, the layout check, and a way to
# read gen.py's OhmBoyz block without running the generator (importing gen.py would rewrite the song preset).
import json, os, re

SGD = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))          # tools/sandglassdust
DATA = os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')


def esc(name):
    for ch in ' <>{}[],()/\\.#': name = name.replace(ch, '_')
    return name


def gen_block(first_line, stop_line):
    """Executes the part of gen.py from the line starting with `first_line` up to the one starting with `stop_line` and
    returns its names (numpy as np is provided). Used for the OhmBoyz functions, so the macro and the song's track are made
    by the same code."""
    import numpy as np
    src = open(os.path.join(SGD, 'gen.py')).read()
    a = src.index('\n' + first_line) + 1; b = src.index('\n' + stop_line, a) + 1
    ns = {'np': np, 'json': json, 'os': os}
    exec(compile(src[a:b], os.path.join(SGD, 'gen.py'), 'exec'), ns)
    return ns


class Canvas:
    """One macro canvas: nodes (type, instance, params), positions, cables, comments. Node keys as the app names its files."""
    def __init__(self):
        self.nodes = {}; self.pos = {}; self.conn = {}; self.comments = []; self.size = {}

    def add(self, typ, num, params, xy, h=None):
        key = esc(typ) + '_%d' % num
        assert key not in self.nodes, key
        self.nodes[key] = (typ, num, params); self.pos[key] = (float(xy[0]), float(xy[1]))
        if h is not None: self.size[key] = h
        return key

    def cable(self, src, sport, dst, dport):
        self.conn.setdefault(src, {}).setdefault(esc(sport), {}).setdefault(dst, {})[esc(dport)] = None

    def uncable(self, src, sport, dst, dport):
        d = self.conn.get(src, {}).get(sport, {}).get(dst, {})
        d.pop(dport, None)
        if not d: self.conn[src][sport].pop(dst, None)
        if not self.conn[src][sport]: self.conn[src].pop(sport)
        if not self.conn[src]: self.conn.pop(src)

    def comment(self, text, x, y, w, h):
        self.comments.append((text, x, y, w, h))

    def height(self, key):
        """drawn height estimate (as scTimelineChannels::freeRowY does for a node not drawn yet): 40 + 22 per parameter"""
        if key in self.size: return self.size[key]
        typ, num, params = self.nodes[key]
        n = len([k for k in params if k not in ('expanded',)])
        return 40.0 + 22.0 * n

    def overlaps(self, width=420.0):
        """pairs of nodes whose boxes (width x height estimate) intersect, and comments over nodes"""
        boxes = [(k, x, y, x + width, y + self.height(k)) for k, (x, y) in self.pos.items()]
        boxes += [('comment:' + t[:20], x, y, x + w, y + h) for (t, x, y, w, h) in self.comments]
        bad = []
        for i in range(len(boxes)):
            for j in range(i + 1, len(boxes)):
                a, b = boxes[i], boxes[j]
                if a[1] < b[3] and b[1] < a[3] and a[2] < b[4] and b[2] < a[4]: bad.append((a[0], b[0]))
        return bad

    def write(self, path, description):
        os.makedirs(path, exist_ok=True); mods = {}
        for key, (typ, num, params) in self.nodes.items():
            mods.setdefault(typ, {})['%02d' % num] = list(self.pos[key])
            json.dump(params, open(os.path.join(path, key + '.json'), 'w'), indent=4)
        W = lambda n, o: json.dump(o, open(os.path.join(path, n), 'w'), indent=4)
        W('modules.json', mods); W('connections.json', self.conn)
        W('comments.json', {"Comments": [{"Color": {"B": 0.25, "G": 0.2, "R": 0.15}, "Pos": {"X": float(x), "Y": float(y)}, "Size": {"X": float(w), "Y": float(h)},
                                          "Text": t, "TextColor": {"B": 1.0, "G": 1.0, "R": 1.0}} for (t, x, y, w, h) in self.comments],
                            "NumComments": len(self.comments)})
        W('custom_guis.json', {"panels": []}); W('midi.json', {}); W('scope_config.json', {"parameters": [], "version": 2})
        W('description.json', {"Description": description})


def vf_router(name, value, lo, hi, excl="0"):
    v = value if isinstance(value, (list, tuple)) else [value]
    n = len(v)
    return {"Exclude_From_Snapshots": excl, "Name": name, "Value": [float(x) for x in v], "Min": [float(lo)] * n, "Max": [float(hi)] * n, "expanded": True}


def bus_router(name):
    return {"Exclude_From_Snapshots": "0", "Name": name, "expanded": True}


def formula_node(text, inputs, name, lines=10, width=460.0):
    """A Formula node (ofxSantiNodes): `inputs` = {label: default vector} (its ports are made from the formula's $iN.label)."""
    p = {"Formula": text, "Formula_Name": name, "Editor_Lines": str(lines), "Editor_Width": str(width), "Editor_Font_Size": "12",
         "Auto_Line_Wrap": "1", "expanded": True}
    for k, v in inputs.items(): p[k] = [float(x) for x in (v if isinstance(v, (list, tuple)) else [v])]
    return p
