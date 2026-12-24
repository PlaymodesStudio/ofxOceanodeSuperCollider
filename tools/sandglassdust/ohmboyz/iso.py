import numpy as np,wf,sys
from ob import *
def lowlevels(y,t0,nmax=10,amp=0.5):
    NF=8192; F=np.fft.rfftfreq(NF,1/SR); b=(F>=50)&(F<=110); out=[]
    for k in range(1,nmax+1):
        a=int(round(t0*SR-34+k*24806.25))-int(0.004*SR); S=np.fft.rfft(y[a:a+NF],axis=0)
        out.append(20*np.log10(np.abs(S[b]).mean(0)/amp+1e-15))
    return np.array(out)
def probe(preset,t=22.0,name='x',dur=30,**kw):
    n=SR*dur; x=np.zeros((n,2)); x[int(t*SR),0]=0.5; x+=np.random.default_rng(3).standard_normal(x.shape)*1e-9
    wf.write('p_probe.wav',x); run('p_probe.wav','o_probe_%s.wav'%name,preset=preset,**kw); return load('o_probe_%s.wav'%name)
