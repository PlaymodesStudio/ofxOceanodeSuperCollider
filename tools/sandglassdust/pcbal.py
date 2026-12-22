# PolyComb A over the song: energy at the comb's harmonics against energy at saw-only scale pitches, and how much the single
# saw pitches differ in level (spread) and change between 4 s windows (motion). Reaktor reference against a PolyCombBox render.
import sys,numpy as np
from wavio import read
HIRA=[0,2,3,7,8]; NOTES=[(96,120,57),(120,144,64),(144,168,62),(168,206,67)]
def lev(X,f,m): 
    fc=440*2**((m-69)/12); b=(f>fc*2**(-0.35/12))&(f<fc*2**(0.35/12)); return X[b].sum()
def analyse(path,lead):
    x,sr=read(path); x=x[int(lead*sr):]; N=1<<15; f=np.fft.rfftfreq(N,1/sr); rows=[]
    for a,b,note in NOTES:
        comb=[note-20+k for k in (0,12,19,24,28,31)]; saws=[note-27+12*o+d for o in range(4) for d in HIRA]; saws=[s for s in saws if all(abs(s-c)>0.6 for c in comb)]
        W=[]
        for t in np.arange(a+1,b-4,4.0):
            s=x[int((t-96)*sr):int((t-96+4)*sr)]; X=np.zeros(N//2+1)
            for ch in range(s.shape[1]):
                for i in range(0,len(s)-N,N//2): X+=np.abs(np.fft.rfft(s[i:i+N,ch]*np.hanning(N)))**2
            W.append(([lev(X,f,m) for m in comb],[lev(X,f,m) for m in saws]))
        C=np.array([w[0] for w in W]); S=np.array([w[1] for w in W]); Sd=10*np.log10(S+1e-30)
        rows.append((note,10*np.log10(C.sum(1).mean()+1e-30),10*np.log10(S.sum(1).mean()+1e-30),float(np.mean(np.sort(Sd,1)[:,-5:].std(1))),float(np.abs(np.diff(Sd,axis=0)).mean()) if len(W)>1 else 0.0,
                     [saws[i] for i in np.argsort(-S.mean(0))[:5]]))
    return rows
if __name__=='__main__':
    R=analyse(sys.argv[1],0.5)
    for p in sys.argv[2:]:
        O=analyse(p,0.0); print(p)
        for r,o in zip(R,O): print('  note %d | saws-comb dB: rk %+5.1f ours %+5.1f | saw level rk %5.1f ours %+5.1f | motion dB per 4 s: rk %4.1f ours %4.1f | loudest saws rk %s ours %s'%(r[0],r[2]-r[1],o[2]-o[1],r[2],o[2]-r[2],r[4],o[4],r[5],o[5]))
