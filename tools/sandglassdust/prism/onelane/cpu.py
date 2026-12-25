# Offline cost of the voice chains: scsynth -N wall time for 120 s of audio (one core), minus an empty render
import time,sys
from scr import *
def chain(g,N,t=0.01):
    v=lambda x:[float(x)]*N
    e=g.synth(t,'EventADSR%d'%N,dict(out=300),dict(trigger=v(0),gate=v(1),attack=v(0.01),decay=v(20),sustain=v(0),release=v(1),peak=v(1)))
    n=g.synth(t,'Noise%d@type0'%N,dict(out=400,levels_sel=1),dict(levels=v(0))); g.add(t,'/n_mapan',n,'levels_ar',300,N)
    g.synth(t,'LinearGain%d'%N,{'in':300,'out':500},dict(gain=v(0.65))); g.synth(t,'AudioMerge%d_2'%N,dict(in1=400,in2=500,out=600))
    g.synth(t,'HPF%d'%N,{'in':600,'out':700},dict(freq=v(200))); g.synth(t,'LPF%d'%N,{'in':700,'out':800},dict(freq=v(2000)))
    g.synth(t,'CustomResonatorFreqs%d_18'%N,{'in':800,'out':900},dict(freqarray=[200.0+i for i in range(18*N)],decayarray=[2.0]*(18*N),amparray=[0.01]*(18*N)))
    for k in range(int(120/0.5)): g.set(0.02+k*0.5,e,'trigger',[float((k+j)%2) for j in range(N)])
def timed(build):
    g=G(seed=1); build(g); t0=time.time(); g.render(W+'/nrt/cpu.wav',120.0,nch=2); return time.time()-t0
base=timed(lambda g: None)
for N in (6,15,61):
    w=timed(lambda g: chain(g,N)); print('voice chain, %2d channels x 18 resonators: %.2f s for 120 s of audio -> %.2f %% of one core'%(N,w-base,100*(w-base)/120),flush=True)
os.remove(W+'/nrt/cpu.wav')
