# Prism (REAPER track 11 "Arpegi HIRAJOSHI", Reaktor Prism, snapshot "Farewell") as a graph of existing SynthDefs.
# NOT applied: paste PRISM, prism_plan and prism_graph into tools/sandglassdust/gen.py (they use gen.py's own helpers: binding, lane,
# track, beat, STRIPNAMES, VI, T0, T1, SPB, SR) and call prism_graph from the `idx==11` branch, e.g.
#
#     elif NATIVE and idx==11:                      # Arpegi: Prism as SynthDefs -> echo, summed to mono and heard on the left only
#         nums={}; last,ncol,ttl,lanes=prism_graph(mc,canvas,tr,X(0)[0],X(0)[1],nums)
#         x=X(0)[0]+460.0*ncol
#         mc.add('SC VST',2,vst_node(2,F[2]),(x,X(0)[1]))                       # OhmBoyz, or the echo graph that replaces it
#         cm=mc.add('SC ChannelMapper*',nums['SC ChannelMapper*'],{"N_Chan":"2","Mapping":[1,1],"Gaincomp":[1,1],"expanded":True},(x+460.0,X(0)[1]))
#         mc.add('Router ScBus',1,router_out(),(x+920.0,X(0)[1]))
#         mc.cable(last,'Out','SC_VST_2','In'); mc.cable('SC_VST_2','Out',cm,'In'); mc.cable(cm,'Out','Router_ScBus_1','Value')
#         strip(idx,tr['vol']*2.2268,balance=-1.0)    # the graph's output is Prism's output level, 1:1: the strip stays as it was
#
# Every number comes from prism_voices.json (written by export.py from the measurements; REPORT.md says how each was found).
# SynthDef builds the app does not have yet and compiles when the preset first asks for them: EventADSR15, AudioMerge15_2,
# CustomResonatorFreqs15_18, ChannelMapper15. The others are installed (Noise15@type0, LinearGain15, LinearGain2, HPF15, LPF15,
# ChannelDuplicator2, MetaVerb2, ClipMinMax2, UnaryOps2, Arithmetic2@operation1).
import json, os

PRISM = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'prism', 'prism_voices.json')
                       if os.path.isdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'prism'))
                       else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'prism_voices.json')))


def prism_plan(notes, P=PRISM, blk=64.0 / 44100):
    """notes: [(start s, end s, pitch)] -> [(start, end, voice index, end of 'alive')].
    One voice of the graph per pitch (the track has 14 pitches), plus pitch 73 a second time (role 's').
    Prism itself has 6 voices and takes the oldest: a note is cut when the 6th note after it starts, and the note that takes a
    voice still ringing comes out louder (the voice's resonators are not cleared). So: 'alive' ends where that later note starts
    (else after alive_max_s), and the taking note plays on the 's' voice of its pitch when there is one; the voices of pitches
    74, 75, 76 are only ever played as taking notes on this track and carry the boost themselves."""
    names = [(v['pitch'], v['role']) for v in P['voices']]
    notes = sorted(notes); out = []
    for i, (a, b, p) in enumerate(notes):
        takes = i >= P['prism_voices'] and a - notes[i - P['prism_voices']][0] < P['ringing_s']
        v = names.index((p, 's')) if takes and (p, 's') in names else names.index((p, ''))
        end = a + P['alive_max_s']
        if i + P['prism_voices'] < len(notes) and notes[i + P['prism_voices']][0] < end: end = notes[i + P['prism_voices']][0]
        out.append([a, b, v, end])
    for k, n in enumerate(out):                      # a voice played again while still 'alive': close it two blocks before
        nxt = [m[0] for m in out[k + 1:] if m[2] == n[2]]
        if nxt and nxt[0] - 2 * blk < n[3]: n[3] = nxt[0] - 2 * blk
        if nxt and nxt[0] - 2 * blk < n[1]: n[1] = nxt[0] - 2 * blk
    return out


def prism_graph(mc, canvas, tr, x0, y0, nums, idx=11, P=PRISM):
    """Adds the graph to the track's macro canvas `mc`. nums: first free instance number per node type (as quadfx_graph).
    Returns (last node key, columns used, timeline track, lanes). The caller cables `last`'s Out onwards and sets the strip."""
    DX, DY = 460.0, 430.0; pos = lambda c, r: (x0 + DX * c, y0 + DY * r)
    def add(typ, params, xy):
        n = nums.setdefault(typ, 1); nums[typ] = n + 1; return mc.add(typ, n, dict(params, expanded=True), xy)
    V = len(P['voices']); NP = P['partials']; vec = lambda x: [float(x)] * V; NV = str(V)
    e = P['exciter']; al = P['alive_env']
    # --- exciter: an envelope per voice (a burst: 25 ms time constant, cut by its gate after 28..38 ms) x (white noise + a constant)
    env = add('SC EventADSR*', {"N_Chan": NV, "Trigger": [0] * V, "Gate": [0] * V, "Attack": vec(e['attack']), "Decay": vec(e['decay']),
                                "Sustain": vec(e['sustain']), "Release": vec(e['release']), "Peak": vec(e['peak'])}, pos(0, 0))
    noi = add('SC Noise*', {"N_Chan": NV, "Type": 0, "Density": vec(0.5), "Levels": vec(0)}, pos(1, 0))          # Type 0 = White; Levels comes from the cable
    imp = add('SC LinearGain*', {"N_Chan": NV, "Gain": vec(P['impulse_gain'])}, pos(1, 1))                         # the envelope itself: the "impulse" part
    mrg = add('SC AudioMerge*', {"N_Chan": NV, "On": "1", "nInputs": "2"}, pos(2, 0))
    hp = add('SC HPF*', {"N_Chan": NV, "Freq": [float(x) for x in P['exciter_hp_hz']], "Drywet": vec(1)}, pos(3, 0))  # 0.8 x the voice's fundamental
    lp = add('SC LPF*', {"N_Chan": NV, "Freq": [float(x) for x in P['exciter_lp_hz']], "Drywet": vec(1)}, pos(4, 0))  # 6 x the voice's fundamental
    # --- the modal bank: 18 resonators per voice, [voice 1's 18, voice 2's 18, ...]
    flat = lambda k: [float(x) for v in P['voices'] for x in v[k]]
    res = add('SC CustomResonatorFreqs*', {"N_Chan": NV, "Partials": str(NP), "Freqarray": flat('freq'), "Decayarray": flat('t60'),
                                           "Amparray": flat('amp'), "Levels": vec(1), "Mix": vec(1), "Send": vec(1)}, pos(5, 0))
    # --- a voice Prism takes away is cut: a gain per voice, held open by the 'alive' envelope
    alv = add('SC EventADSR*', {"N_Chan": NV, "Trigger": [0] * V, "Gate": [0] * V, "Attack": vec(al['attack']), "Decay": vec(al['decay']),
                                "Sustain": vec(al['sustain']), "Release": vec(al['release']), "Peak": vec(al['peak'])}, pos(5, 1))
    vca = add('SC LinearGain*', {"N_Chan": NV, "Gain": vec(0)}, pos(6, 0))                                           # Gain comes from the cable
    mono = add('SC ChannelMapper*', {"N_Chan": NV, "Mapping": [1] * V, "Gaincomp": [0] * V}, pos(7, 0))             # every voice on channel 1
    dup = add('SC ChannelDuplicator*', {"N_Chan": "2", "Idx": [0, 0]}, pos(8, 0))                                    # Prism's voices are mono: L = R into the reverb
    r = P['reverb']
    rev = add('SC MetaVerb*', {"N_Chan": "2", "On": "1", "Size": r['size'], "Locut": r['locut'], "Hicut": r['hicut'], "Mix": r['mix']}, pos(9, 0))
    # --- Prism's output soft clip: y = x - 4/27 x^3 on x limited to +-1.5
    c = P['soft_clip']
    clp = add('SC ClipMinMax*', {"N_Chan": "2", "Min": [-c['limit']] * 2, "Max": [c['limit']] * 2}, pos(10, 0))
    cub = add('SC UnaryOps*', {"N_Chan": "2", "Operation": 4}, pos(10, 1))                                           # Cube
    c3 = add('SC LinearGain*', {"N_Chan": "2", "Gain": [c['cubic']] * 2}, pos(11, 1))
    sub = add('SC Arithmetic*', {"N_Chan": "2", "Operation": 1}, pos(11, 0))                                         # Subtract: In1 - In2
    for a, ap, b, bp in ((env, 'Out', noi, 'Levels'), (env, 'Out', imp, 'In'), (noi, 'Out', mrg, 'In1'), (imp, 'Out', mrg, 'In2'),
                         (mrg, 'Out', hp, 'In'), (hp, 'Out', lp, 'In'), (lp, 'Out', res, 'In'), (res, 'Out', vca, 'In'), (alv, 'Out', vca, 'Gain'),
                         (vca, 'Out', mono, 'In'), (mono, 'Out', dup, 'In'), (dup, 'Out', rev, 'In'), (rev, 'Out', clp, 'In'),
                         (clp, 'Out', sub, 'In1'), (clp, 'Out', cub, 'In'), (cub, 'Out', c3, 'In'), (c3, 'Out', sub, 'In2')):
        mc.cable(a, ap, b, bp)

    # --- the timeline: two gate lanes of V rows (row = voice). Gate and Trigger of an envelope are bound to the same lane, so both
    # change in the same control block (the kernel needs the trigger's edge while the gate is up).
    ttl = track(STRIPNAMES[idx], idx, channelSource=env, channelCanvas=canvas)
    bn = [binding('%s::%s/%s' % (canvas, env, par), VI, '0') for par in ('Gate', 'Trigger')]
    ba = [binding('%s::%s/%s' % (canvas, alv, par), VI, '0') for par in ('Gate', 'Trigger')]
    ttl['bindings'] += bn + ba
    BLK = 64.0 / SR
    notes = [(max(a, T0), min(b, T1), p) for a, b, p, v in tr['notes'] if b - a > 1e-3 and b > T0 and a < T1]
    assert all(abs((b - a) - P['note_length_s']) < 2e-3 for a, b, p in notes), "the fit is for 93.75 ms notes (every note of the track)"
    assert all(v == 127 for a, b, p, v in tr['notes'] if b > T0 and a < T1), "the fit is for velocity 127 (every note of the track)"
    rows_n = [[] for _ in range(V)]; rows_a = [[] for _ in range(V)]
    for a, b, v, end in prism_plan(notes, P, BLK):
        # The exciter's gate is the voice's burst length (28..38 ms, Prism's exciter envelope), not the note's length. It ends one
        # control block early: a control-rate gate's release starts a block after it falls (noise/REPORT.md)
        rows_n[v].append({"startBeat": beat(a), "durationBeats": max(P['voices'][v]['exciter_gate_s'] - BLK, BLK) / SPB, "velocity": 1.0})
        rows_a[v].append({"startBeat": beat(a), "durationBeats": (min(end, T1) - a) / SPB, "velocity": 1.0})
    lanes = [lane('MultiGate', 'notes', bindingIds=[x['id'] for x in bn], multiGateRows=rows_n, multiRowCount=V),
             lane('MultiGate', 'alive', bindingIds=[x['id'] for x in ba], multiGateRows=rows_a, multiRowCount=V)]
    return sub, 12, ttl, lanes


if __name__ == '__main__':
    # self-test with stand-ins for gen.py's helpers: builds the graph for the track's notes and prints what it made
    import sys
    HERE = os.path.dirname(os.path.abspath(__file__))
    T0, T1, SPB, SR = 60.0, 216.0, 0.75, 44100; VI = 'vector<int>'; STRIPNAMES = {11: 'Arpegi HIRAJOSHI'}
    beat = lambda t: (t - T0) / SPB
    _n = [0]
    def uid(p): _n[0] += 1; return '%s_%d' % (p, _n[0])
    def binding(path, vtype, default): return {"id": uid('binding'), "parameterPath": path, "valueType": vtype, "defaultValue": default}
    def lane(kind, name, **kw): return dict(laneType=kind, name=name, id=uid('lane'), **kw)
    def track(name, idx, **kw): return dict(name=name, bindings=[], **kw)
    class Canvas:
        def __init__(s): s.nodes = {}; s.pos = {}; s.conn = []
        def add(s, typ, num, params, xy):
            key = typ.replace(' ', '_') + '_%d' % num; assert key not in s.nodes; s.nodes[key] = params; s.pos[key] = xy; return key
        def cable(s, a, ap, b, bp): assert a in s.nodes and b in s.nodes; s.conn.append((a, ap, b, bp))
    tj = json.load(open(os.path.join(HERE, 'track11.json'))); tr = {'notes': [tuple(n) for n in tj['notes']]}
    mc = Canvas(); nums = {}
    last, ncol, ttl, lanes = prism_graph(mc, 'root#Macro_11', tr, 0.0, 0.0, nums)
    print('nodes:')
    for k, p in mc.nodes.items(): print('   %-28s at %-16s %s' % (k, mc.pos[k], {a: (b if not isinstance(b, list) or len(b) <= 2 else '[%d values]' % len(b)) for a, b in p.items() if a != 'expanded'}))
    assert len(set(mc.pos.values())) == len(mc.pos), 'two nodes on the same spot'
    print('cables:', len(mc.conn)); print('last node:', last, '| next free numbers:', nums)
    for l in lanes: print('lane', l['name'], 'rows with notes:', [(i, len(r)) for i, r in enumerate(l['multiGateRows']) if r])
    plan = prism_plan([(a, b, p) for a, b, p, v in tr['notes'] if b > T0 and a < T1])
    print('first run: (start, length ms, voice pitch+role, alive s)')
    for a, b, v, end in plan[:8]: print('   %.4f  %.2f  %s%s  %.4f' % (a, 1000 * (b - a), PRISM['voices'][v]['pitch'], PRISM['voices'][v]['role'], end - a))
