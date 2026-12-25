# The one-lane design on the track's two kinds of run (96 of each, 6 s apart, dry), the same measure as r_steal2.py does on Prism:
# level of partials 1..8 of each note 150 ms (130 ms above the 4th) after its note-on, against the single-strike targets.
from onelane import *
from het import demod
from r_runs import RUNA,RUNB,L0,STEP
import pmodel,json
D=0.09375; NR=96; PER=4134*64
def test(kind,tag='o1',fps=None,**kw):
    notes=RUNA if kind=='A' else RUNB
    out=W+'/nrt/steal_%s_%s.wav'%(tag,kind)
    g=G(seed=11); o=OneLane(g,stage='dry',**kw)
    o.events([((L0+k*PER)/SR+i*STEP,D,p,1.0) for k in range(NR) for i,p in enumerate(notes)],fps=fps)
    x=g.render(out,(L0+NR*PER)/SR,nch=2)[L0:,0]; tb=pmodel.targets(); res={}
    for i,p in enumerate(notes):
        row=[]
        for h in range(1,9):
            f,d,pw=tb[p][h-1]; v=[]; at=0.13 if h>4 else 0.15; bw=12.0 if h<3 else 20.0
            for k in range(NR):
                s=x[k*PER:k*PER+int(1.5*SR)]; e=np.abs(demod(np.concatenate([np.zeros(8820),s]),f,bw))[8820:]; v.append(e[int((i*STEP+at)*SR)]**2)
            row.append(float(10*np.log10(np.mean(v))-(pw-d*(at-D))))
        res[p]=row
    json.dump(res,open(W+'/tab/steal_%s_%s.json'%(tag,kind),'w'))
    os.remove(out)
    return res
if __name__=='__main__':
    tag=sys.argv[1]; fps=float(sys.argv[2]) if len(sys.argv)>2 and sys.argv[2]!='-' else None
    for kind in ('A','B'):
        r=test(kind,tag,fps); pr=json.load(open(W+'/tab/steal2_%s.json'%kind))
        notes=RUNA if kind=='A' else RUNB
        for i,p in enumerate(notes):
            print('%s note %d (%d): one-lane %s | Prism %s'%(kind,i+1,p,' '.join('%+.1f'%x for x in r[str(p)] if True) if False else ' '.join('%+.1f'%x for x in r[p][:4]),' '.join('%+.1f'%x for x in pr[str(p)][:4])),flush=True)
