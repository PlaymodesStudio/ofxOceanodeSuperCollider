#!/usr/bin/env python3.14
# Runs gen_snippet.py with stand-ins for gen.py's helpers (the same code and templates gen.py uses, read only; nothing is written
# to the app's data folder), prints the nodes, cables, bindings and lanes of the three tracks, checks that no two nodes overlap,
# and dumps everything to JSON for snippet_render.py.
#   python3.14 snippet_dryrun.py <work folder>
import os, sys, json, copy
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); SGD = os.path.dirname(HERE)
WORK = sys.argv[1] if len(sys.argv) > 1 else os.environ.get('ONELANE_WORK', '/private/tmp/claude-501/s/082639364471/scratchpad/onelane/work')
os.makedirs(WORK, exist_ok=True)
sys.path.insert(0, SGD)
import model

DATA = os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')
REF203 = os.path.join(DATA, 'Presets', 'GENERATIVE_MUSIC', '203--TRANSCENDANCE_DAW')
T0, T1, BPM = 60.0, 216.0, 80.0; SPB = 60.0 / BPM; SR = 44100
VF = "NSt3__16vectorIfNS_9allocatorIfEEEE"; VI = "NSt3__16vectorIiNS_9allocatorIiEEEE"; SQ2 = 2 ** 0.5
STRIPNAMES = {3: 'NOISE', 4: 'sinus A', 5: 'sinus B'}
def beat(t): return (t - T0) / SPB
# ---- gen.py's helpers, copied (same templates)
tl203 = json.load(open(os.path.join(REF203, 'timeline.json'))); _t = tl203['timelines'][0]
LANE_T = copy.deepcopy([x for x in _t['tracks'] if not x['isWaveTrack'] and x.get('channelSource') and x['clips']][0]['clips'][0]['lanes'][0])
for k in ('pianoHarmony', 'pianoFollowAs'): LANE_T.pop(k, None)
LANE_T['randomDeviation'].update(octave=0.0, octaveDirection=0, offset=0.0, pitch=0.0, velocity=0.0, length=0.0)
LANE_T.update(pianoNotes=[], bindingIds=[], expressionIds=[], pianoGateBindingId='', pianoPitchBindingId='', pianoVelocityBindingId='', probabilitySeed=1, name='')
_ids = {'n': 0}
def uid(p): _ids['n'] += 1; return 'sgd_%s_%d' % (p, _ids['n'])
def lane(kind, name, **kw):
    l = copy.deepcopy(LANE_T); l['laneType'] = kind; l['name'] = name; l['id'] = uid('lane'); l.update(kw); return l
def track(name, idx, **kw):
    t = {"bindings": [], "clips": [], "id": uid('track'), "name": name, "noteGroups": []}; t.update(kw); return t
def binding(path, vtype, default):
    return {"bypass": False, "clampToRange": True, "defaultValue": default, "id": uid('binding'), "laneType": "Curve", "mode": "Replace",
            "parameterPath": path, "rowHeight": 28.0, "valueScale": "", "valueType": vtype}
def esc(name):
    for ch in ' <>{}[],()/\\.#': name = name.replace(ch, '_')
    return name
def router_out(): return {"Name": "Out", "expanded": True, "Exclude_From_Snapshots": "0"}
strips = {}
def strip(idx, level, *a, **k): strips[idx] = float(level)
class Canvas:
    def __init__(self): self.nodes = {}; self.pos = {}; self.conn = {}
    def add(self, typ, num, params, xy):
        key = esc(typ) + '_%d' % num; assert key not in self.nodes, key
        self.nodes[key] = (typ, num, params); self.pos[key] = xy; return key
    def cable(self, src, sport, dst, dport):
        assert src in self.nodes and dst in self.nodes, (src, dst)
        self.conn.setdefault(src, {}).setdefault(sport, {}).setdefault(dst, {})[dport] = None

exec(open(os.path.join(HERE, 'gen_snippet.py')).read())

M, TS = model.build(os.path.join(WORK, 'mpresets'))
out = {}
def height(params): return 40 + 22 * (len([k for k in params if k not in ('expanded',)]) + 2)   # rows: parameters + ports (estimate)
for idx in (3, 4, 5):
    tr = TS[idx - 1]; mc = Canvas(); canvas = 'Macro 1 / Macro %d' % idx
    X = lambda i: (-320.0 + 460.0 * i, 40.0)
    ttl, lanes = noise_track(mc, X, canvas, tr) if idx == 3 else sinus_graph(idx, tr, mc, canvas, X)
    # overlap check: node boxes 420 wide, height from their rows; comment boxes as given
    boxes = [(k, x, y, 420.0, height(mc.nodes[k][2])) for k, (x, y) in mc.pos.items()]
    boxes += [('comment', x, y, w, h) for (t, x, y, w, h) in getattr(mc, 'comments', [])]
    bad = [(a[0], b[0]) for i, a in enumerate(boxes) for b in boxes[i + 1:]
           if a[1] < b[1] + b[3] and b[1] < a[1] + a[3] and a[2] < b[2] + b[4] and b[2] < a[2] + a[4]]
    L = lanes[0]
    print('== track %d %s: %d nodes, %d cables, %d bindings, %d lane(s), noteGroup voices %s, strip %s, overlaps %s'
          % (idx, ttl['name'], len(mc.nodes), sum(len(d) for s in mc.conn.values() for p in s.values() for d in p.values()),
             len(ttl['bindings']), len(lanes), [g['voices'] for g in ttl['noteGroups']], strips.get(idx), bad or 'none'))
    for k, (typ, num, params) in mc.nodes.items(): print('   %-26s at %-16s %s' % (k, mc.pos[k], {a: b for a, b in params.items() if a != 'expanded'}))
    for s, ports in mc.conn.items():
        for p, dsts in ports.items():
            for d, dps in dsts.items(): print('   cable %s.%s -> %s.%s' % (s, p, d, ','.join(dps)))
    for b in ttl['bindings']: print('   binding %s (%s)' % (b['parameterPath'], 'pitch' if b['id'] == L['pianoPitchBindingId'] else 'gate' if b['id'] == L['pianoGateBindingId'] else 'velocity'))
    pn = L['pianoNotes']
    print('   lane %s %s: %d notes, pitches %s, velocities x127 %s, lengths (beats) %s' % (L['laneType'], L['name'], len(pn), sorted(set(n['pitch'] for n in pn)),
          sorted(set(round(n['velocity'] * 127, 2) for n in pn)), sorted(set(round(n['durationBeats'], 4) for n in pn))))
    out[idx] = dict(nodes={k: [t, n, p] for k, (t, n, p) in mc.nodes.items()}, pos=mc.pos, conn=mc.conn, track=ttl, lanes=lanes,
                    comments=getattr(mc, 'comments', []))
json.dump(out, open(os.path.join(WORK, 'snippet_dump.json'), 'w'), indent=1)
print('dump', os.path.join(WORK, 'snippet_dump.json'))
