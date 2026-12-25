# gen.py-ready: the Arpegi track (11) on ONE note lane, with a LOCAL copy of the PRISM design (the library macro
# Macros/AUDIO/SYNTH/PRISM is a copy of the same nodes; the song keeps its own).
#
# To use it in gen.py (not applied here):
#   1. near the top:   sys.path.insert(0, os.path.join(HERE, 'macros')); import prism_design as PD
#   2. paste prism_track_onelane() below prism_graph()
#   3. in the `elif NATIVE and idx==11:` branch replace
#          last,ncol,ttl,lanes=prism_graph(mc,canvas,tr,X(0)[0],X(0)[1],nums)
#      by  last,ncol,ttl,lanes=prism_track_onelane(mc,canvas,tr,X(0)[0],X(0)[1],nums)
#      (the OhmBoyz graph, the output router and the strip level stay as they are: the output level is Prism's in both)
# Uses gen.py's track(), binding(), note_lane(), STRIPNAMES, VF.


def prism_track_onelane(mc, canvas, tr, x0, y0, nums, idx=11):
    """Prism as 6 voices driven by one ordinary note lane (Pitch, Gate, Velocity of each voice; the note track allocates the
    voices as Prism does: a free voice, else the oldest, which goes on ringing at the new pitch). Nodes as in the PRISM library
    macro (prism_design.build), without its Pitch / Gate / Velocity routers: the lane is bound to the Formula's pitch / gate / vel.
    Returns (last node key, columns used, timeline track, lanes) as prism_graph does; the caller cables `last`'s Out onwards."""
    K = PD.build(mc, x0, y0, routers=False, nums=nums)
    fm = K['formula']
    ttl = track(STRIPNAMES[idx], idx, channelSource=fm, channelCanvas=canvas)
    bp = binding('%s::%s/pitch' % (canvas, fm), VF, '60')
    bg = binding('%s::%s/gate' % (canvas, fm), VF, '0')
    bv = binding('%s::%s/vel' % (canvas, fm), VF, '1')
    ttl['bindings'] += [bp, bg, bv]
    ttl['noteGroups'].append({"id": uid('notes'), "name": tr['name'], "pitch": bp['id'], "gate": bg['id'], "velocity": bv['id'],
                              "duration": "", "durationDecided": False, "filter": "", "filterDecided": False, "stutter": "",
                              "stutterDecided": False, "expanded": False, "rowHeight": 48.0, "voices": PD.V})
    lanes = [note_lane(tr, bp['id'], bg['id'], bv['id'])]       # the notes as played: pitch, length, velocity
    return K['out'], 14, ttl, lanes
