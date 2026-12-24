# Paired renders of the same events with Prism's reverb mix at 0 (dry), as saved (0.65) and 1.0: the reverb as a system
from plib import *
import state
D=0.09375
P={'dry':state.write(W+'/presets/dry.vstpreset',{788:0.0}),'sav':PRESET,'wet':state.write(W+'/presets/wet.vstpreset',{788:1.0})}
seqA=[(0.25*i,D,36+i,127) for i in range(61)]                       # chromatic sweep: broadband material
run=[(a-75.0,b-a,p,v) for a,b,p,v in NOTES if 75.0<=a<76.0]            # the track's first run
if __name__=='__main__':
    for k,p in P.items():
        x=prism(seqA,W+'/nrt/revA_%s.wav'%k,24.0,preset=p); print(k,'A',x.shape,np.round(db(rms(x)),2))
        x=prism(run,W+'/nrt/revR_%s.wav'%k,12.0,preset=p); print(k,'run',x.shape,np.round(db(rms(x)),2))
    x=prism(seqA,W+'/nrt/revA_dry2.wav',24.0,preset=P['dry'])
