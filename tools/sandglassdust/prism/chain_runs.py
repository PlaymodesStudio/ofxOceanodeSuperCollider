# The reverb + soft clip stage on Prism's own dry voices, 96 runs: per run, body (0..1 s) and tail (3..6 s) level against Prism's saved render
import sys,os,numpy as np
from scr import *
from plib import db,rms,read
from chain_det import unclip
from r_runs import L0,RP8,NR8
import graph
def stage(dry_path,out,T=64*14/SR,trev=0.085):
    d=read(dry_path)[0][:,0]; wf.write(W+'/nrt/tmp_unclipped.wav',unclip(d))
    g=G(); B=graph.B
    g.synth(T+trev,'MetaVerb2',dict(**{'in':B['st'],'out':B['rev']},**graph.REV))
    g.synth(T+trev,'ClipMinMax2',{'in':B['rev'],'out':B['clip']},dict(min=[-1.5,-1.5],max=[1.5,1.5]))
    g.synth(T+trev,'UnaryOps2',{'in':B['clip'],'out':B['cube']},dict(operation=[4,4]))
    g.synth(T+trev,'LinearGain2',{'in':B['cube'],'out':B['c3']},dict(gain=[4/27.0,4/27.0]))
    g.synth(T+trev,'Arithmetic2@operation1',dict(in1=B['clip'],in2=B['c3'],out=0))
    g.play(T,W+'/nrt/tmp_unclipped.wav',B['st'])
    return g.render(out,len(d)/SR+T)[int(round(T*SR)):]
if __name__=='__main__':
    from r_runs import RP9
    for name,pre,rp in (('8.0 s apart (every run at the same phase of the graph reverb\'s LFO)','8',RP8),('9.14 s apart (all phases)','9',RP9)):
        for kind in ('A','B'):
            if not os.path.exists(W+'/nrt/runs%s%s_dry.wav'%(pre,kind)): continue
            y=stage(W+'/nrt/runs%s%s_dry.wav'%(pre,kind),W+'/nrt/chain%s%s.wav'%(pre,kind))[L0:]; s=read(W+'/nrt/runs%s%s_sav.wav'%(pre,kind))[0][L0:]
            W_=[(0,1),(1,2),(2,3),(3,4),(4,6),(6,8)]; D=[]
            for k in range(NR8):
                a=s[k*rp:(k+1)*rp]; b=y[k*rp:(k+1)*rp]
                D.append([db(rms(b[int(t0*SR):int(t1*SR)].reshape(-1)))-db(rms(a[int(t0*SR):int(t1*SR)].reshape(-1))) for t0,t1 in W_]+[db(rms(b[:8*SR,c]))-db(rms(a[:8*SR,c])) for c in (0,1)])
            D=np.array(D); print('run',kind,name,': graph stage - Prism, same voices, dB, windows 0-1 1-2 2-3 3-4 4-6 6-8 s, whole L, whole R'); print('    mean',np.round(D.mean(0),2),'sd over runs',np.round(D.std(0),2),flush=True)
