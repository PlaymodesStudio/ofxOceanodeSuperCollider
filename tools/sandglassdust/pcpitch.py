# Which pitches a PolyComb stem holds over time: the strongest spectral peaks per window, as MIDI notes (level in dB under the strongest).
import sys,numpy as np
from wavio import read
def peaks(seg,sr,n=10,fmax=3000):
    N=1<<16; X=np.zeros(N//2+1)
    for i in range(0,len(seg)-N+1,N//2): X+=np.abs(np.fft.rfft(seg[i:i+N]*np.hanning(N)))**2
    f=np.fft.rfftfreq(N,1/sr); db=10*np.log10(X+1e-30); idx=[i for i in range(3,len(db)-3) if 30<f[i]<fmax and db[i]==db[i-3:i+4].max()]
    idx=sorted(idx,key=lambda i:-db[i]); out=[]
    for i in idx:
        m=69+12*np.log2(f[i]/440)
        if all(abs(m-o[0])>0.5 for o in out): out.append((m,db[i]))
        if len(out)>=n: break
    top=out[0][1]; return ' '.join('%5.1f(%d)'%(m,d-top) for m,d in sorted(out))
if __name__=='__main__':
    x,sr=read(sys.argv[1]); t0=float(sys.argv[2]); win=float(sys.argv[4]) if len(sys.argv)>4 else 6.0; ch=int(sys.argv[5]) if len(sys.argv)>5 else 0
    off=float(sys.argv[6]) if len(sys.argv)>6 else 60.0      # file time 0 = project time
    for t in np.arange(t0,float(sys.argv[3]),win):
        seg=x[int((t-off)*sr):int((t-off+win)*sr),ch]; print('%5.0f rms %6.1f | %s'%(t,20*np.log10(np.sqrt((seg**2).mean())+1e-12),peaks(seg,sr)))
