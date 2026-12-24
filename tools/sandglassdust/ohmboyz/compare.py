# graph against plugin: residual after alignment, level per octave band, per time segment
import sys,numpy as np
import ob,scg
SR=44100
EDGES=[31.5,63,125,250,500,1000,2000,4000,8000,16000]
def bands(x):
    n=1<<int(np.floor(np.log2(len(x)))); X=np.abs(np.fft.rfft(x[:n],axis=0))**2; f=np.fft.rfftfreq(n,1/SR)
    return np.array([10*np.log10(X[(f>=a)&(f<b)].sum()+1e-30) for a,b in zip(EDGES[:-1],EDGES[1:])])
def fshift(a,fr):
    A=np.fft.rfft(a,axis=0); f=np.fft.rfftfreq(len(a)); return np.fft.irfft(A*np.exp(-2j*np.pi*f*fr)[:,None],len(a),axis=0)
def report(mine,ref,name='',t0=4.0,seg=8.0,lag=None,quiet=False,frac=False):
    n=min(len(mine),len(ref)); a=mine[:n]; b=ref[:n]
    if lag is None:
        best=(1e99,0); s=slice(int(t0*SR),min(n,int((t0+20)*SR)))
        for l in range(-8,13):
            e=((np.roll(a,l,axis=0)[s]-b[s])**2).sum()
            if e<best[0]: best=(e,l)
        lag=best[1]
    a=np.roll(a,lag,axis=0); s=slice(int(t0*SR),n-SR)
    db=lambda p: 10*np.log10(p+1e-30)
    res=db(((a[s]-b[s])**2).sum()/(b[s]**2).sum())
    lv=db((a[s]**2).mean(0))-db((b[s]**2).mean(0))
    out=dict(lag=lag,resid=res,level=lv)
    if not quiet:
        print('%-22s lag %+d  residual %6.1f dB   level diff L %+.2f R %+.2f dB (ref %.1f / %.1f dBFS rms)'%(name,lag,res,lv[0],lv[1],db((b[s]**2).mean(0))[0],db((b[s]**2).mean(0))[1]))
        segs=[]; k=int(t0*SR)
        while k+int(seg*SR)<=n-SR:
            q=slice(k,k+int(seg*SR)); segs.append(db(((a[q]-b[q])**2).sum()/((b[q]**2).sum()+1e-30))); k+=int(seg*SR)
        print('      residual per %g s: '%seg+' '.join('%.1f'%v for v in segs))
        bd=bands(a[s].sum(1))-bands(b[s].sum(1)); bl=bands(a[s][:,0])-bands(b[s][:,0]); br=bands(a[s][:,1])-bands(b[s][:,1])
        print('      band level diff dB (31-63 .. 8k-16k)  L+R: '+' '.join('%+.2f'%v for v in bd)); print('         L: '+' '.join('%+.2f'%v for v in bl)+'   R: '+' '.join('%+.2f'%v for v in br))
        rb=bands((a[s]-b[s]).sum(1))-bands(b[s].sum(1)); print('      residual per band dB: '+' '.join('%.1f'%v for v in rb))
    if frac:
        q=slice(int(t0*SR),int(t0*SR)+(1<<19)); best=min(((db(((fshift(a[q],fr)-b[q])**2).sum()/(b[q]**2).sum()),fr) for fr in np.arange(-1,1.01,0.1)))
        print('      best fractional shift %+.1f samples -> %.1f dB'%(best[1],best[0])); out['frac']=best
    return out
def plugin_wet(sig,kind='full'): 
    y=ob.load('o_%s_%s.wav'%(sig,kind)); d=ob.load('o_%s_dry.wav'%sig); n=min(len(y),len(d)); return y[:n]-d[:n]
