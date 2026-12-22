# Movement of a PolyComb render: how each pitch's level, the total level and the brightness move over time.
#   pcmove.py file t0 t1   -> per-pitch mean / range (p90-p10) / main modulation period, level and centroid statistics
import sys,numpy as np
from wavio import read
BEAT=0.75
def analyse(x,sr,hop=0.125,win=0.5):
    N=int(win*sr); H=int(hop*sr); w=np.hanning(N); f=np.fft.rfftfreq(N,1/sr); P=[]
    for i in range(0,len(x)-N,H):
        p=np.zeros(len(f))
        for ch in range(x.shape[1]): p+=np.abs(np.fft.rfft(x[i:i+N,ch]*w))**2
        P.append(p)
    return f,np.array(P),hop
def period(v,hop):
    v=v-v.mean(); 
    if v.std()<1e-9: return 0.0
    ac=np.correlate(v,v,'full')[len(v)-1:]; ac/=ac[0]; lo=int(0.4/hop)
    # first autocorrelation peak after it has dropped below 0.2
    k=np.argmax(ac<0.2); 
    if k==0: return 0.0
    seg=ac[k:len(ac)//2]; 
    if len(seg)<3: return 0.0
    j=k+int(np.argmax(seg)); return j*hop if ac[j]>0.25 else 0.0
def report(path,t0,t1,quiet=False):
    x,sr=read(path); x=x[int(t0*sr):int(t1*sr)]; f,P,hop=analyse(x,sr)
    tot=10*np.log10(P.sum(1)+1e-30); cen=69+12*np.log2((P*f).sum(1)/(P.sum(1)+1e-30)/440+1e-9)
    rows=[]
    for m in range(28,97):
        fc=440*2**((m-69)/12); b=(f>fc*2**(-0.4/12))&(f<fc*2**(0.4/12))
        if b.sum()==0: continue
        v=10*np.log10(P[:,b].sum(1)+1e-30); rows.append((m,v))
    rows.sort(key=lambda r:-np.percentile(r[1],90)); top=rows[:12]; ref=np.percentile(top[0][1],90)
    out={'level range':np.percentile(tot,90)-np.percentile(tot,10),'level period beats':period(tot,hop)/BEAT,
         'centroid p10/p50/p90':[round(float(np.percentile(cen,q)),1) for q in (10,50,90)],'centroid period beats':period(cen,hop)/BEAT,
         'pitch range dB (median of top 12)':float(np.median([np.percentile(v,90)-np.percentile(v,10) for m,v in top])),
         'pitch period beats (median)':float(np.median([period(v,hop) for m,v in top]))/BEAT,
         'frame-to-frame change dB/s (median pitch)':float(np.median([np.abs(np.diff(v)).mean()/hop for m,v in top]))}
    if not quiet:
        print(path.split('/')[-1],'%.0f-%.0f s'%(t0,t1))
        for k,v in out.items(): print('   %-42s %s'%(k,np.round(v,1) if not isinstance(v,list) else v))
        print('   pitch: p90 level (rel) / range / period beats  ',' '.join('%d:%.0f/%.0f/%.1f'%(m,np.percentile(v,90)-ref,np.percentile(v,90)-np.percentile(v,10),period(v,hop)/BEAT) for m,v in sorted(top)))
    return out
if __name__=='__main__': report(sys.argv[1],float(sys.argv[2]),float(sys.argv[3]))
def corr(path,t0,t1,pitches):
    """mean correlation between the level curves of the given pitches (1: they move together, 0: independently)"""
    x,sr=read(path); x=x[int(t0*sr):int(t1*sr)]; f,P,hop=analyse(x,sr); V=[]
    for m in pitches:
        fc=440*2**((m-69)/12); b=(f>fc*2**(-0.4/12))&(f<fc*2**(0.4/12)); V.append(10*np.log10(P[:,b].sum(1)+1e-30))
    C=np.corrcoef(np.array(V)); n=len(pitches); return float((C.sum()-n)/(n*n-n))
