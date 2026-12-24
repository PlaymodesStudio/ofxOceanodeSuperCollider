# sim.py plus the plugin's limiter (gain = min(1, T / sqrt(2 mean(x^2))), one-pole mean of 10 ms, T = 1.067) at a chosen place
import numpy as np,json
import sim
SR=44100.0
def run(x,pos='loop',T=1.067,tau=0.010,beat0=80.0,dry=0.0,**kw):
    """pos: None | 'pre' (the delay's input signal only) | 'loop' (input + feedback, before the delay) | 'post' (after the filter, feedback taken after it)"""
    p=dict(fb=0.49875,q=2.20125,g=0.446,dly=24806.25,off=-150.0,p0=69.96575,pd=43.627); p.update(kw)
    n=len(x); m=x.sum(1); pitch,pan=sim.lfo(n,beat0,off=p['off']); pitch=pitch+(p['p0']-sim.PITCH0)+(p['pd']-sim.PITCHD)*(pitch-sim.PITCH0)/sim.PITCHD
    fc=440*2**((pitch-69)/12); w0=2*np.pi*fc/SR; al=np.sin(w0)/(2*p['q']); c=np.cos(w0)
    b0=((1-c)/2/(1+al)).tolist(); a1=(-2*c/(1+al)).tolist(); a2=((1-al)/(1+al)).tolist()
    D=int(p['dly']); fr=p['dly']-D; fb=p['fb']; cm=1-np.exp(-1/(tau*SR)); T2=T*T
    ml=m.tolist(); buf=[0.0]*n; y=[0.0]*n; x1=x2=y1=y2=0.0; ms=0.0; gr=[1.0]*n
    for i in range(n):
        j=i-D
        w=buf[j]*(1-fr)+buf[j-1]*fr if j>=1 else 0.0
        v=b0[i]*(w+2*x1+x2)-a1[i]*y1-a2[i]*y2
        x2=x1;x1=w;y2=y1;y1=v
        if pos=='post':
            ms+=cm*(v*v-ms); l=2*ms
            if l>T2: g=(T2/l)**0.5; v*=g; gr[i]=g
        vo=v
        if pos=='out':      # limiter on what is heard only: the feedback keeps the unlimited signal
            ms+=cm*(v*v-ms); l=2*ms
            if l>T2: g=(T2/l)**0.5; vo=v*g; gr[i]=g
        y[i]=vo
        u=ml[i]
        if pos=='pre':
            ms+=cm*(u*u-ms); l=2*ms
            if l>T2: g=(T2/l)**0.5; u*=g; gr[i]=g
        u+=fb*v
        if pos=='loop':
            ms+=cm*(u*u-ms); l=2*ms
            if l>T2: g=(T2/l)**0.5; u*=g; gr[i]=g
        buf[i]=u
    y=np.array(y)*p['g']
    return np.stack([x[:,0]*dry+y*(1-pan)/2,x[:,1]*dry+y*(1+pan)/2],1),np.array(gr)
