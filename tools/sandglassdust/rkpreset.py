# Reaktor (the PolyComb instrument slot of track 13) with any plugin state file: note NOTE (57), DUR seconds (20).
#   rkpreset.py <state.vstpreset> <tag>   -> nrt/rkp_<tag>.wav, prints level, strongest pitches and the plugin's messages
import sys,os
from chain import *
from pcpitch import peaks
fx=dict([f for f in TS[12]['fx'] if f['slot']==1][0]); fx['preset']=os.path.abspath(sys.argv[1]); tag=sys.argv[2]
sc=Score(); loaddefs(sc); vq(sc,1000,fx,np.eye(4),np.eye(4),np.zeros((4,4)),16,0)
D=float(os.environ.get('DUR','20')); sc.note(1000,'vstQuad',LEAD,D-3,int(os.environ.get('NOTE','57')),96)
out=HERE+"/nrt/rkp_%s.wav"%tag; r=sc.render(out,LEAD+D)
if r.returncode: print(tag,"scsynth exit",r.returncode); sys.exit()
x=load(out); s=x[4*SR:int((D-4)*SR)]
print(tag,'level %.1f'%(10*np.log10((s**2).mean()*4+1e-30)),'per ch',np.round(10*np.log10((s**2).mean(0)+1e-30),1),'|',peaks(s.sum(1),SR,8))
print('  plugin log:',[l for l in (r.stdout+r.stderr).split('\n') if any(k in l for k in ('rror','ould not','ailed','issing','WARN'))][:4])
