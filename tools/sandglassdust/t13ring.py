# Ring time of the Reaktor PolyComb resonator: the saved state at note 57 with the post filter opened and its modulation off;
# at 8 s the PRE-CUT filter is shut (cutoff 0, its modulation 0), so only the comb's own ring remains. Prints the decay.
#   t13ring.py <13|14>
import sys,os
from chain import *
t=int(sys.argv[1]); tr=TS[t-1]; F={f['slot']:f for f in tr['fx']}
sc=Score(); loaddefs(sc); vq(sc,1000,F[1],np.eye(4),np.eye(4),np.zeros((4,4)),16,0)
S=lambda tt,idx,v: sc.ucmd(tt,1000,'vstQuad','/set',idx-17,float(v))      # indices as REAPER lists them (plugin index = that - 17)
S(0.05,98,1.0); S(0.05,102,0.5); S(0.05,101,0.5)       # POST-CUT: Cut open, LFO2 and LFO1 amounts to centre (none)
S(0.05,126,0.0); S(0.05,130,0.0)                       # Post-trem and Pre-trem depth 0
sc.note(1000,'vstQuad',LEAD,40.0,57,96)
S(LEAD+8.0,118,0.5); S(LEAD+8.0,119,0.5); S(LEAD+8.0,117,0.0)   # PRE-CUT: modulation off, cutoff to the bottom
out=HERE+'/nrt/c%dring.wav'%t; sc.render(out,LEAD+20.0); x=load(out)
lv=lambda a,b: 10*np.log10((x[int(a*SR):int(b*SR)]**2).mean()*4+1e-30)
print(t,'before',round(lv(6,8),1),'| after the cut, per 0.25 s:',' '.join('%.0f'%lv(8+k*0.25,8.25+k*0.25) for k in range(24)))
