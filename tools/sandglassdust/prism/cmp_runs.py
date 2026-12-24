# Statistics of the runs: Prism against the model (24 realisations of each kind of run on both sides)
import sys,numpy as np
from plib import *
from r_runs import RP,L0,RP8,NR8,RP9
EDGES=[88,177,354,707,1414,2828,5657,11314]          # octave bands centred 125 ... 8k
def bands(x):
    N=len(x); X=np.abs(np.fft.rfft(x*np.hanning(N)))**2; f=np.fft.rfftfreq(N,1/SR)
    return np.array([10*np.log10(X[(f>=a)&(f<b)].sum()/N**2*8/3*2+1e-30) for a,b in zip(EDGES[:-1],EDGES[1:])])
TW=[(0,.05),(.05,.1),(.1,.2),(.2,.3),(.3,.4),(.4,.5),(.5,.6),(.6,.7),(.7,.8),(.8,1.0),(1.0,1.5),(1.5,2),(2,3),(3,4),(4,6),(6,8)]
def feats(seg):
    """seg: one run, 2 channels, from its first note-on"""
    m=seg.mean(1); f={}
    f['rms L']=db(rms(seg[:int(8*SR),0])); f['rms R']=db(rms(seg[:int(8*SR),1])); f['peak']=db(np.abs(seg).max())
    for (a,b) in TW:
        s=seg[int(a*SR):int(b*SR)]; f['env %.2f-%.2f'%(a,b)]=db(rms(s.reshape(-1)))
    bd=bands(m[:int(4*SR)])
    for i,c in enumerate((125,250,500,1000,2000,4000,8000)): f['band %d'%c]=bd[i]
    for (a,b) in ((0,.2),(.2,1),(1,3),(3,6)):
        s=seg[int(a*SR):int(b*SR)]; f['corr %.1f-%.1f'%(a,b)]=float(np.corrcoef(s[:,0],s[:,1])[0,1])
    f['L-R dB']=f['rms L']-f['rms R']
    return f
def table(path,nr=24,rp=RP):
    x=read(path)[0][L0:]; return [feats(x[k*rp:(k+1)*rp]) for k in range(nr)]
def compare(ref,mod,title,nr=24,rp=RP):
    A=table(ref,nr,rp); B=table(mod,nr,rp); keys=list(A[0].keys()); rows=[]
    print(title); print('%-16s %9s %6s | %9s %6s | %7s  %s'%('feature','Prism','sd','model','sd','diff','(diff / standard error)'))
    for k in keys:
        a=np.array([r[k] for r in A]); b=np.array([r[k] for r in B]); se=np.sqrt(a.var(ddof=1)/len(a)+b.var(ddof=1)/len(b))
        print('%-16s %9.2f %6.2f | %9.2f %6.2f | %+7.2f  (%+.1f)'%(k,a.mean(),a.std(ddof=1),b.mean(),b.std(ddof=1),b.mean()-a.mean(),(b.mean()-a.mean())/(se+1e-12)))
        rows.append((k,a.mean(),a.std(ddof=1),b.mean(),b.std(ddof=1)))
    return rows
if __name__=='__main__':
    import json
    res={}
    for kind in ('A','B'):
        res[kind+'_dry']=compare(W+'/nrt/runs8%s_dry.wav'%kind,W+'/nrt/mruns8%s_dry.wav'%kind,'--- run %s, dry voice (reverb off): 96 runs each side, 8.0 s apart ---'%kind,NR8,RP8)
        res[kind+'_sav']=compare(W+'/nrt/runs9%s_sav.wav'%kind,W+'/nrt/mruns9%s_sav.wav'%kind,'--- run %s, with reverb, as saved: 96 runs each side, 9.14 s apart ---'%kind,NR8,RP9)
    json.dump(res,open(W+'/cmp_runs.json','w'),indent=1)
