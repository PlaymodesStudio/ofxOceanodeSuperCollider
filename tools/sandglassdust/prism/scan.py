# Sensitivity scan: one control of the state moved at a time, note 61, 3 s -> scan/<id>.npy features
from plib import *
import state,sys
r=state.records(open(state.BASE,'rb').read())
ids=[k for k,v in r.items() if not (v[0]==1 and v[1]>150)]
def feat(x):
    seg=[(0,0.1),(0.1,0.5),(0.5,1.5),(1.5,3.0)]
    lv=[float(db(rms(x[int(a*SR):int(b*SR)].sum(1)/2))) for a,b in seg]
    cr=float(np.corrcoef(x[int(.2*SR):int(2*SR),0],x[int(.2*SR):int(2*SR),1])[0,1])
    N=1<<15; X=np.abs(np.fft.rfft(x[:N].sum(1)*np.hanning(N))); f=np.fft.rfftfreq(N,1/SR)
    cen=float((f*X**2).sum()/(X**2).sum()); i=np.argmax(X[:2000]); 
    a,b,c=np.log(X[i-1:i+2]); pk=float(f[i]+0.5*(a-c)/(a-2*b+c)*(f[1]-f[0]))
    return lv+[cr,cen,pk]
out={}
x=prism([(0.0,0.09375,61,127)],W+'/scan/base.wav',3.0); base=feat(x); print('base',np.round(base,2),flush=True)
part=int(sys.argv[1]); nparts=int(sys.argv[2])
for k,i in enumerate(ids):
    if k%nparts!=part: continue
    tc,v,_=r[i]
    for tag,nv in ((('a',0.0 if v>=0.25 else v+0.5),('b',1.0 if v<0.75 else v-0.5)) if tc==2 else (('a',0 if v else 1),)):
        p=state.write(W+'/scan/p%d_%d.vstpreset'%(part,i),{i:nv})
        try:
            x=prism([(0.0,0.09375,61,127)],W+'/scan/w%d.wav'%part,3.0,preset=p); f=feat(x)
        except Exception as e: print(i,'failed',e); continue
        os.remove(p)
        out[(i,tag)]=(tc,v,nv,f); print(i,tag,tc,round(v,4),'->',nv,np.round(np.array(f)-np.array(base),2),flush=True)
        np.save(W+'/scan/x%d_%s.npy'%(i,tag),x[:int(3*SR)].astype(np.float32))
import pickle; pickle.dump((base,out),open(W+'/scan/out%d.pkl'%part,'wb'))
