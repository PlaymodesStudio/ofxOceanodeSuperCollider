# each Filter Ramps preset (note 76..83 held from 2 s to 32 s) on white noise: resonant peak (= cutoff) and filter type per 46 ms
import numpy as np,sys; SR=44100
x=np.load('wn34.npy')
n=2048; f=np.fft.rfftfreq(n,1/SR); w=np.hanning(n)
lf=np.log2(np.maximum(f,1)); grid=np.arange(np.log2(25),np.log2(18000),1/24)
def H(y,i):
    X=np.fft.rfft(x[i:i+n]*w); Y=np.fft.rfft(y[i:i+n]*w)
    h=np.abs(Y)**2/(np.abs(X)**2+1e-20)
    # smooth on a 1/6-octave log grid
    out=[]
    for g in grid:
        m=(lf>g-1/12)&(lf<g+1/12); out.append(10*np.log10(h[m].mean()+1e-20) if m.any() else np.nan)
    return np.array(out)
def pitch(hz): return 69+12*np.log2(hz/440)
for note in [int(a) for a in sys.argv[1:]] or range(76,84):
    y=np.load('lb_p%d.npy'%note)[:,0]; rows=[]
    for t in np.arange(1.5,33.0,0.5 if len(sys.argv)<=2 else 0.0465):
        h=H(y,int(t*SR)); k=np.nanargmax(h); pk=2**grid[k]
        lo=h[max(0,k-48)]-h[k]; hi=h[min(len(grid)-1,k+48)]-h[k]      # 2 octaves below / above the peak
        typ='LP' if lo>-6 and hi<-12 else 'HP' if hi>-6 and lo<-12 else 'BP' if lo<-9 and hi<-9 else 'flat' if h[k]-np.nanmedian(h)<3 else '?'
        rows.append((t,pitch(pk),h[k],lo,hi,typ))
    print('note %d:'%note,' '.join('%.1fs %s P%.0f(%+.0f/%+.0f)'%(t,ty,p,l,hh) for t,p,g,l,hh,ty in rows[::2 if len(sys.argv)<=2 else 1]))
