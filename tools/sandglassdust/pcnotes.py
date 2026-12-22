# Which pitches Reaktor PolyComb plays for a note: all spectral peaks (to the cent) of a static render, strongest first sieved
# into harmonic series (a comb or a saw gives fundamental + harmonics), so the fundamentals stand out.
import sys,numpy as np
from wavio import read
def peaks(path,t0=4,t1=38,fmax=2500,floor=-38):
    x,sr=read(path); s=x[int(t0*sr):int(t1*sr)]; N=1<<16; X=np.zeros(N//2+1)
    for ch in range(s.shape[1]):
        for i in range(0,len(s)-N,N//2): X+=np.abs(np.fft.rfft(s[i:i+N,ch]*np.hanning(N)))**2
    f=np.fft.rfftfreq(N,1/sr); db=10*np.log10(X+1e-30); idx=[i for i in range(4,len(db)-4) if 35<f[i]<fmax and db[i]==db[i-4:i+5].max()]
    top=max(db[i] for i in idx); return [(69+12*np.log2(f[i]/440),db[i]-top) for i in idx if db[i]>top+floor]
def sieve(pk):
    """fundamentals: a peak with at least 3 of its harmonics 2..6 present (within 0.15 st)"""
    ms=np.array([m for m,d in pk]); out=[]
    for m,d in pk:
        h=[any(abs(ms-(m+12*np.log2(k)))<0.15) for k in (2,3,4,5,6)]
        sub=[any(abs(ms-(m-12*np.log2(k)))<0.15) for k in (2,3)]     # is it itself a harmonic of a lower peak?
        out.append((round(m,1),int(d),sum(h),sum(sub)))
    return out
if __name__=='__main__':
    for p in sys.argv[1:]:
        pk=peaks(p); sv=sieve(pk)
        print(p.split('/')[-1],'| likely fundamentals (pitch, dB, harmonics found of 5):',' '.join('%.1f(%d,%d)'%(m,d,h) for m,d,h,s in sv if h>=3 and s==0))
        print('    all peaks:',' '.join('%.0f'%m for m,d,h,s in sv if d>-25))
