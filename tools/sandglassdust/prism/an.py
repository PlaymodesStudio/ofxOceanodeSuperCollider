from plib import *
def ld(n): return read(W+'/nrt/%s.wav'%n)[0][int(LEAD*SR):]
def spec(x,n0=0,N=1<<17,win=True):
    s=x[n0:n0+N]; 
    if len(s)<N: s=np.concatenate([s,np.zeros(N-len(s))])
    w=np.hanning(N) if win else np.ones(N)
    X=np.abs(np.fft.rfft(s*w))/(w.sum()/2); return np.fft.rfftfreq(N,1/SR),X
def peaks(f,X,thr_db=-60,mindist=8):
    d=20*np.log10(X+1e-12); mx=d.max(); out=[]
    for i in range(2,len(X)-2):
        if d[i]>mx+thr_db and d[i]>=d[i-1] and d[i]>d[i+1] and d[i]==d[max(0,i-mindist):i+mindist+1].max():
            a,b,c=d[i-1],d[i],d[i+1]; p=0.5*(a-c)/(a-2*b+c); out.append((f[i]+p*(f[1]-f[0]),b-0.25*(a-c)*p))
    return out
if __name__=='__main__':
    import sys
    name=sys.argv[1]; x=ld(name); f0=440*2**((int(sys.argv[2])-69)/12) if len(sys.argv)>2 else None
    for ch in (0,1):
        f,X=spec(x[:,ch],int(0.05*SR),1<<16)
        pk=peaks(f,X,-55)
        print('ch',ch,len(pk))
        for fr,l in pk: print('  %9.2f Hz  %6.1f dB  ratio %.4f'%(fr,l,fr/f0 if f0 else 0))
