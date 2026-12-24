# Prototype check (scratch only): the reverb + soft clip stage on Prism's own dry passage, with MetaVerb as installed and with the
# LFO-rate prototype (proto/MetaVerbX2, x1.046, phase as found by proto_lfo.py), against Prism's saved render
import sys,numpy as np
from scr import *
from plib import db,rms,read
from cmp_pass import summary,run_starts
from chain_det import unclip
import graph
def stage(defname,extra,zero,per):
    T=2.0; t0=T+zero
    while t0>T+0.02: t0-=per
    g=G(); B=graph.B
    g.synth(t0,defname,dict(**{'in':B['st'],'out':B['rev']},**graph.REV,**extra))
    g.synth(t0,'ClipMinMax2',{'in':B['rev'],'out':B['clip']},dict(min=[-1.5,-1.5],max=[1.5,1.5])); g.synth(t0,'UnaryOps2',{'in':B['clip'],'out':B['cube']},dict(operation=[4,4]))
    g.synth(t0,'LinearGain2',{'in':B['cube'],'out':B['c3']},dict(gain=[4/27.0,4/27.0])); g.synth(t0,'Arithmetic2@operation1',dict(in1=B['clip'],in2=B['c3'],out=0))
    g.play(T,W+'/nrt/pass_dry_unclipped.wav',B['st'])
    return g.render(W+'/nrt/proto_chain.wav',156.6+T,defdir=W+'/proto')[int(round(T*SR)):]
PER=1/(0.66*(SR/4)/9700); s=read(W+'/nrt/pass_sav.wav')[0]; a=summary(s)
for name,defname,extra,zero,per in (('MetaVerb2 as installed','MetaVerb2',{},0.073,PER),('prototype, LFO x1.046','MetaVerbX2',{'lfomul':1.046},0.09,PER/1.046)):
    y=stage(defname,extra,zero,per); b=summary(y)
    print(name,': stage - Prism, dB:',' '.join('%s %+.2f'%(k,b[k]-a[k]) for k in ('rms L','rms R','env 0.00-0.75','env 0.75-2.00','env 2.00-4.00','env 4.00-8.00')))
    print('     corr 1-3 s: Prism %.2f stage %.2f | first 250 ms residual per run:'%(a['corr 1.0-3.0'],b['corr 1.0-3.0']),np.round([10*np.log10(((y[int(t*SR):int(t*SR)+11025]-s[int(t*SR):int(t*SR)+11025])**2).sum()/(s[int(t*SR):int(t*SR)+11025]**2).sum()) for t in run_starts()],1))
