#!/usr/bin/env python3.14
# Plays what gen_snippet.py writes (snippet_dryrun.py's dump: node files, cables, bindings, the one Piano Roll lane and its
# note group's voices) through scsynth -N, the way the app would, and compares it sample by sample with graphs.py's one-lane
# graphs, the ones every measurement in REPORT.md was made on. Identical output = the snippet is what was measured.
#   python3.14 snippet_render.py            (after prepare.py and snippet_dryrun.py)
import os, sys, json, numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from rig import *
import graphs, sdparse

D = json.load(open(os.path.join(WORK, 'snippet_dump.json')))
CTL = {}
def controls(defname):
    if defname not in CTL:
        d = sdparse.parse(os.path.join(WORK, 'defs', defname + '.scsyndef'))[0]
        idx = sorted(d['names'], key=lambda x: x[1]); sizes = {}
        for k, (n, i) in enumerate(idx): sizes[n] = (idx[k + 1][1] if k + 1 < len(idx) else len(d['init'])) - i
        CTL[defname] = sizes
    return CTL[defname]

def build(idx, live=False):
    g = D[str(idx)]; r = Rig(nout=4)
    nodes = g['nodes']; conn = g['conn']
    # execution order: sources before the nodes they feed
    deps = {k: set() for k in nodes}
    for s, ports in conn.items():
        for p, dsts in ports.items():
            for d in dsts: deps[d].add(s)
    order = []
    while len(order) < len(nodes):
        for k in sorted(nodes, key=lambda k: (g['pos'][k][1], g['pos'][k][0])):
            if k not in order and deps[k] <= set(order): order.append(k); break
    defs = {}
    for k in order:
        typ, num, params = nodes[k]
        if typ == 'Router ScBus': continue
        n = int(params['N_Chan']); dn = typ[3:-1] + str(n); defs[k] = dn; sizes = controls(dn)
        outs = tuple(c for c, sz in sizes.items() if c in ('out', 'output', 'last_mono'))
        ctl = {}
        for p, v in params.items():
            if p in ('N_Chan', 'expanded'): continue
            c = p.lower(); sz = sizes.get(c)
            if c == 'sync_to_transport': ctl[c] = v; continue          # an inspector switch of the node, not a control
            if sz is None: raise SystemExit('%s has no control %s' % (dn, c))
            v = float(v) if isinstance(v, str) else v
            ctl[c] = [float(x) for x in v] if isinstance(v, list) else ([float(v)] * sz if sz > 1 else float(v))
        init = None
        if dn.startswith('RegisterNoise'):      # no transport offline: Sync off, the register started at the render's first sample
            ctl.pop('sync_to_transport', None); ctl.pop('position', None); init = dict(position=-LEAD * SR, tsync=0.0)
        r.node(k, dn, n, ctl, outs=outs, init=init)
    for s, ports in conn.items():
        for p, dsts in ports.items():
            for d, dps in dsts.items():
                for dp in dps:
                    if d == 'Router_ScBus_1': r.to_hw(s, 0, port=p.lower()); continue
                    c = dp.lower()
                    if c + '_ar' in controls(defs[d]): r.cable(s, d, c, port=p.lower())
                    else: r.inp(s, d, c, port=p.lower())
    for k in order:                         # unconnected In.ar inputs read the silent bus, as serverManager sets them
        if k not in defs: continue
        for c in controls(defs[k]):
            if c in ('in', 'in1', 'in2') and not any(k in dsts and c in [x.lower() for x in dsts[k]] for ports in conn.values() for dsts in ports.values()):
                r.silent(k, c)
    # the lane
    L = g['lanes'][0]; trk = g['track']
    B = {b['id']: b['parameterPath'].split('::')[1].split('/') for b in trk['bindings']}
    voices = trk['noteGroups'][0]['voices']
    notes = [(T0 + n['startBeat'] * SPB, T0 + (n['startBeat'] + n['durationBeats']) * SPB, n['pitch'], n['velocity']) for n in L['pianoNotes']]
    target = lambda bid: (B[bid][0], B[bid][1].lower())
    graphs.LATENCY_MS = trk.get('latencyOffsetMs', 0.0) if live else 0.0     # the track's offset: live scheduler only
    graphs.drive_onelane(r, notes, voices, live, target(L['pianoPitchBindingId']), target(L['pianoVelocityBindingId']), target(L['pianoGateBindingId']))
    return r

if __name__ == '__main__':
    for idx in (3, 4, 5):
        N = notes_of(idx); dur = st(T1) + (2.0 if idx == 3 else TAIL)
        for live in (False, True):
            a = build(idx, live)
            graphs.LATENCY_MS = D[str(idx)]['track'].get('latencyOffsetMs', 0.0) if live else 0.0
            ref = graphs.noise_onelane(N, live=live, locked='register') if idx == 3 else graphs.sinus_onelane(idx, N, live=live, ghosts='note' if idx == 5 else 'none')
            seed = None
            pa, pb = tmp('sa'), tmp('sb')
            xa = a.render(pa, dur, seed=seed)[:, :2]; xb = ref.render(pb, dur, seed=seed)[:, :2]; os.remove(pa); os.remove(pb)
            m = min(len(xa), len(xb))
            print('track %d %-6s snippet vs measured graph: max |difference| %g, peak %.5f, rms %.6f / %.6f'
                  % (idx, 'live' if live else 'render', float(np.abs(xa[:m] - xb[:m]).max()), float(np.abs(xa).max()),
                     float(np.sqrt(np.mean(xa[:m] ** 2))), float(np.sqrt(np.mean(xb[:m] ** 2)))))
