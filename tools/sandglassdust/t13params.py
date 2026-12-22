# Reaktor PolyComb A / B alone (saved state, note 57) with one automated parameter moved: what Cut, bend and Detune do.
#   t13params.py <13|14> <tag> <param index> <value> [...]
import sys,os
from chain import *
t=int(sys.argv[1]); tag=sys.argv[2]; tr=TS[t-1]; F={f['slot']:f for f in tr['fx']}
sc=Score(); loaddefs(sc); vq(sc,1000,F[1],np.eye(4),np.eye(4),np.zeros((4,4)),16,0)
for i in range(3,len(sys.argv),2): sc.ucmd(0.05,1000,'vstQuad','/set',int(sys.argv[i]),float(sys.argv[i+1]))
D=float(os.environ.get("DUR","20")); NOTE=int(os.environ.get("NOTE","57")); sc.note(1000,"vstQuad",LEAD,D+10,NOTE,96); out=HERE+"/nrt/c%ds_%s.wav"%(t,tag); sc.render(out,LEAD+D); print(out)
