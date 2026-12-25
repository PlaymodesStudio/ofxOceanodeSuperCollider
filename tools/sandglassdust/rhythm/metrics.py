# punch / level measures for the rhythm track (mono: channel 0), times relative to song 60 s
import numpy as np
SR=44100; SPB=0.75
ACTIVE=[(72.0,77.8125),(78,83.4375),(84,89.0625),(90,95.0625),(120,125.8125),(126,131.8125),(132,137.0625),(138,143.0625)]   # REAPER's mute envelope (1 = playing)
def mask(n,t0=60.0,act=ACTIVE):
    m=np.zeros(n,bool)
    for a,b in act: m[max(0,int((a-t0)*SR)):max(0,int((b-t0)*SR))]=True
    return m
def db(v): return 10*np.log10(np.asarray(v)+1e-20)
EDGES=[20,40,63,100,160,250,400,630,1000,1600,2500,4000,6300,10000,16000]
def bands(x,m=None):
    if m is None: m=np.ones(len(x),bool)
    n=4096; w=np.hanning(n); P=np.zeros(n//2+1); k=0
    idx=np.flatnonzero(m[:len(x)-n:n//2]*1)*(n//2)
    for i in idx:
        if m[i:i+n].all(): P+=np.abs(np.fft.rfft(x[i:i+n]*w))**2; k+=1
    P/=max(k,1); f=np.fft.rfftfreq(n,1/SR)
    return np.array([db(P[(f>=a)&(f<b)].sum()) for a,b in zip(EDGES[:-1],EDGES[1:])])
def env(x,win):
    w=int(win*SR); c=np.cumsum(np.r_[0,x**2]); return np.sqrt((c[w:]-c[:-w])/w)
def hits(x,t0=60.0,act=ACTIVE,slot=SPB/4):
    """per 16th-note slot inside the active sections: peak dBFS, slot RMS dB, crest dB, attack ratio (0-10 ms vs 10-80 ms energy), 5 ms envelope peak"""
    out=[]
    for a,b in act:
        s=a
        while s+slot<=b+1e-9:
            i=int(round((s-t0)*SR)); seg=x[i:i+int(slot*SR)]
            if len(seg)<int(slot*SR): break
            r=np.sqrt((seg**2).mean())
            if r>10**(-45/20):
                pk=np.abs(seg).max(); e5=env(seg,0.005).max()
                a1=(seg[:int(0.010*SR)]**2).mean(); a2=(seg[int(0.010*SR):int(0.080*SR)]**2).mean()
                out.append((s,20*np.log10(pk),20*np.log10(r),20*np.log10(pk/r),db(a1/(a2+1e-20)),20*np.log10(e5)))
            s+=slot
    return np.array(out)
def st_crest(xm):
    a=env(xm,0.005); b=env(xm,0.3); off=(len(a)-len(b))//2; a=a[off:off+len(b)]
    return np.percentile(20*np.log10(a[::441]/(b[::441]+1e-9)+1e-9),[50,90,99])
def summary(x,t0=60.0,name=''):
    m=mask(len(x),t0); xm=x[m]
    h=hits(x,t0)
    q=lambda c:np.percentile(h[:,c],[10,50,90])
    r={'name':name,'rms':20*np.log10(np.sqrt((xm**2).mean())+1e-12),'peak':20*np.log10(np.abs(xm).max()+1e-12),
       'crest':20*np.log10(np.abs(xm).max()/np.sqrt((xm**2).mean())),
       'nhits':len(h),'hit_peak':q(1),'hit_rms':q(2),'hit_crest':q(3),'attack':q(4),'env5':q(5),
       'bands':bands(x,m),
       'st_crest':st_crest(xm)}
    return r
def show(r,ref=None):
    f=lambda a:' '.join('%6.1f'%v for v in np.atleast_1d(a))
    print('%-22s rms %6.1f peak %6.1f crest %5.1f | hits %4d peak[p10 p50 p90] %s | rms %s | crest %s | attack %s | env5 %s'%(r['name'],r['rms'],r['peak'],r['crest'],r['nhits'],f(r['hit_peak']),f(r['hit_rms']),f(r['hit_crest']),f(r['attack']),f(r['env5'])))
    if ref is not None:
        print('%-22s bands-ref (20,40,63,100,160,250,400,630,1k,1.6k,2.5k,4k,6.3k,10k): %s   overall %.1f'%('',f((r['bands']-r['rms'])-(ref['bands']-ref['rms'])),r['rms']-ref['rms']))
