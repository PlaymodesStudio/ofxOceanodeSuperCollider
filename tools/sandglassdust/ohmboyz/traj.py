# cutoff / Q / pan / gain trajectories of the single echo (feedback 0) -> closed forms
import sys,numpy as np
from fit import *
def traj(path,amp=0.5,step=4,t0=2.0):
    ts,H=analyse(path,amp=amp); out=[]
    for i in range(0,len(ts),step):
        if ts[i]<t0: continue
        lo=(F>40)&(F<90)
        gL=np.abs(H[i,0,lo]).mean(); gR=np.abs(H[i,1,lo]).mean()
        Hm=H[i,0]+H[i,1]; a=np.abs(Hm)/np.abs(Hm[lo]).mean(); fc,Q,e=fitmag(a)
        out.append((ts[i],fc,Q,gL,gR))
    return np.array(out)
if __name__=='__main__':
    path=sys.argv[1]; beat0=float(sys.argv[2]) if len(sys.argv)>2 else 80.0
    r=traj(path); np.save(path+'.traj.npy',r)
    t,fc,Q,gL,gR=r.T; beat=beat0+t/0.75
    # pan: linear law gL=g(1-p)/2, gR=g(1+p)/2
    g=gL+gR; p=(gR-gL)/g
    print('wet gain gL+gR: mean %.5f  min %.5f max %.5f'%(g.mean(),g.min(),g.max()))
    # p = P sin(2 pi (beat/12 + ph))
    A=np.stack([np.sin(2*np.pi*beat/12),np.cos(2*np.pi*beat/12),np.ones_like(beat)],1); c=np.linalg.lstsq(A,p,rcond=None)[0]
    print('pan: P %.5f  phase offset %.5f cycles  dc %.5f  rms err %.5f'%(np.hypot(c[0],c[1]),np.arctan2(c[1],c[0])/(2*np.pi),c[2],np.sqrt(np.mean((A@c-p)**2))))
    # cutoff in MIDI pitch: triangle of period B beats
    pitch=69+12*np.log2(fc/440)
    best=(1e9,)
    for B in (32.02856688318077,):
        for ph in np.linspace(-0.02,0.02,401):
            x=(beat/B+ph)%1.0; tri=1-np.abs(2*x-1)          # 0 at phase 0, 1 at phase .5
            A=np.stack([tri,np.ones_like(tri)],1); c=np.linalg.lstsq(A,pitch,rcond=None)[0]; e=np.sqrt(np.mean((A@c-pitch)**2))
            if e<best[0]: best=(e,B,ph,c)
    e,B,ph,c=best
    print('cutoff: period %.4f beats phase offset %.5f; pitch = %.3f + %.3f * tri  (%.1f Hz .. %.1f Hz)  rms err %.3f semitones'%(B,ph,c[1],c[0],440*2**((c[1]-69)/12),440*2**((c[1]+c[0]-69)/12),e))
    x=(beat/B+ph)%1.0; tri=1-np.abs(2*x-1); res=pitch-(c[1]+c[0]*tri)
    print('   residual by tri value:',' '.join('%.2f:%+.2f'%(a,res[(tri>=a)&(tri<a+0.1)].mean()) for a in np.arange(0,1,0.1)))
    print('Q: mean %.4f sd %.4f; by tri:'%(Q.mean(),Q.std()),' '.join('%.3f'%Q[(tri>=a)&(tri<a+0.1)].mean() for a in np.arange(0,1,0.1)))
