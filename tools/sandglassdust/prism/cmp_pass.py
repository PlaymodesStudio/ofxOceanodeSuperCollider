# The whole passage (track 11's 48 notes, 60..216 s): Prism's render against NSEED renders of the graph (each its own noise)
import sys,json,numpy as np
from plib import *
import m_runs
from r_runs import passage,L0
from cmp_runs import feats,bands,EDGES
NSEED=24
TREV=float(sys.argv[1]) if __name__=='__main__' and len(sys.argv)>1 and sys.argv[1]!='pseudo' else 0.085      # when the reverb synth starts: sets the phase of its 0.75 Hz LFO against the notes (0.085 s = Prism's phase in these renders)
STARTS=sorted(set(round(t,6) for t,d,p in passage() if p in (61,59) and True))
def run_starts():
    ns=sorted(passage()); out=[ns[0][0]]
    for a,b in zip(ns[:-1],ns[1:]):
        if b[0]-a[0]>1.0: out.append(b[0])
    return out
def summary(x):
    """levels over the six runs (8 s from each run's first note): whole, per channel, octave bands, per run"""
    st=run_starts(); return summary_segs([x[int(t*SR):int(t*SR)+8*SR] for t in st])
def summary_segs(segs):
    allx=np.concatenate(segs)
    out={'rms L':db(rms(allx[:,0])),'rms R':db(rms(allx[:,1])),'peak':db(np.abs(allx).max())}
    bd=np.array([bands(s.mean(1)[:4*SR]) for s in segs]); 
    for i,c in enumerate((125,250,500,1000,2000,4000,8000)): out['band %d'%c]=float(10*np.log10((10**(bd[:,i]/10)).mean()))
    for (a,b) in ((0,.75),(.75,2),(2,4),(4,8)): out['env %.2f-%.2f'%(a,b)]=db(rms(np.concatenate([s[int(a*SR):int(b*SR)] for s in segs]).reshape(-1)))
    for (a,b) in ((0,.2),(.2,1),(1,3),(3,6)):
        s=np.concatenate([s[int(a*SR):int(b*SR)] for s in segs]); out['corr %.1f-%.1f'%(a,b)]=float(np.corrcoef(s[:,0],s[:,1])[0,1])
    for k,s in enumerate(segs): out['run %d rms'%(k+1)]=db(rms(s.reshape(-1)))
    return out
def pseudo(prefix,n=24):
    """passages made of runs of the 96-run sets (9.14 s apart): 4 runs of kind A + 2 of kind B each, as the track has"""
    from r_runs import RP9
    A=read(W+'/nrt/%sA_sav.wav'%prefix)[0][L0:]; B=read(W+'/nrt/%sB_sav.wav'%prefix)[0][L0:]; seg=lambda x,k: x[k*RP9:k*RP9+8*SR]
    return [summary_segs([seg(A,4*k+i) for i in range(4)]+[seg(B,2*k+i) for i in range(2)]) for k in range(n)]
if __name__=='__main__':
    ref=summary(read(W+'/nrt/pass_sav.wav')[0])
    if 'pseudo' in sys.argv:
        P=pseudo('runs9'); M=pseudo('mruns9'); res={}
        print('passages of 4 + 2 runs drawn from the 96-run sets, 24 on each side; the last columns place Prism\'s own render of the track')
        print('%-14s | %8s %6s | %8s %6s | %7s %6s | %8s %7s %7s'%('feature','Prism','sd','model','sd','diff','d/se','track','z Prism','z model'))
        for k in ref:
            if k.startswith('run '): continue
            a=np.array([m[k] for m in P]); b=np.array([m[k] for m in M]); se=np.sqrt(a.var(ddof=1)/len(a)+b.var(ddof=1)/len(b))
            res[k]=(float(a.mean()),float(a.std(ddof=1)),float(b.mean()),float(b.std(ddof=1)),ref[k])
            print('%-14s | %8.2f %6.2f | %8.2f %6.2f | %+7.2f %+6.1f | %8.2f %+7.1f %+7.1f'%(k,a.mean(),a.std(ddof=1),b.mean(),b.std(ddof=1),b.mean()-a.mean(),(b.mean()-a.mean())/se,ref[k],(ref[k]-a.mean())/a.std(ddof=1),(ref[k]-b.mean())/b.std(ddof=1)))
        json.dump(res,open(W+'/cmp_pass_pseudo.json','w'),indent=1); sys.exit()
    M=[]
    for sd in range(NSEED):
        y=m_runs.render(passage(),W+'/nrt/mpass_%d.wav'%sd,L0/SR+156.0,'full',seed=100+sd,t_rev=TREV); M.append(summary(y)); print(sd,flush=True,end=' ')
    print(); print('%-14s %8s | %8s %6s %8s %8s | %6s'%('whole passage','Prism','model','sd','min','max','z'))
    res={}
    for k in ref:
        v=np.array([m[k] for m in M]); z=(ref[k]-v.mean())/(v.std(ddof=1)+1e-9); res[k]=(ref[k],float(v.mean()),float(v.std(ddof=1)),float(v.min()),float(v.max()),float(z))
        print('%-14s %8.2f | %8.2f %6.2f %8.2f %8.2f | %+6.1f'%(k,ref[k],v.mean(),v.std(ddof=1),v.min(),v.max(),z))
    json.dump(res,open(W+'/cmp_pass_%g.json'%TREV,'w'),indent=1)
