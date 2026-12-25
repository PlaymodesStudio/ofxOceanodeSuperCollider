import numpy as np
SR=44100
def lagof(a,b,maxlag=4000,n=SR*20,off=SR*12):
    A=np.fft.rfft(a[off:off+n],2*n); B=np.fft.rfft(b[off:off+n],2*n); c=np.fft.irfft(B*np.conj(A))
    c=np.r_[c[-maxlag:],c[:maxlag+1]]; return int(np.argmax(c))-maxlag     # b[t] ~ a[t-lag]
def align(a,b):
    L=lagof(a,b)
    if L>0: a=np.r_[np.zeros(L),a][:len(b)]
    elif L<0: a=np.r_[a[-L:],np.zeros(-L)][:len(b)]
    n=min(len(a),len(b)); return a[:n],b[:n],L
def gaindiff(a,b,win=0.375,thr=-50):
    """per window: level a - level b (dB), where b is active"""
    w=int(win*SR); k=min(len(a),len(b))//w
    ea=(a[:k*w].reshape(k,w)**2).mean(1); eb=(b[:k*w].reshape(k,w)**2).mean(1)
    m=10*np.log10(eb+1e-20)>thr; d=10*np.log10((ea[m]+1e-20)/(eb[m]+1e-20))
    return np.percentile(d,[10,50,90]),m.sum()
def resid(a,b):
    return 10*np.log10(((a-b)**2).sum()/((b**2).sum()+1e-20))
