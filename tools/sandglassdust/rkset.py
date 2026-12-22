# Reaktor PolyComb A / B alone (saved state, note 57, 40 s) with any controls moved, to isolate one stage at a time.
#   rkset.py <13|14> <tag> <REAPER param index>=<value> ...      (indices as fxdump.txt lists them; plugin index = that - 17)
import sys,os
from chain import *
t=int(sys.argv[1]); tag=sys.argv[2]; tr=TS[t-1]; F={f['slot']:f for f in tr['fx']}
sc=Score(); loaddefs(sc); vq(sc,1000,F[1],np.eye(4),np.eye(4),np.zeros((4,4)),16,0)
for a in sys.argv[3:]:
    i,v=a.split('='); sc.ucmd(0.05,1000,'vstQuad','/set',int(i)-17,float(v))
D=float(os.environ.get('DUR','40')); sc.note(1000,'vstQuad',LEAD,D+10,int(os.environ.get('NOTE','57')),96)
out=HERE+'/nrt/c%dx_%s.wav'%(t,tag); sc.render(out,LEAD+D); x=load(out); s=x[5*SR:int((D-2)*SR)]
print(tag,'level %.1f'%(10*np.log10((s**2).mean()*4+1e-30)),'per channel',np.round(10*np.log10((s**2).mean(0)+1e-30),1),'peak %.3f'%np.abs(x).max())
