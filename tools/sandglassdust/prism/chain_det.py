# The reverb + soft clip stage alone on the whole passage, with Prism's own voices as input:
# Prism's dry render (reverb mix 0), its soft clip undone (the cubic inverted), through MetaVerb2 -> the graph's soft clip, against Prism's saved render.
import sys,numpy as np
from scr import *
from plib import db,rms,read
from cmp_pass import summary,run_starts
import graph
def unclip(y):
    """inverse of y = x - 4/27 x^3 on |x| <= 1.5 (Newton)"""
    y=np.clip(y,-1,1); x=y.copy()
    for _ in range(30): x=x-(x-(4/27)*x**3-y)/(1-(4/9)*x**2+1e-9)
    return np.clip(x,-1.5,1.5)
if __name__=='__main__':
    T=64*14/SR; trev=float(sys.argv[1]) if len(sys.argv)>1 else 0.085
    d=read(W+'/nrt/pass_dry.wav')[0][:,0]; wf.write(W+'/nrt/pass_dry_unclipped.wav',unclip(d))
    g=G(); B=graph.B
    rev=g.synth(T+trev,'MetaVerb2',dict(**{'in':B['st'],'out':B['rev']},**graph.REV))
    c1=g.synth(T+trev,'ClipMinMax2',{'in':B['rev'],'out':B['clip']},dict(min=[-1.5,-1.5],max=[1.5,1.5]))
    c2=g.synth(T+trev,'UnaryOps2',{'in':B['clip'],'out':B['cube']},dict(operation=[4,4]))
    c3=g.synth(T+trev,'LinearGain2',{'in':B['cube'],'out':B['c3']},dict(gain=[4/27.0,4/27.0]))
    c4=g.synth(T+trev,'Arithmetic2@operation1',dict(in1=B['clip'],in2=B['c3'],out=0))
    g.play(T,W+'/nrt/pass_dry_unclipped.wav',B['st'])
    y=g.render(W+'/nrt/pass_chain.wav',len(d)/SR+T)[int(round(T*SR)):]
    s=read(W+'/nrt/pass_sav.wav')[0]; a=summary(s); b=summary(y)
    print('reverb + soft clip on Prism\'s own dry passage (LFO start %.3f s after Prism\'s load) | Prism | graph stage | diff'%trev)
    for k in a: print('   %-14s %8.2f %8.2f  %+6.2f'%(k,a[k],b[k],b[k]-a[k]))
    n=min(len(y),len(s))
    for t in run_starts():
        i=int(t*SR); print('   run at %.3f s: residual of the first 250 ms %.1f dB, first 1 s %.1f dB'%(t,10*np.log10(((y[i:i+11025]-s[i:i+11025])**2).sum()/(s[i:i+11025]**2).sum()),10*np.log10(((y[i:i+44100]-s[i:i+44100])**2).sum()/(s[i:i+44100]**2).sum())))
