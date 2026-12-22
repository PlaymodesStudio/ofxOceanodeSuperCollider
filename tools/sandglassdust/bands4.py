# Octave-band levels (all channels summed) of renders, for comparing a Reaktor isolation test with the SynthDef's.
#   bands4.py file:lead [file:lead ...]   (the first is the reference; the others print as differences)
import sys,numpy as np
from wavio import read
E_=[20,40,80,160,320,640,1280,2560,5120,10240,20000]
def bands(path,lead,a=5,b=35):
    x,sr=read(path); s=x[int((lead+a)*sr):int((lead+b)*sr)]; N=1<<15; X=np.zeros(N//2+1)
    for ch in range(s.shape[1]):
        for i in range(0,len(s)-N,N//2): X+=np.abs(np.fft.rfft(s[i:i+N,ch]*np.hanning(N)))**2
    f=np.fft.rfftfreq(N,1/sr); return np.array([10*np.log10(X[(f>=p)&(f<q)].sum()+1e-30) for p,q in zip(E_[:-1],E_[1:])])
if __name__=='__main__':
    ref=None
    for a in sys.argv[1:]:
        p,l=a.rsplit(':',1); b=bands(p,float(l))
        if ref is None: ref=b; print('%-28s'%p.split('/')[-1],' '.join('%5.0f'%v for v in b),' (bands from 20 Hz, octaves)')
        else: print('%-28s'%p.split('/')[-1],' '.join('%+5.0f'%v for v in b-ref))
