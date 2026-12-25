# CompressorPro fitted to ReaComp with Filter Ramps (preset of note 82) engaged: input = Reaktor LiveBuffer output (VSTPlugin, filter latched on),
# target = REAPER's ReaComp on that same file (rp_f82_comp, muted outside the rhythm passages: only those are scored)
import app,numpy as np,json,os
from cmpsig import *
from metrics import mask
x=np.load('vb82.npy')[:,4]; t=np.load('rp_f82_comp.npy')[:,0]
a0,a1=int(12*SR),int(84*SR)
np.save('fit_in82.npy',x[a0:a1]); tg=t[a0:a1]; m=mask(len(t))[a0:a1]
P=dict(Threshold=-24.35,Ratio=8.2,Knee=9.21,Attack=3.99,Release=83.0,Range=60.0,Makeup=8.4,Automakeup=0,Link=1.0,Rms=1.0,Schpf=112.75,Keysource=0,Lookahead=0,Mix=1.0,Rmswindow=31.7,Sclpf=520.0)
cache={}
def ev(p):
    k=tuple(sorted(p.items()))
    if k in cache: return cache[k]
    y=app.run(dict(src='fit_in82.npy',gate=False,comp=p,dur=(a1-a0)/SR),'fit82')['comp'][:,0]
    y=np.r_[np.zeros(34),y][:len(tg)]; n=min(len(y),len(tg)); e=resid(y[:n][m[:n]],tg[:n][m[:n]]); cache[k]=e; return e
best=ev(P); print('start (the refit without the filter)',round(best,2))
steps={'Threshold':1.0,'Makeup':0.5,'Attack':1.0,'Release':15.0,'Knee':1.5,'Rmswindow':5.0,'Schpf':10.0,'Sclpf':60.0,'Ratio':1.0}
lim={'Threshold':(-40,0),'Makeup':(-12,24),'Attack':(0.1,200),'Release':(5,2000),'Knee':(0,24),'Rmswindow':(0,200),'Schpf':(20,1000),'Sclpf':(20,20000),'Ratio':(1,100)}
for rnd in range(4):
    for k in steps:
        for d in (+1,-1):
            while True:
                q=dict(P); q[k]=float(np.clip(P[k]+d*steps[k],*lim[k])); e=ev(q)
                if e<best-0.005: best=e; P=q; print(rnd,k,round(P[k],3),round(best,3),flush=True)
                else: break
    for k in steps: steps[k]/=2
json.dump(P,open('compfit82.json','w'),indent=1); print('final',round(best,3),P)
