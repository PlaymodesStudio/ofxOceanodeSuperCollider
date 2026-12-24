# forward (single echo) path over time: impulse train every 50 ms through the state with feedback 0
import sys,numpy as np,wf
from ob import *
P=2205; D=0.5625; NF=8192
def make(path,dur=64,aL=0.5,aR=0.0,floor=1e-8,seed=1):
    n=SR*dur; x=np.zeros((n,2)); x[::P,0]=aL; x[::P,1]=aR
    x+=np.random.default_rng(seed).standard_normal(x.shape)*floor; wf.write(path,x); return n
def analyse(path,amp=0.5,shift=0,dur=None):
    """returns times (of the echo), H[m, ch, f] of the echo of each impulse"""
    y=load(path); n=len(y); d=int(round(D*SR))+shift; out=[]; ts=[]
    m=0
    while m*P+d+P<n:
        a=m*P+d-int(0.0115*SR)        # 11.5 ms before the nominal arrival
        seg=y[a:a+int(0.0465*SR)]     # ..35 ms after (before the next dry impulse)
        w=np.ones(len(seg)); k=64; w[:k]=np.sin(np.linspace(0,np.pi/2,k))**2; w[-k:]=w[:k][::-1]
        out.append(np.fft.rfft(seg*w[:,None],NF,axis=0).T/amp); ts.append((m*P+d)/SR); m+=1
    return np.array(ts),np.array(out)
F=np.fft.rfftfreq(NF,1/SR)
def feats(H):
    """per echo: total (L^2+R^2) low gain dB, pan (L/R dB), peak freq, peak dB above low gain, -3dB freq"""
    A=np.sqrt((np.abs(H)**2).sum(1)); lo=A[:,(F>40)&(F<90)].mean(1)
    pk=A[:,F<20000].argmax(1); r=[]
    for i in range(len(A)):
        a=A[i]/lo[i]; j=pk[i]
        k=np.where(a[j:]<10**(-3/20))[0]; f3=F[j+k[0]] if len(k) else np.nan
        r.append((20*np.log10(lo[i]),20*np.log10(np.abs(H[i,0,(F>40)&(F<90)]).mean()/np.abs(H[i,1,(F>40)&(F<90)]).mean()),F[j],20*np.log10(a[j]),f3))
    return np.array(r)
if __name__=='__main__':
    ts,H=analyse(sys.argv[1]); r=feats(H); st=int(sys.argv[2]) if len(sys.argv)>2 else 10
    print('  t      lowgain  L/R dB   fpeak   peak dB   f-3dB')
    for i in range(0,len(ts),st): print('%6.2f  %7.2f  %7.2f  %7.1f  %6.2f  %7.1f'%(ts[i],*r[i]))
