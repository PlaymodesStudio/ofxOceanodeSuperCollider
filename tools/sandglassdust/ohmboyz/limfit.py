# the plugin's +0.56 dB limiter (measured on the dry path: one per input channel; the same law sits in the delay loop): model fit
import numpy as np
from ob import *
from wavio import read
T=1.067
x,_=read('p_lim.wav'); d=load('o_lim_dry.wav'); n=min(len(d),len(x)-34); xin=np.roll(x[34:34+n,0],4); y=d[:n,0]
a0=int(27.5*SR); a1=int(33.9*SR)          # the bursts at 1.1, 1.25 (28, 30 s) ... 1.5, 2.0
xi=xin[a0:a1].tolist(); yo=y[a0:a1]
def ff(ta,tr,xs=xi):
    """feed-forward: peak follower on |x| (attack / release time constants, s), gain = min(1, T / env)"""
    ca=1-np.exp(-1/(ta*SR)); cr=1-np.exp(-1/(tr*SR)); e=0.0; out=[]
    for v in xs:
        a=abs(v); e+= (ca if a>e else cr)*(a-e); out.append(v*(T/e if e>T else 1.0))
    return np.array(out)
def fbk(ta,tr,xs=xi):
    """feedback: the gain falls while the output is over T, recovers towards 1 otherwise"""
    ca=1-np.exp(-1/(ta*SR)); cr=1-np.exp(-1/(tr*SR)); g=1.0; out=[]
    for v in xs:
        o=v*g; a=abs(o)
        if a>T: g+=ca*(T/abs(v)-g)
        else: g+=cr*(1.0-g)
        out.append(o)
    return np.array(out)
def err(o): return 10*np.log10(((o-yo)**2).sum()/((np.array(xi)-yo)**2).sum())     # relative to what the limiter removes
if __name__=='__main__':
    best=[]
    for name,f in (('feed-forward',ff),('feedback',fbk)):
        for ta in (0.0005,0.001,0.002,0.004,0.008,0.015,0.03):
            for tr in (0.002,0.005,0.01,0.02,0.05,0.1,0.2):
                e=err(f(ta,tr)); best.append((e,name,ta,tr))
    best.sort(); 
    for b in best[:8]: print('%.1f dB  %s attack %g release %g'%b)
def rms(tau,xs=xi,T_=T,tr=None):
    """one-pole mean of x^2 (time constant tau, or tau up / tr down); level = sqrt(2 mean) (a sine's peak); gain = min(1, T / level)"""
    c=1-np.exp(-1/(tau*SR)); c2=c if tr is None else 1-np.exp(-1/(tr*SR)); m=0.0; out=[]; T2=T_*T_
    for v in xs:
        q=v*v; m+=(c if q>m else c2)*(q-m); l=2*m
        out.append(v*((T2/l)**0.5 if l>T2 else 1.0))
    return np.array(out)
def absavg(tau,xs=xi):
    c=1-np.exp(-1/(tau*SR)); m=0.0; out=[]; k=np.pi/2
    for v in xs:
        m+=c*(abs(v)-m); l=m*k; out.append(v*(T/l if l>T else 1.0))
    return np.array(out)
