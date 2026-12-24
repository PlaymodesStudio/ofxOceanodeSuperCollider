# Reverb parameters against Prism's reverb with the same voices (96 runs of each kind): mean level difference per time window
import sys,numpy as np
import graph,chain_runs
from chain_runs import *
def diff(kind,**rev):
    old=dict(graph.REV); graph.REV.update(rev)
    y=stage(W+'/nrt/runs8%s_dry.wav'%kind,W+'/nrt/chainscan_%s.wav'%kind)[L0:]; graph.REV.clear(); graph.REV.update(old)
    s=read(W+'/nrt/runs8%s_sav.wav'%kind)[0][L0:]; W_=[(0,1),(1,2),(2,3),(3,4),(4,6),(6,8)]; D=[]
    for k in range(NR8):
        a=s[k*RP8:(k+1)*RP8]; b=y[k*RP8:(k+1)*RP8]
        D.append([db(rms(b[int(t0*SR):int(t1*SR)].reshape(-1)))-db(rms(a[int(t0*SR):int(t1*SR)].reshape(-1))) for t0,t1 in W_]+[db(rms(b[:,0]))-db(rms(a[:,0])),db(rms(b[:,1]))-db(rms(a[:,1]))])
    return np.array(D).mean(0)
if __name__=='__main__':
    for arg in sys.argv[1:]:
        rev=dict((k,float(v)) for k,v in (x.split('=') for x in arg.split(',')))
        a=diff('A',**rev); b=diff('B',**rev); print(rev,'| A: 0-1 1-2 2-3 3-4 4-6 6-8 s, rms L, R:',np.round(a,2),'| B:',np.round(b,2),'| mean 2-8 s %.2f'%np.concatenate([a[2:6],b[2:6]]).mean(),flush=True)
