# loop gain over time: impulses every 1.125 D; echo n of impulse m sits in slot (m mod 8) of each delay period
import sys,numpy as np,wf
from ob import *
D=24806.25; P=int(round(D*1.125))   # 27907 samples
def make(path,dur=64,amp=0.25):
    n=SR*dur; x=np.zeros((n,2)); k=np.arange(0,n,P); x[k,:]=amp
    x+=np.random.default_rng(5).standard_normal(x.shape)*1e-9; wf.write(path,x); return k
def table(y,k,amp=0.5,nmax=14,band=(50,110),off=-30):
    """E[m][n] = complex low-band response of echo n of impulse m (mean over the band of the spectrum, phase-referenced), per channel sum"""
    W=int(0.060*SR); NF=1<<15; F=np.fft.rfftfreq(NF,1/SR); b=(F>=band[0])&(F<=band[1]); out={}
    for m,km in enumerate(k):
        for n in range(1,nmax+1):
            a=int(round(km+off+n*D))-int(0.004*SR)
            if a+W>=len(y): break
            seg=y[a:a+W]; w=np.ones(W); w[-256:]=np.cos(np.linspace(0,np.pi/2,256))**2
            S=np.fft.rfft(seg*w[:,None],NF,axis=0)
            out[(m,n)]=((a+0.004*SR)/SR,np.abs(S[b]).mean(0)/amp)
    return out
if __name__=='__main__':
    k=make('p_loop.wav'); run('p_loop.wav','o_loop.wav'); y=load('o_loop.wav'); T=table(y,k)
    rows=[]
    for (m,n),(t,g) in sorted(T.items(),key=lambda kv:kv[1][0]):
        if (m,n-1) in T and n<=8:
            g0=T[(m,n-1)][1]; rows.append((t,n,20*np.log10(g.sum()/g0.sum()),20*np.log10(g.sum())))
        elif n==1: rows.append((t,1,np.nan,20*np.log10(g.sum())))
    np.save('loop_rows.npy',np.array(rows))
    for r in rows:
        if r[1]<=6: print('t %7.3f  echo %d  L+R level %7.2f dB   gain from previous echo %6.2f dB'%(r[0],r[1],r[3],r[2]))
