#!/usr/bin/env python3.14
# One AnalogBox voice offline: ABPitch -> ABOsc x k (+ABNoise) -> ABFilter -> ABAmp, envelopes written on control buses.
import numpy as np, os
from nrtlib import *
from wavio import read
SR=44100
AB=SC+'/Synthdefs/Defaults/AnalogBox/'
def seg(t,dur,a,b,curve):
    x=np.clip(t/max(dur,1e-6),0,1)
    return a+(b-a)*x if abs(curve)<1e-3 else a+(b-a)*(1-np.exp(curve*x))/(1-np.exp(curve))
def adsr(t,gate_len,A,D,S,R,ca=-4.0,cd=-4.0,cr=-4.0):
    """level at times t (s) for a gate open on [0, gate_len)"""
    def held(tt): return np.where(tt<A,seg(tt,A,0,1,ca),seg(tt-A,D,1,S,cd))
    v=held(np.minimum(t,gate_len)); rel=float(held(np.array([gate_len]))[0])
    return np.where(t<gate_len,v,seg(t-gate_len,R,rel,0,cr))
def render(p,notes,dur,out,pre=0.2):
    """p: dict of settings; notes: [(start s, length s, midi pitch)] (monophonic)"""
    sc=Score()
    for d in ('ABPitch1','ABOsc1','ABNoise1','ABFilter1','ABAmp1'): sc.add(0.0,'/d_recv',open(AB+d+'.scsyndef','rb').read())
    NOTE,MP,MCUT,MAMP,VEL,ZERO,VIS,FRQ=100,110,112,114,116,118,130,170   # control buses
    MIX,FILT,RAW,GATE=20,24,28,32                                          # audio buses
    def syn(name,node,**kw):
        args=[]
        for k,v in kw.items(): args+= [k,float(v) if not isinstance(v,int) else v]
        sc.add(0.0,'/s_new',name,node,1,0,*args)
    sc.add(0.0,'/c_set',VEL,1.0,ZERO,0.0,MP,0.0)
    syn('ABPitch1',1000,out=NOTE,pitch=notes[0][2],mpitch=MP,glide=p.get('glide',0.0),transpose=0.0,detune=0.0,vibamt=0.0)
    for i,o in enumerate(p['oscs']):
        syn('ABOsc1',1010+i,note=NOTE,out=MIX,raw=RAW+i,freqout=FRQ+i,oct=o.get('oct',0),semi=o.get('semi',0.0),fine=o.get('fine',0.0),ratio=1.0,
            skew=o.get('skew',0.0),round=o.get('round',1.0),pw=o.get('width',0.5),centered=1,level=o['level'],noise=o.get('noise',0.0),drift=p.get('drift',0.0),
            mslave=ZERO,mfm=ZERO,mskew=ZERO,mround=ZERO,mpw=ZERO,syncfreq=ZERO,sync=0)
    if p.get('noise',0)>0: syn('ABNoise1',1020,out=MIX,level=p['noise'],color=p.get('noise_color',0.0),mnoise=ZERO)
    syn('ABFilter1',1030,**{'in':MIX},out=FILT,note=NOTE,hpf=p.get('hpf',10.0),cutoff=p['cutoff'],keytrack=p.get('keytrack',0.0),mcut=MCUT,res=p.get('res',0.2),mres=ZERO,
        drive=p.get('drive',0.0),mdrive=ZERO,fb=p.get('fb',0.0),mfb=ZERO,mode=p.get('mode',3),type=0,sat=p.get('sat',0.0),vis=VIS,vison=0,on=1,level=1.0)
    syn('ABAmp1',1040,**{'in':FILT},out=0,vel=VEL,mamp=MAMP,gate=GATE,velsens=1.0,vca=1,drone=0,level=p.get('master',0.8))
    # envelopes (Env1 -> Amp, Env2 -> Cutoff x amount in semitones), last note's gate decides
    step=0.001; T=np.arange(0,dur,step); amp=np.zeros(len(T)); cut=np.zeros(len(T))
    for (st,ln,pitch) in notes:
        m=T>=st; tt=T[m]-st
        a=adsr(tt,ln,*p['env1']); c=adsr(tt,ln,*p['env2'])
        # a retrigger restarts from the level in effect (close enough for these short notes)
        amp[m]=np.maximum(a,0) if st==notes[0][0] else np.maximum(a,amp[m]*(tt<p['env1'][0]))
        cut[m]=c
        sc.add(pre+st,'/n_set',1000,'pitch',float(pitch))
    for k,t in enumerate(T):
        sc.add(pre+float(t),'/c_set',MAMP,float(amp[k]),MCUT,float(cut[k]*p['env2_amount']))
    r=sc.render(out,pre+dur,nch=1)
    x,_=read(out); return x[int(pre*SR):,0]
