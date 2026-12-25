# today's chain and the new one, fed with the app's sampled bar, against REAPER (same bar -> Reaktor blackholes / LiveBuffer -> ReaComp -> MSMAX)
import app,numpy as np,json,sys
from metrics import *
OLD=dict(Threshold=-24.35,Ratio=6.7,Knee=4.71,Attack=5.3,Release=83.0,Range=60.0,Makeup=8.65,Automakeup=0,Link=1.0,Rms=1.0,Schpf=104.0,Keysource=0,Lookahead=0,Mix=1.0,Rmswindow=25.3,Sclpf=490.0)
FIT=json.load(open('compfit.json'))
MSM=dict(Amount=6.0,Max=1,Release=100.0,Mix=0.5,Limit=1,Limitrelease=100.0)
CH={'today':dict(gate=True,filt=('bpf',{'q':0.65}),comp=OLD,msmax=MSM),
    'new':dict(gate=True,gdelay=14.0,comp=FIT,msmax=MSM),
    'new_nodelay':dict(gate=True,comp=FIT,msmax=MSM),
    'today_nofilter':dict(gate=True,comp=OLD,msmax=MSM)}
def runs(name,k=3):
    out=[]
    for i in range(k):
        c=dict(CH[name],src='src_bar.npy',dur=156.0); y=app.run(c,'s_%s_%d'%(name,i))
        out.append(y)
    return out
if __name__=='__main__':
    refs=[np.load('rp_bar_full_%d.npy'%k)[:,0] for k in (1,2,3)]
    R=[summary(r,name='REAPER bar #%d'%(k+1)) for k,r in enumerate(refs)]
    for r in R: show(r,R[0])
    res={}
    for nm in sys.argv[1:] or list(CH):
        ys=runs(nm)
        for i,y in enumerate(ys):
            m=y['msmax'][:,0]; np.save('out_%s_%d.npy'%(nm,i),m.astype(np.float32))
            if i==0 and 'cutp' in y: np.save('cutp_%s.npy'%nm,y['cutp'][:,0].astype(np.float32))
            if i==0 and 'gate' in y: np.save('gate_%s.npy'%nm,y['gate'][:,0].astype(np.float32))
            show(summary(m,name='%s #%d'%(nm,i+1)),R[0])
