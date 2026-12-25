# CompressorPro fitted to (LiveBuffer -> ReaComp) of REAPER: input = Reaktor blackholes output (pre-LiveBuffer),
# target = REAPER's ReaComp output on LiveBuffer's output of the same signal. Coordinate search on the time-domain residual.
import app,numpy as np,json
from cmpsig import *
import os
if not os.path.exists('fit_tg.npy'):
    np.save('fit_in.npy',np.load('chsong.npy')[int(12*SR):int(60*SR),2]); np.save('fit_tg.npy',np.load('rp_rk_comp.npy')[int(12*SR):int(60*SR),0])
t=np.load('fit_tg.npy')
P=dict(Threshold=-24.35,Ratio=6.7,Knee=4.71,Attack=5.3,Release=83.0,Range=60.0,Makeup=8.65,Automakeup=0,Link=1.0,Rms=1.0,Schpf=104.0,Keysource=0,Lookahead=0,Mix=1.0,Rmswindow=25.3,Sclpf=490.0)
cache={}
def ev(p):
    k=tuple(sorted(p.items()))
    if k in cache: return cache[k]
    y=app.run(dict(src='fit_in.npy',gate=False,comp=p,dur=48.0),'fit')['comp'][:,0]
    y=np.r_[np.zeros(34),y][:len(t)]; n=min(len(y),len(t)); e=resid(y[:n],t[:n]); cache[k]=e; return e
best=ev(P); print('start',round(best,2))
steps={'Threshold':1.0,'Makeup':0.5,'Attack':1.5,'Release':20.0,'Knee':1.5,'Rmswindow':6.0,'Schpf':20.0,'Sclpf':80.0,'Ratio':1.0}
lim={'Threshold':(-40,0),'Makeup':(-12,24),'Attack':(0.1,200),'Release':(5,2000),'Knee':(0,24),'Rmswindow':(0,200),'Schpf':(20,1000),'Sclpf':(20,20000),'Ratio':(1,100)}
for rnd in range(5):
    for k in steps:
        for d in (+1,-1):
            while True:
                q=dict(P); q[k]=float(np.clip(P[k]+d*steps[k],*lim[k]))
                e=ev(q)
                if e<best-0.005: best=e; P=q; print(rnd,k,round(P[k],3),round(best,3),flush=True)
                else: break
    for k in steps: steps[k]/=2
json.dump(P,open('compfit.json','w'),indent=1); print('final',round(best,3),P)
