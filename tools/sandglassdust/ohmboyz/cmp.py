import numpy as np
SR=44100
def db(x): return 20*np.log10(np.maximum(x,1e-12))
def align(a,b,maxlag=64):
    """integer lag (samples) to roll a so it best matches b, on the mono sums"""
    am=a.sum(1); bm=b.sum(1); n=min(len(am),len(bm)); best=(1e99,0)
    for lag in range(-maxlag,maxlag+1):
        e=((np.roll(am[:n],lag)[maxlag:n-maxlag]-bm[maxlag:n-maxlag])**2).sum()
        if e<best[0]: best=(e,lag)
    return best[1]
def resid(a,b,lag=None,name='',seg=None):
    n=min(len(a),len(b)); a=a[:n]; b=b[:n]
    if lag is None: lag=align(a,b)
    a2=np.roll(a,lag,axis=0)
    if seg is not None: a2=a2[seg]; b=b[seg]
    r=10*np.log10(((a2-b)**2).sum()/((b**2).sum()+1e-30)+1e-30)
    print('%-18s lag %+d  residual %.1f dB  level mine %s ref %s dB'%(name,lag,r,np.round(db(np.sqrt((a2**2).mean(0))),2),np.round(db(np.sqrt((b**2).mean(0))),2)))
    return lag,r
def echoes(y,t0,D=0.5625,n=12,pre=0.004,post=0.2):
    """energy (dB) of the windows around t0 + k D, per channel"""
    out=[]
    for k in range(n):
        a=int((t0+k*D-pre)*SR); b=int((t0+k*D+post)*SR); seg=y[a:b]; out.append(10*np.log10((seg**2).sum(0)+1e-30))
    return np.array(out)
