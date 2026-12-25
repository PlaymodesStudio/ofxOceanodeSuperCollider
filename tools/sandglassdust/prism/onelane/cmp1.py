# one-lane strikes (tab/<tag><p>.json) against Prism's (tab/s<p>.json): per partial frequency (cents), decay (%), level at the
# note-off (dB), energy over the note (dB), coherent part
import json,sys,numpy as np,os
W=os.path.dirname(os.path.abspath(__file__))
NOM=[1.0,2.0,3.0,4.002,5.017,6.08,7.266,8.693,10.462,12.542,14.692,16.552,17.843]
def match(rows):
    f0=rows[0]['freq']; out={}
    for r in rows:
        k=int(np.argmin([abs(r['freq']/f0-n)/n for n in NOM]))
        if abs(r['freq']/f0-NOM[k])/NOM[k]<0.006 and k not in out: out[k]=r
    return out
tag=sys.argv[1]; PS=[int(a) for a in sys.argv[2:]]; allr=[]
for p in PS:
    a=match(json.load(open(W+'/tab/s%d.json'%p))); b=match(json.load(open(W+'/tab/%s%d.json'%(tag,p))))
    ks=sorted(set(a)&set(b)); r=[]
    for k in ks:
        r.append((k+1,1200*np.log2(b[k]['freq']/a[k]['freq']),100*(b[k]['decay_db_s']/a[k]['decay_db_s']-1),b[k]['power_off_db']-a[k]['power_off_db'],b[k]['energy_db']-a[k]['energy_db'],b[k]['coherent'],a[k]['coherent']))
    r=np.array(r); allr.append((p,r))
    print('pitch %3d: %2d partials | freq worst %.2f cents | decay worst %+.2f %% | level at note-off p1..p6 %s | mean of 1..13 %+.2f dB | energy p1..p6 %s | coherent p1 %.2f/%.2f'%(
        p,len(ks),np.abs(r[:,1]).max(),r[np.abs(r[:,2]).argmax(),2],np.round(r[:6,3],1),r[:,3].mean(),np.round(r[:6,4],1),r[0,5],r[0,6]))
R=np.concatenate([r for p,r in allr]); 
print('all: freq worst %.2f cents; decay worst %.2f %%; level at note-off mean %+.2f dB (sd %.2f) partials 1-6 mean %+.2f; energy mean %+.2f dB (sd %.2f)'%(np.abs(R[:,1]).max(),np.abs(R[:,2]).max(),R[:,3].mean(),R[:,3].std(),R[R[:,0]<=6,3].mean(),R[:,4].mean(),R[:,4].std()))
for k in range(1,14):
    m=R[R[:,0]==k]
    if len(m): print('  partial %2d (%2d pitches): level %+.2f dB (sd %.2f), energy %+.2f dB, decay %+.2f %%'%(k,len(m),m[:,3].mean(),m[:,3].std(),m[:,4].mean(),m[:,2].mean()))
