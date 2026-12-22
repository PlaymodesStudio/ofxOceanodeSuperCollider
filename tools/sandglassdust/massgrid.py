# Grid over PolyCombBox controls for MASS: band levels against the Reaktor references at several Cut values.
import json,sys,itertools,io,contextlib,numpy as np,massfit
from pccmp import *
REFS={0.0:'nrt/c15s.wav',0.3:'nrt/c15s_03.wav',0.6:'nrt/c15s_06.wav',1.0:'nrt/c15s_10.wav'}
def refb(cut):
    ref,_=read(REFS[cut]); r=ref[int(4.5*SR):int(18*SR),0]; f,X=spec(r,1<<15); return np.array(bands(f,X))
def ours(over,cut):
    with contextlib.redirect_stdout(io.StringIO()): w=massfit.run(over,cut,'mg')
    y,_=read(str(w)); m=y[int(4*SR):int(12.5*SR),0]; f,Y=spec(m,1<<15); return np.array(bands(f,Y))
if __name__=='__main__':
    grid=json.loads(sys.argv[1]); cuts=[float(c) for c in sys.argv[2].split(',')]; R={c:refb(c) for c in cuts}
    keys=list(grid)
    for vals in itertools.product(*[grid[k] for k in keys]):
        over=dict(zip(keys,vals)); out=[]
        for c in cuts:
            d=ours(over,c)-R[c]; out.append('cut %.1f %s'%(c,' '.join('%+3.0f'%v for v in d)))
        print(json.dumps(over),'|',' | '.join(out),flush=True)
