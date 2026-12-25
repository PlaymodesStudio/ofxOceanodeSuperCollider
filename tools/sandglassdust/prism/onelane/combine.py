# prism_law.json (law.py) + prism_amp.json (amps.py) + tab/vel61.json (vel.py) -> prism_onelane.json, the table prism_design.py reads
import json,numpy as np,os
W=os.path.dirname(os.path.abspath(__file__))
L=json.load(open(W+'/prism_law.json')); A=json.load(open(W+'/prism_amp.json')); V=json.load(open(W+'/tab/vel61.json'))
g16=[0.995*(V['16'][i]['power_off_db']-V['127'][i]['power_off_db']) for i in range(8)]     # x 0.995 and gamma 1.24: fitted on velocities 16..96
rat=A['ratios']; x=np.log2(rat)
sl=(g16[7]-g16[6])/(x[7]-x[6]); vg=g16+[g16[7]+sl*(x[k]-x[7]) for k in range(8,18)]      # partials 9..18: the last slope per octave
lev=L['level_poly']+[list(np.array(L['level_poly'][12])+np.array([0,0,0,o])) for o in A['cl_l']]
out=dict(source='48 strikes of Reaktor Prism (state of sandglassdust track 11, reverb off) at 24 pitches 30..102; 24 held 2 s at 36 48 64 84 96; 24 at velocities 16..127 (pitch 61)',
  ratios=rat, cents_poly=L['cents_poly'], rate1_61=L['rate1_61'], k_partial=L['k_partial'], k_semitone=L['k_semitone'], hold=L['hold'],
  level_poly=lev, level_clamp=[30.0,102.0], g_poly=A['g_poly'], g_x=[66.0,42.0], tau0=A['tau0'], tau_oct=A['tau_oct'], imp=A['imp'], hp=0.8, lp=6.0,
  vel_tilt=vg, vel_gamma=1.24, vel_ref=16.0)
json.dump(out,open(W+'/prism_onelane.json','w'),indent=1)
