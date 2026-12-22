import sys,numpy as np,pickle,os
from nrtlib import *
from wavio import read
import model
M,TS=model.build()
LEAD=0.5; SR=44100
REFN={t['idx']:None for t in TS}
import glob
for f in glob.glob(HERE+'/ref2/sgd_*.wav'):
    REFN[int(os.path.basename(f).split('_')[1])]=f
def transport(sc,node,d,t):
    sc.ucmd(t,node,d,'/tempo',80.0)
    sc.ucmd(t,node,d,'/transport_set',80.0-LEAD/0.75)
    sc.ucmd(t,node,d,'/transport_play',1)
def inst(sc,tr,d='sgdI4',node=1000,t0=60.0,t1=216.0,out=0,tp=True,fxi=None):
    fx=[f for f in tr['fx'] if f['kind']=='VST' and 'VST3i' in f['name'] and not f['bypass']][0] if fxi is None else tr['fx'][fxi]
    sc.vst(node,d,fx['key'],fx['preset'],outbus=out,t=0.0)
    if tp: transport(sc,node,d,0.0)
    for a,b,p,v in tr['notes']:
        if b<=t0 or a>=t1: continue
        a=max(a,t0)
        sc.note(node,d,a-t0+LEAD,b-a,p,v)
    return fx
def load(path): 
    x,_=read(path); return x[int(LEAD*SR):]
def ref(idx,t0=60.0,t1=216.0):
    x,_=read(REFN[idx]); return x[int((t0-60)*SR):int((t1-60)*SR)]
def cmp(a,b,name=''):
    n=min(len(a),len(b)); a=a[:n]; b=b[:n]
    # lag search on mono
    am=a.sum(1); bm=b.sum(1); best=(1e9,0)
    seg=slice(0,min(n,SR*30))
    for lag in range(-64,65):
        x=np.roll(am,lag)[seg][2000:-2000]; y=bm[seg][2000:-2000]
        e=((x-y)**2).mean()
        if e<best[0]: best=(e,lag)
    lag=best[1]; a2=np.roll(a,lag,axis=0)
    g=[(a2[:,c]*b[:,c]).sum()/((a2[:,c]**2).sum()+1e-20) for c in range(b.shape[1])]
    res=10*np.log10(((a2-b)**2).mean()/((b**2).mean()+1e-20)+1e-30)
    print('%-12s lag %d  bestgain %s  resid %.1f dB  rms mine %s ref %s'%(name,lag,np.round(g,4),res,np.round(20*np.log10(np.sqrt((a**2).mean(0))+1e-12),1),np.round(20*np.log10(np.sqrt((b**2).mean(0))+1e-12),1)))
    return lag,res
def pins_LR(x): return np.stack([x[:,0],x[:,0],x[:,1],x[:,1]],1)
ENVS=np.load(HERE+'/envs.npy',allow_pickle=True).item()
def envval(key,t): 
    v=ENVS[key]; i=np.clip(((np.asarray(t)-59.0)/0.005).astype(int),0,len(v)-1); return v[i]
def automate(sc,node,d,trk,envname,param,t0,t1,step=0.01):
    last=None
    for t in np.arange(t0,t1,step):
        v=float(envval((str(trk),envname),t))
        if last is None or abs(v-last)>1e-6:
            sc.ucmd(max(t-t0+LEAD,0.0) if t>t0 else 0.02,node,d,'/set',param,v); last=v
def playdry(sc,idx,t0,bus=8,node=900,buf=0):
    f=glob.glob(HERE+'/dry/sgd_%02d_*.wav'%idx)[0]
    sc.add(0.0,'/b_allocRead',buf,f,int((t0-60)*SR),0)
    sc.add(LEAD,'/s_new','sgdPlay4',node,0,0,'out',bus,'buf',buf)
def fxnode(sc,tr,slot,d,node,inbus,outbus,tp=True):
    fx=[f for f in tr['fx'] if f['slot']==slot][0]
    sc.vst(node,d,fx['key'],fx['preset'],inbus=inbus,outbus=outbus,t=0.0)
    if tp: transport(sc,node,d,0.0)
    return fx
def stats(y,r,name,win=1.0):
    n=min(len(y),len(r)); y=y[:n]; r=r[:n]; w=int(win*SR); k=n//w
    ey=np.sqrt((y[:k*w].reshape(k,w,-1)**2).mean(1)); er=np.sqrt((r[:k*w].reshape(k,w,-1)**2).mean(1))
    db=lambda e:20*np.log10(e+1e-6)
    d=db(ey)-db(er); act=(er.max(1)>1e-3)
    print('%-10s overall rms mine %s ref %s | per-%gs level diff (active secs): mean %s  sd %s'%(name,np.round(db(np.sqrt((y**2).mean(0))),1),np.round(db(np.sqrt((r**2).mean(0))),1),win,np.round(d[act].mean(0),1),np.round(d[act].std(0),1)))
    # spectrum bands
    def spec(x):
        X=np.abs(np.fft.rfft(x.sum(1)[:1<<int(np.log2(len(x)))]))**2; f=np.fft.rfftfreq(1<<int(np.log2(len(x))),1/SR)
        edges=[20,60,120,250,500,1000,2000,4000,8000,16000]
        return np.array([10*np.log10(X[(f>=a)&(f<b)].sum()+1e-12) for a,b in zip(edges[:-1],edges[1:])])
    print('           band diff dB (20-60,..,8k-16k):',np.round(spec(y)-spec(r),1))
