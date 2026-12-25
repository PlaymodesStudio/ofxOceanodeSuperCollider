# proof with Filter Ramps engaged. Same gated input for every chain: the Reaktor blackholes output of the sampled bar (VSTPlugin render vb82).
# reference: Reaktor LiveBuffer (note 82 latched from 72 s) -> REAPER ReaComp -> REAPER MSMAX (rp_f82_comp_msmax, mute envelope on)
import app,numpy as np,json,sys
from metrics import *
FIT=json.load(open('compfit82.json')); C=20*np.log10(0.581)   # the model's level against Reaktor's (-4.72 dB), folded into the compressor
NEW=dict(FIT,Threshold=FIT['Threshold']+C,Makeup=FIT['Makeup']-C)
OLD=dict(Threshold=-24.35,Ratio=6.7,Knee=4.71,Attack=5.3,Release=83.0,Range=60.0,Makeup=8.65,Automakeup=0,Link=1.0,Rms=1.0,Schpf=104.0,Keysource=0,Lookahead=0,Mix=1.0,Rmswindow=25.3,Sclpf=490.0)
MSM=dict(Amount=6.0,Max=1,Release=100.0,Mix=0.5,Limit=1,Limitrelease=100.0)
def prep(x): x=np.r_[np.zeros(34),x][:6879600]; return x
ref=np.load('rp_f82_comp_msmax.npy')[:,0]
lbref=np.load('src_vlb82.npy')
R=summary(ref,name='Reaktor LB(82)+ReaComp+MSMAX'); show(R)
runs={'today':dict(gate=False,filt=('bpf',{'q':0.65}),comp=OLD,msmax=MSM),'new':dict(gate=False,filt=('ramps',{'sat':0.5621}),comp=NEW,msmax=MSM)}
res={}
for nm,c in runs.items():
    for i in range(3 if nm=='today' else 1):
        y=app.run(dict(c,src='src_vbh.npy',dur=156.0),'p82_%s_%d'%(nm,i))
        o=prep(y['msmax'][:,0]); f=prep(y['filt'][:,0]); np.save('o82_%s_%d.npy'%(nm,i),o.astype(np.float32)); np.save('f82s_%s_%d.npy'%(nm,i),f.astype(np.float32))
        if i==0 and 'cutp' in y: np.save('cutp82_%s.npy'%nm,prep(y['cutp'][:,0]).astype(np.float32))
        show(summary(o,name='%s #%d'%(nm,i+1)),R)
# the filter stage alone (output level per band against Reaktor's LiveBuffer output, both from the same gated input; filter on from 72 s)
m=mask(len(ref)); lb=prep(lbref)[:len(ref)]
bl=bands(lb,m); print('filter stage, Reaktor LB(82) band levels (dB):',np.round(bl-bl.max(),1),'rms %.1f'%(20*np.log10(np.sqrt((lb[m]**2).mean()))))
for nm in runs:
    for i in range(3 if nm=='today' else 1):
        f=np.load('f82s_%s_%d.npy'%(nm,i))[:len(ref)]; g=C if nm=='new' else 0.0      # the model runs 4.72 dB above Reaktor's level (folded into the compressor)
        bf=bands(f,m)+g; print('   %-6s #%d bands minus Reaktor: %s  rms %+.1f dB'%(nm,i+1,np.round(bf-bl,1),20*np.log10(np.sqrt((f[m]**2).mean()))+g-20*np.log10(np.sqrt((lb[m]**2).mean()))))
