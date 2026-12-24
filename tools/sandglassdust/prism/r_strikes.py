# Prism dry (reverb mix 0): NS strikes of one pitch, PER blocks apart, starting on a block boundary
from plib import *
import state,sys
NS=48; PER=4134*64; L0=344*64          # samples: 5.9995 s between strikes, first strike at 0.4992 s
D=0.09375
def strikes(p,ns=NS,vel=127,dur=D,preset=None,tag='s'):
    notes=[((L0+k*PER)/SR-LEAD,dur,p,vel) for k in range(ns)]
    out=W+'/nrt/%s%d.wav'%(tag,p)
    sc=Score(); loaddefs(sc); sc.vst(1000,'sgdI2',KEY,preset or W+'/presets/dry.vstpreset',outbus=0,t=0.0); transport(sc,1000,'sgdI2',0.0)
    for t,d,pp,v in notes: sc.note(1000,'sgdI2',t+LEAD,d,int(pp),int(v))
    sc.render(out,(L0+ns*PER)/SR,nch=2)
    x,_=read(out); return x[L0:,0]
if __name__=='__main__':
    for p in sys.argv[1:]:
        x=strikes(int(p)); print(p,len(x)/PER,np.round(db(rms(x)),2),flush=True)
