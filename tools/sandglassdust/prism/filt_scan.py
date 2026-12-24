# Exciter filter cutoffs: band levels of single strikes in the key-down window (0..94 ms) and after (100..300 ms), model - Prism
import sys,json
from partials import *
import pmodel,m_strikes
E=[44,88,177,354,707,1414,2828,5657,11314,22050]
def bands(p,tag):
    S=load(p,tag); N=1<<14; out=[]
    for (t0,t1) in ((0.0,0.094),(0.1,0.3)):
        f,P=meanspec(S,t0,t1,N); out.append([10*np.log10(P[(f>=a)&(f<b)].sum()+1e-30) for a,b in zip(E[:-1],E[1:])])
    return np.array(out)
if __name__=='__main__':
    ref={p:bands(p,'s') for p in pmodel.PITCHES}
    for arg in sys.argv[1:]:
        hp,lp=[float(x) or None for x in arg.split(',')]; filt=dict(hp=hp,lp=lp)
        m_strikes.run(table=pmodel.table(filt=filt),tag='f',filt=filt,ns=24)
        d=np.array([bands(p,'f')-ref[p] for p in pmodel.PITCHES])
        print('hp %s lp %s | key-down, bands 63..16k: mean over pitches'%(hp,lp),np.round(d[:,0].mean(0),1),'| low 5 pitches',np.round(d[:5,0].mean(0),1),'| high 4',np.round(d[-4:,0].mean(0),1))
        print('                 | 100-300 ms                        ',np.round(d[:,1].mean(0),1),flush=True)
