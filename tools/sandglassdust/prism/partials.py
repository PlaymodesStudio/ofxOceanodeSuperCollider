# Partials of Prism's dry voice from NS strikes of one pitch: frequency, mean power, decay, coherent part
from plib import *
from het import demod
NS=48; PER=4134*64; L0=344*64
def load(p,tag='s'):
    x,_=read(W+'/nrt/%s%d.wav'%(tag,p)); x=x[L0:,0]; return np.array([x[k*PER:(k+1)*PER] for k in range(len(x)//PER)])
def meanspec(S,t0,t1,N):
    w=np.hanning(N); i0=int(t0*SR); n=min(N,int((t1-t0)*SR)); P=0
    for s in S:
        seg=np.zeros(N); seg[:n]=s[i0:i0+n]*np.hanning(n); P=P+np.abs(np.fft.rfft(seg))**2
    return np.fft.rfftfreq(N,1/SR),P/len(S)/(n/4)**2
def find(S,f0,nmax=40,t0=0.005,t1=0.19,thr=-75):
    """peaks of the mean power spectrum of the first 190 ms"""
    N=1<<15; f,P=meanspec(S,t0,t1,N); d=10*np.log10(P+1e-30); out=[]; w=int(0.35*f0/(f[1]-f[0]))
    for i in range(w,len(d)-w):
        if d[i]==d[i-w:i+w+1].max() and d[i]>d.max()+thr and f[i]>0.6*f0:
            a,b,c=d[i-1],d[i],d[i+1]; q=0.5*(a-c)/(a-2*b+c); out.append((f[i]+q*(f[1]-f[0]),b))
    return out[:nmax]
def track(S,fr,bw=None):
    bw=bw or min(60.0,max(25.0,fr*0.12))
    pre=int(0.06*SR); Z=np.array([demod(np.concatenate([np.zeros(pre),s[:int(4.5*SR)]]),fr,bw)[pre:]*np.exp(2j*np.pi*fr*pre/SR)*0+demod(np.concatenate([np.zeros(pre),s[:int(4.5*SR)]]),fr,bw)[pre:] for s in S])
    return Z
if __name__=='__main__':
    import sys
    p=int(sys.argv[1]); f0=440*2**((p-69)/12); S=load(p)
    pk=find(S,f0)
    print('pitch',p,'f0 %.3f'%f0,'peaks:',len(pk))
    for fr,l in pk: print('  %9.2f Hz ratio %7.4f  %6.1f dB'%(fr,fr/f0,l))
