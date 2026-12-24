# Per note of the runs (96 runs of each kind, dry): mean power of partials 1..8 at +150 ms (+130 ms above the 4th), model - Prism.
# 'fit' adds the differences of the voice-taking notes (7th and 8th of a run, partials 1..4) to pmodel.BOOST -> boost.json
import sys,json,numpy as np
from plib import *
from het import demod
from r_runs import L0,RUNA,RUNB,STEP,RP8,NR8
import pmodel
D=0.09375
def levels(path,kind,nh=8):
    x=read(path)[0][L0:,0]; ps=RUNA if kind=='A' else RUNB; tb=pmodel.targets(); out=np.zeros((8,nh))
    for i,p in enumerate(ps):
        for h in range(1,nh+1):
            f=tb[p][h-1][0]; at=0.13 if h>4 else 0.15; bw=12.0 if h<3 else 20.0; v=[]
            for k in range(NR8):
                s=x[k*RP8:k*RP8+int(1.5*SR)]; e=np.abs(demod(np.concatenate([np.zeros(8820),s]),f,bw))[8820:]; v.append(e[int((i*STEP+at)*SR)]**2)
            out[i,h-1]=10*np.log10(np.mean(v))
    return out
if __name__=='__main__':
    boost={k:list(v) for k,v in pmodel.BOOST.items()}; allnon=[]
    for kind in ('A','B'):
        a=levels(W+'/nrt/runs8%s_dry.wav'%kind,kind); b=levels(W+'/nrt/mruns8%s_dry.wav'%kind,kind); d=b-a; ps=RUNA if kind=='A' else RUNB
        print('run',kind,': model - Prism, dB, partials 1..8 (rows = notes 1..8)')
        for i,p in enumerate(ps): print('   %d %d  '%(i+1,p)+' '.join('%+5.1f'%x for x in d[i]))
        allnon.append(d[:6])
        for i in (6,7):
            key=(ps[i],'s') if (ps[i],'s') in pmodel.VOICES and kind=='B' else (ps[i],'')
            boost[key]=[round(float(boost[key][h]-d[i,h]),2) for h in range(4)]
    n=np.concatenate(allnon); print('notes 1..6: mean %+.2f dB, sd over cells %.2f (per partial %s)'%(n.mean(),n.std(),np.round(n.mean(0),2)))
    if 'fit' in sys.argv:
        json.dump({'%d,%s'%k:v for k,v in boost.items()},open(W+'/boost.json','w'),indent=1); print('boost.json',boost)
