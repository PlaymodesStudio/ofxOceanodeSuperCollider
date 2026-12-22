import numpy as np,sys
from wavio import read
SR=44100
def spec(seg,N=1<<17):
    X=np.zeros(N//2+1)
    for i in range(0,len(seg)-N,N//2): X+=np.abs(np.fft.rfft(seg[i:i+N]*np.hanning(N)))**2
    return np.fft.rfftfreq(N,1/SR),X/max(1,(len(seg)-N)//(N//2))
def peaks(f,X,n=14):
    db=10*np.log10(X+1e-30); pk=[i for i in range(2,len(db)-2) if db[i]>db[i-1] and db[i]>db[i+1] and f[i]>20]
    pk=sorted(pk,key=lambda i:-db[i]); out=[]
    for i in pk:
        if all(abs(np.log2(f[i]/f[j]))>0.03 for j in out): out.append(i)
        if len(out)>=n: break
    return sorted((round(float(f[i]),1),round(float(db[i]-db[out[0]]),0)) for i in out)
def bands(f,X):
    e=[20,45,90,180,360,720,1500,3000,6000,12000,20000]; return [round(float(10*np.log10(X[(f>=a)&(f<b)].sum()+1e-30)),1) for a,b in zip(e[:-1],e[1:])]
def report(name,x):
    f,X=spec(x); print('%-10s rms %.1f dB | peaks Hz/dB %s'%(name,20*np.log10(np.sqrt((x**2).mean())+1e-12),peaks(f,X))); return np.array(bands(f,X))
if __name__=='__main__':
    ref,_=read(sys.argv[1]); a,b=float(sys.argv[2]),float(sys.argv[3]); r=ref[int((0.5+a)*SR):int((0.5+b)*SR),0]
    y,sr=read(sys.argv[4]); assert sr==SR,sr; t0,t1=float(sys.argv[5]),float(sys.argv[6]); m=y[int(t0*SR):int(t1*SR),0]
    br=report('reaktor',r); bm=report('polycomb',m); print('band levels reaktor',br); print('band levels polycomb',bm); print('difference        ',np.round(bm-br,1))
