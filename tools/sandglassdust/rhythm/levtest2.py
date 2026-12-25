# filter stage on the same gated drum input as Reaktor LiveBuffer(82): level and bands (model gains folded back for the comparison)
import app,numpy as np
from metrics import *
lb=np.load('src_vlb82.npy')[:6879600]; m=mask(len(lb))
bl=bands(lb,m); rl=20*np.log10(np.sqrt((lb[m]**2).mean()))
K=1.3*1.975; A=0.6366
for label,p,g in (('linear (+5.91 dB)',{},10**(5.91/20)),('SoftSaturator a=%.4f (x%.4f)'%(K/(2+K),A),{'sat':K/(2+K)},A)):
    d=[];bd=[]
    for i in range(3):
        y=app.run(dict(src='src_vbh.npy',gate=False,filt=('ramps',p),dur=156.0),'l2_%d'%i)
        f=np.r_[np.zeros(34),y['filt'][:,0]][:len(lb)]*g; d.append(20*np.log10(np.sqrt((f[m]**2).mean()))-rl); bd.append(bands(f,m)-bl)
        if i==0: c=np.r_[np.zeros(34),y['cutp'][:,0]][:len(lb)]
    print('%-34s rms vs Reaktor %s dB | band diff %s'%(label,np.round(d,1),np.round(np.mean(bd,0),1)))
st=c[int(12.1*SR)::int(0.375*SR)][:12]; print('cutoff steps from 72 s (app, LCG):',np.round(st,1))
