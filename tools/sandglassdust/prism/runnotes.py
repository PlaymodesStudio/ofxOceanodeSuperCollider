# Per note of the runs: mean power of the fundamental (and partial 2) 150 ms after its note-on, over the 24 runs; Prism against the model and the single-strike target
import sys,numpy as np
from plib import *
from het import demod
from r_runs import RP,L0,RUNA,RUNB,STEP
import pmodel
def note_levels(path,kind,nr=24,h=1,at=0.15,bw=12.0):
    x=read(path)[0][L0:,0]; ps=RUNA if kind=='A' else RUNB; tb=pmodel.targets(); out=[]
    for i,p in enumerate(ps):
        f=tb[p][h-1][0]; v=[]
        for k in range(nr):
            s=x[k*RP:k*RP+int(1.2*SR)]; e=np.abs(demod(np.concatenate([np.zeros(8820),s]),f,bw))[8820:]
            v.append(e[int((i*STEP+at)*SR)]**2)
        out.append((p,10*np.log10(np.mean(v)),np.std(10*np.log10(v))))
    return out
if __name__=='__main__':
    tb=pmodel.targets()
    for kind in ('A','B'):
        for h in (1,2):
            a=note_levels(W+'/nrt/runs%s_dry.wav'%kind,kind,h=h); b=note_levels(W+'/nrt/mruns%s_dry.wav'%kind,kind,h=h)
            print('run',kind,'partial',h,': pitch | Prism in the run | model in the run | single-strike target at +150 ms | Prism run - target')
            for (p,la,sa),(_,lb,sb) in zip(a,b):
                f,d,pw=tb[p][h-1]; tg=pw-d*(0.15-0.09375)
                print('   %d | %6.1f (sd %.1f) | %6.1f (sd %.1f) | %6.1f | %+.1f'%(p,la,sa,lb,sb,tg,la-tg))
