# Reaktor PolyComb 10 playing one of the ensemble's snapshots (rkstate.py), note 57 unless NOTE is set, DUR seconds (40).
#   rksnap.py <snapshot index> [REAPER param index=value ...]   -> nrt/snap<index>.wav, prints level and strongest pitches
import sys,os
from chain import *
import rkstate
from pcpitch import peaks
i=int(sys.argv[1]); E17='17_' if os.environ.get('ENS')=='17' else ''; pre=HERE+'/nrt/snap%s%d.vstpreset'%(E17,i); info=rkstate.write(i,pre)      # ENS=17: the older PolyComb 1.7 ensemble
fx=dict([f for f in TS[12]['fx'] if f['slot']==1][0]); fx['preset']=pre
sc=Score(); loaddefs(sc); vq(sc,1000,fx,np.eye(4),np.eye(4),np.zeros((4,4)),16,0)
for a in sys.argv[2:]:
    k,v=a.split('='); sc.ucmd(0.05,1000,'vstQuad','/set',int(k)-17,float(v))
D=float(os.environ.get('DUR','40')); sc.note(1000,'vstQuad',LEAD,D-3,int(os.environ.get('NOTE','57')),96)
out=HERE+'/nrt/snap%s%d%s.wav'%(E17,i,os.environ.get('TAG','')); sc.render(out,LEAD+D); x=load(out); s=x[4*SR:int((D-4)*SR)]
print(i,info,'level %.1f'%(10*np.log10((s**2).mean()*4+1e-30)),'|',peaks(s.sum(1),SR,8))
