# One-lane design: 48 strikes of one pitch, 6 s apart, as r_strikes.py does for Prism -> nrt/<tag><p>.wav, then the same analysis
from onelane import *
from r_strikes import NS,PER,L0,D
import fitpart,json
def run(p,tag='o',ns=NS,dur=D,vel=1.0,seed=7,**kw):
    g=G(seed=seed); o=OneLane(g,stage='dry',**kw)
    o.events([((L0+k*PER)/SR,dur,p,vel) for k in range(ns)])
    y=g.render(W+'/nrt/%s%d.wav'%(tag,p),(L0+ns*PER)/SR,nch=2); return y
if __name__=='__main__':
    tag=sys.argv[1]
    for p in [int(a) for a in sys.argv[2:]]:
        run(p,tag); rows=fitpart.analyse(p,tag,verbose=False,nmax=20); json.dump(rows,open(W+'/tab/%s%d.json'%(tag,p),'w'),indent=1)
        print(p,'done',len(rows),flush=True)
