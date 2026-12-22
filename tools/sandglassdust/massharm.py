# Per-partial levels (peak and the valley after it) of the MASS comb: Reaktor reference against a PolyCombBox render.
import json,sys,io,contextlib,numpy as np,massfit
from pccmp import *
def harm(x,f0,n=24):
    f,X=spec(x,1<<16); db=10*np.log10(X+1e-30); out=[]
    for k in range(1,n+1):
        a=(f>f0*(k-.25))&(f<f0*(k+.25)); b=(f>f0*(k+.35))&(f<f0*(k+.65)); out.append((db[a].max(),np.median(db[b]),f[a][db[a].argmax()]))
    return np.array(out)
if __name__=='__main__':
    over=json.loads(sys.argv[1]); cut=float(sys.argv[2]); reff={0.0:'nrt/c15s.wav',0.3:'nrt/c15s_03.wav',0.6:'nrt/c15s_06.wav',1.0:'nrt/c15s_10.wav'}[cut]
    ref,_=read(reff); r=ref[int(4.5*SR):int(12.5*SR),0]
    with contextlib.redirect_stdout(io.StringIO()): w=massfit.run(over,cut,'mh')
    y,_=read(str(w)); m=y[int(4*SR):int(12*SR),0]
    f0=float(sys.argv[3]) if len(sys.argv)>3 else 34.8
    A=harm(r,f0); B=harm(m,f0)
    print('partial   ',' '.join('%4d'%k for k in range(1,25)))
    print('rk peak   ',' '.join('%4.0f'%v for v in A[:,0])); print('rk valley ',' '.join('%4.0f'%v for v in A[:,1]))
    print('pc peak   ',' '.join('%4.0f'%v for v in B[:,0])); print('pc valley ',' '.join('%4.0f'%v for v in B[:,1]))
    print('rk Hz/k   ',' '.join('%4.1f'%(v/(k+1)) for k,v in enumerate(A[:,2]))); print('pc Hz/k   ',' '.join('%4.1f'%(v/(k+1)) for k,v in enumerate(B[:,2])))
