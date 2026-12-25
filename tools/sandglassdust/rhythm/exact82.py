# the linear model (CompensatedSVF BP + Filter4Pole LP) driven by Reaktor's exact cutoff sequence (LCG seed 0, 12 draws in, steps every 1/8 from the
# note-on at 2.0 s) on the same noise, against Reaktor LiveBuffer(82) at 3 input levels: residual, gain per step, and the static curve between them
import app,numpy as np,os,sys
from rlib import HERE,SR
LAT=0.003
RESMAP=tuple(float(v) for v in sys.argv[1].split(',')) if len(sys.argv)>1 else None
def lcg(n,seed=0):
    s=seed&0xffffffff; out=[]
    for i in range(n): s=(s*1103515245+12345)&0xffffffff; out.append((s if s<0x80000000 else s-0x100000000)*4.65670003e-10)
    return np.array(out)
u=(lcg(200)[12:]+1)/2; P=92.43-73.25*u
N=int(34*SR); cut=np.full(N,P[0],np.float32)
for k in range(len(P)):
    a=int((2.0+k*0.375+LAT)*SR)
    if a<N: cut[a:]=P[k]
x=np.load('wn34.npy')
def model(gain,name):
    a=app.App(); sc=a.sc
    app.wavwrite(HERE+'/nrt/x_%s.wav'%name,np.stack([x*gain]*2,1)); sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/x_%s.wav'%name,0,0)
    app.wavwrite(HERE+'/nrt/c_%s.wav'%name,np.stack([cut]*2,1)); sc.add(0.0,'/b_allocRead',1,HERE+'/nrt/c_%s.wav'%name,0,0)
    sb=a.newbus(); cb=a.newbus(); sv=a.newbus()
    sc.add(0.0,'/s_new','play2',1999,0,0,'out',sb,'buf',0); sc.add(0.0,'/s_new','play2',1998,0,0,'out',cb,'buf',1)
    n=a.node('CompensatedSVF2',{'in':sb,'out':sv},{'cutp':[70,70],'res':[0.75,0.75],'type':[1,1]}); a.cable(n,'cutp',cb,2)
    if RESMAP:
        rb=a.newbus(); a.node('Mapper2',{'in':cb,'out':rb},{'mininput':[RESMAP[0]]*2,'maxinput':[RESMAP[1]]*2,'minoutput':[RESMAP[2]]*2,'maxoutput':[RESMAP[3]]*2,'iquantize':[0,0]}); a.cable(n,'res',rb,2)
    a.node('Filter4Pole2',{'in':sv,'out':0},{'cutp':[118,118],'q':[2,2],'type':[0,0],'mix':[1,1],'fm_in':[0,0]})
    o=HERE+'/nrt/m_%s.wav'%name; sc.render(o,34.0,nch=2); y,_=__import__('wavio').read(o)
    for f in (o,HERE+'/nrt/x_%s.wav'%name,HERE+'/nrt/c_%s.wav'%name): os.remove(f)
    return y[:,0]*10**(5.91/20)
MM={}
for nm,g in (('p82',1),('p82x4',4),('p82x10',10)):
    m=model(g,nm); r=np.load('lb_%s.npy'%nm)[:,0]; n=min(len(m),len(r)); m=m[:n]; r=r[:n]
    # NRT block offset: find lag
    a0,a1=int(4*SR),int(30*SR); best=None
    for L in range(-80,81):
        e=np.mean((np.roll(m,L)[a0:a1]-r[a0:a1])**2)
        if best is None or e<best[0]: best=(e,L)
    L=best[1]; mm=np.roll(m,L); MM[nm]=(mm,r)
    res=10*np.log10(np.mean((mm[a0:a1]-r[a0:a1])**2)/np.mean(r[a0:a1]**2))
    gs=[20*np.log10(np.sqrt(np.mean(r[int((2+k*.375+.02)*SR):int((2+(k+1)*.375)*SR)]**2))/np.sqrt(np.mean(mm[int((2+k*.375+.02)*SR):int((2+(k+1)*.375)*SR)]**2))) for k in range(4,78)]
    # static curve: bins of |model| -> median |reaktor| (same sign samples)
    am=np.abs(mm[a0:a1]); ar=np.abs(r[a0:a1]); edges=np.array([0.02,0.05,0.1,0.2,0.3,0.45,0.6,0.8,1.0,1.3,1.7,2.2,3.0])
    cur=['%.2f->%.3f'%(np.sqrt(lo*hi),np.median(ar[(am>=lo)&(am<hi)])) for lo,hi in zip(edges[:-1],edges[1:]) if ((am>=lo)&(am<hi)).sum()>50]
    print('%-7s lag %d  residual %.1f dB  Reaktor/model gain per step p10/50/90 %s dB'%(nm,L,res,np.round(np.percentile(gs,[10,50,90]),2)))
    print('        |model| -> median |Reaktor|:',' '.join(cur))

np.save('exact_mm.npy',np.stack([MM[k][0] for k in ('p82','p82x4','p82x10')]+[MM[k][1] for k in ('p82','p82x4','p82x10')]))
