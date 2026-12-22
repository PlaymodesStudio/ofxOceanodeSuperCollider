# PolyComb over the song: Reaktor reference (pcsong_ref.py) against the PolyCombBox render (pcsong.py), section by section:
# level, band levels (difference ours - Reaktor), brightness, strongest pitches; then the movement statistics of both.
import sys,numpy as np,pcmove
from wavio import read
E_=[60,120,240,480,960,1920,3840,7680,16000]
def sec(x,sr,a,b):
    s=x[int(a*sr):int(b*sr)]; N=1<<15; X=np.zeros(N//2+1)
    for ch in range(s.shape[1]):
        for i in range(0,len(s)-N,N//2): X+=np.abs(np.fft.rfft(s[i:i+N,ch]*np.hanning(N)))**2
    f=np.fft.rfftfreq(N,1/sr); bands=np.array([10*np.log10(X[(f>=p)&(f<q)].sum()+1e-30) for p,q in zip(E_[:-1],E_[1:])])
    cen=69+12*np.log2((X*f).sum()/(X.sum()+1e-30)/440+1e-9); db=10*np.log10(X+1e-30)
    idx=[i for i in range(4,len(db)-4) if 40<f[i]<3000 and db[i]==db[i-4:i+5].max()]; idx=sorted(idx,key=lambda i:-db[i])[:6]
    return 10*np.log10((s**2).mean()*s.shape[1]+1e-30),bands,cen,sorted(round(69+12*np.log2(f[i]/440)) for i in idx)
def compare(refp,ourp,step=8.0,quiet=False):
    r,sr=read(refp); o,_=read(ourp); r=r[int(0.5*sr):]     # the reference has the rig's 0.5 s lead
    n=min(len(r),len(o)); D=[];L=[];C=[]
    for a in np.arange(0,n/sr-step,step):
        lr,br,cr,pr=sec(r,sr,a,a+step); lo,bo,co,po=sec(o,sr,a,a+step); D.append(bo-br); L.append(lo-lr); C.append(co-cr)
        if not quiet: print('%3.0f s | level rk %5.1f ours %+5.1f | bands %s | centroid rk %4.1f ours %+4.1f | rk %s | ours %s'%(96+a,lr,lo-lr,' '.join('%+3.0f'%v for v in bo-br),cr,co-cr,pr,po))
    D=np.array(D); L=np.array(L); C=np.array(C)
    print('summary: level diff mean %+.1f sd %.1f | band diff mean %s | band diff sd %s | centroid diff mean %+.1f sd %.1f'%(L.mean(),L.std(),' '.join('%+3.0f'%v for v in D.mean(0)),' '.join('%3.0f'%v for v in D.std(0)),C.mean(),C.std()))
    import io,contextlib
    for name,p,off in (('reaktor',refp,0.5),('ours',ourp,0.0)):
        m=pcmove.report(p,off+2,off+n/sr-2,quiet=True); print('  movement %-8s'%name,' | '.join('%s %s'%(k.split(' (')[0],np.round(v,1) if not isinstance(v,list) else v) for k,v in m.items()))
    return L,D,C
if __name__=='__main__': compare(sys.argv[1],sys.argv[2],quiet=len(sys.argv)>3)
