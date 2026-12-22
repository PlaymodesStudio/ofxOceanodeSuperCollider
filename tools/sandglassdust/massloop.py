# Loop gain of the MASS comb per partial, from mean level over a period against the valley level:
# mean/valley = (1+g)/(1-g) for y = x + g y[n-T]. Reaktor reference against PolyCombBox renders.
import json,sys,io,contextlib,numpy as np,massfit
from pccmp import *
def loop(x,f0,n=40):
    f,X=spec(x,1<<16); g=[];lev=[]
    for k in range(2,n+1):
        a=(f>f0*(k-.5))&(f<f0*(k+.5)); b=(f>f0*(k+.4))&(f<f0*(k+.6)); r=X[a].mean()/np.median(X[b]); g.append((r-1)/(r+1)); lev.append(10*np.log10(X[a].mean()))
    return np.array(g),np.array(lev)
def show(tag,x,f0):
    g,l=loop(x,f0); ks=[2,3,4,6,8,12,16,24,32,40]
    print('%-34s g  '%tag,' '.join('%5.3f'%g[k-2] for k in ks)); print('%-34s dB '%'',' '.join('%5.1f'%l[k-2] for k in ks))
if __name__=='__main__':
    cut=float(sys.argv[1]); reff={0.0:'nrt/c15s.wav',0.3:'nrt/c15s_03.wav',0.6:'nrt/c15s_06.wav',1.0:'nrt/c15s_10.wav'}[cut]
    ref,_=read(reff); print('partial'+' '*31,' '.join('%5d'%k for k in [2,3,4,6,8,12,16,24,32,40]))
    show('reaktor ch1',ref[int(4.5*SR):int(12.5*SR),0],34.8); show('reaktor ch3',ref[int(4.5*SR):int(12.5*SR),2],34.8)
    for o in sys.argv[2:]:
        over=json.loads(o)
        with contextlib.redirect_stdout(io.StringIO()): w=massfit.run(over,cut,'ml')
        y,_=read(str(w)); show(o.replace('"','')[:34],y[int(4*SR):int(12*SR),0],34.62)
