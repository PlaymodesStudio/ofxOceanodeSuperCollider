# Writes prism_voices.json: every number the graph needs (gen_snippet.py reads it; so does nothing else)
import json,pmodel,graph
t=pmodel.table()
out=dict(
 about="Prism (REAPER track 11, snapshot Farewell) as existing SynthDefs: values fitted on Prism renders, see REPORT.md",
 voices=[dict(pitch=v['pitch'],role=v['role'],exciter_gate_s=round(v['burst'],6),f0=round(v['f0'],4),freq=[round(x,3) for x in v['freq']],t60=[round(x,5) for x in v['t60']],amp=[float('%.6g'%x) for x in v['amp']],boost_db=v['boost_db']) for v in t],
 partials=pmodel.NP,exciter=pmodel.EXC,impulse_gain=pmodel.IMP,
 exciter_hp_hz=[round(pmodel.FILT['hp']*v['f0'],2) for v in t],exciter_lp_hz=[round(min(20000.0,pmodel.FILT['lp']*v['f0']),2) for v in t],
 alive_env=dict(attack=0.01,decay=100.0,sustain=1.0,release=1.0,peak=1.0),
 reverb=graph.REV,soft_clip=dict(limit=1.5,cubic=4/27.0),
 prism_voices=6,alive_max_s=7.0,ringing_s=1.5,note_length_s=pmodel.GATE)
json.dump(out,open(pmodel.W+'/prism_voices.json','w'),indent=1)
print('voices',len(out['voices']),'amp max',max(max(v['amp']) for v in out['voices']),'t60',min(min(v['t60']) for v in out['voices']),max(max(v['t60']) for v in out['voices']),'freq',min(min(v['freq']) for v in out['voices']),max(max(v['freq']) for v in out['voices']))
