# Where is Prism's reverb LFO, and how fast? For a ping at 0.5 s and one at 16.5 s after Prism's load: the start time of MetaVerb2
# (its LFO starts with it) that best nulls the first 250 ms of Prism's wet ping (reverb mix 1), same dry ping as input.
import sys,numpy as np
from scr import *
from an import ld
from revsys import resdb
d=ld('blip_dry')[:,0]; s=ld('blip_wet'); LEAD=0.5; PERIOD=1/(0.66*(SR/4)/9700)
def best(i,steps=48):
    seg=d[i*8*SR:i*8*SR+2*SR]; wf.write(W+'/nrt/lfo_in.wav',seg); ref=s[i*8*SR:i*8*SR+2*SR]; L2=2.0; out=[]
    for k in range(steps):
        t0=L2-0.01-k*PERIOD/steps
        g=G(); g.synth(t0,'MetaVerb2',dict(**{'in':16,'out':0},size=0.73,locut=0.305,hicut=0.555,mix=1.0)); g.play(L2,W+'/nrt/lfo_in.wav',16)
        y=g.render(W+'/nrt/lfo_out.wav',2.0+L2)[int(L2*SR):]; n=int(0.25*SR)
        r=min(resdb(np.roll(y[:n,0],lag),ref[:n,0]) for lag in range(0,12)); out.append(((L2-t0)%PERIOD,r))
    return out
for i in (0,1,2,3,4):
    o=best(i); b=min(o,key=lambda x:x[1]); tn=LEAD+8*i
    print('ping at %.1f s (note %d): best null %.1f dB with the LFO started %.3f s before the ping (mod %.4f s); worst %.1f dB'%(tn,(48,61,73,85,97)[i],b[1],b[0],PERIOD,max(o,key=lambda x:x[1])[1]))
    print('    => LFO phase zero at %.3f s after Prism\'s load (mod period)'%((tn-b[0])%PERIOD))
