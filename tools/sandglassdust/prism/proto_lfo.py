# Prototype (scratch only, proto/MetaVerbX2 = MetaVerb with a multiplier on its LFO rate): one reverb running over the five pings
# (0.5, 8.5, 16.5, 24.5, 32.5 s), residual against Prism's reverb (mix 1) in the first 250 ms and first 1 s of each ping
import sys,numpy as np
from scr import *
from an import ld
from revsys import resdb
d=ld('blip_dry')[:,0]; s=ld('blip_wet'); wf.write(W+'/nrt/blip_dry_mono.wav',d); PER=1/(0.66*(SR/4)/9700)
def run(mul,zero,L2=2.0):
    """zero: time after Prism's load at which the LFO phase is zero"""
    per=PER/mul; t0=L2-0.5+zero
    while t0>L2-0.45: t0-=per
    g=G(); g.synth(t0,'MetaVerbX2',dict(**{'in':16,'out':0},size=0.73,locut=0.305,hicut=0.555,mix=1.0,lfomul=mul)); g.play(L2,W+'/nrt/blip_dry_mono.wav',16)
    y=g.render(W+'/nrt/proto_out.wav',40.0+L2,defdir=W+'/proto')[int((L2-0.5)*SR):]   # y[0] = Prism's load time
    out=[]
    for i in range(5):
        a=int((0.5+8*i)*SR); r=[min(resdb(np.roll(y[a:a+n,c],lag),s[8*i*SR:8*i*SR+n,c]) for lag in range(0,12)) for n in (int(.25*SR),SR) for c in (0,)]
        out.append(r)
    return np.array(out)
if __name__=='__main__':
    for mul,zero in [(float(a.split(',')[0]),float(a.split(',')[1])) for a in sys.argv[1:]]:
        o=run(mul,zero); print('LFO x%.4f, zero at %.3f s: residual first 250 ms per ping %s | first 1 s %s'%(mul,zero,np.round(o[:,0],1),np.round(o[:,1],1)),flush=True)
