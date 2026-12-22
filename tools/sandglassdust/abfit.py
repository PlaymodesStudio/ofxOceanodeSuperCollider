import numpy as np, json, sys
from abrender import *
ref,_=read(HERE+'/ref2/sgd_08_MONARK.wav')
def note(t0,d=1.5): return ref[int((t0-60)*SR):int((t0-60+d)*SR),0]
WIN=[(0.02,0.18),(0.2,0.4),(0.4,0.7),(0.7,1.1),(1.1,1.5)]; BANDS=[(25,50),(55,125),(125,260),(260,600),(600,2500)]
def feat(x):
    F=np.zeros((len(WIN),len(BANDS)))
    for i,(a,b) in enumerate(WIN):
        s=x[int(a*SR):int(b*SR)]; N=1<<15; X=np.abs(np.fft.rfft(s*np.hanning(len(s)),N))**2/len(s); f=np.fft.rfftfreq(N,1/SR)
        for j,(lo,hi) in enumerate(BANDS): F[i,j]=10*np.log10(X[(f>=lo)&(f<hi)].sum()+1e-14)
    return F
R=np.mean([feat(note(t)) for t in (77.4375,125.4375)],0)
FLOOR=R.max()-60
def cost(F):
    A=np.maximum(F,FLOOR+ (F.max()-R.max())); B=np.maximum(R,FLOOR)
    g=np.mean(B[:2,:2]-A[:2,:2])           # free overall gain, set on the loud low part
    W=np.array([[3,2,2,1,.5]]*2+[[2,1.5,1,.5,.3]]*2+[[1,1,.5,.3,.2]])
    return float(np.sqrt(((A+g-B)**2*W).sum()/W.sum())),g
def make(v):
    o1,nz,c,amt,d2,s2,r2,r1,res,drive,w1,w2=v
    return dict(oscs=[dict(oct=0,level=o1,round=1.0,width=w1),dict(oct=-1,level=0.5,round=1.0,width=w2,fine=6)],noise=nz,cutoff=c,keytrack=1.0,res=res,mode=3,drive=drive,
       env1=(0.001,0.5,1.0,r1),env2=(0.001,d2,s2,r2),env2_amount=amt,master=0.8)
LO=np.array([0.05,0.0,15,0,0.05,0.0,0.1,0.3,0.0,0,0.25,0.25]); HI=np.array([0.5,0.15,60,70,0.8,0.8,2.0,2.5,0.5,18,0.5,0.5])
rng=np.random.default_rng(1); best=None; hist=[]
N=int(sys.argv[1]) if len(sys.argv)>1 else 120
for it in range(N):
    if best is None or it<N//3: v=LO+(HI-LO)*rng.random(len(LO))
    else: v=np.clip(best[1]+(HI-LO)*rng.normal(0,0.08,len(LO)),LO,HI)
    x=render(make(v),[(0.0,0.1875,37)],1.55,HERE+'/nrt/abf.wav'); c,g=cost(feat(x))
    if best is None or c<best[0]: best=(c,v,g); print(it,'cost %.2f dB gain %.1f'%(c,g),np.round(v,3),flush=True)
json.dump(dict(cost=best[0],v=list(map(float,best[1])),gain=best[2]),open(HERE+'/abfit.json','w'))
x=render(make(best[1]),[(0.0,0.1875,37)],1.55,HERE+'/nrt/abf.wav')
print('reference features (windows x bands)'); print(np.round(R-R.max(),0)); print('fitted'); F=feat(x); print(np.round(F-F.max(),0))
