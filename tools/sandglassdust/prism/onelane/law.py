# Prism's voice as laws of pitch, from 48 strikes at each of 30..102 (tab/s<p>.json) and the held-key renders (tab/hold20_*.json)
import json,glob,numpy as np,os
W=os.path.dirname(os.path.abspath(__file__))
PS=sorted(int(os.path.basename(f)[1:-5]) for f in glob.glob(W+'/tab/s[0-9]*.json'))
T={p:json.load(open(W+'/tab/s%d.json'%p)) for p in PS}
# nominal ratios of partials 1..13 from the pitches where all are clean (48..78)
cand=[p for p in PS if 48<=p<=78]
NOM=[1.0,2.0,3.0,4.002,5.017,6.08,7.266,8.693,10.462,12.542,14.692,16.552,17.843]
def match(p):
    f0=T[p][0]['freq']; out={}
    for r in T[p]:
        k=int(np.argmin([abs(r['freq']/f0-n)/n for n in NOM]))
        if abs(r['freq']/f0-NOM[k])/NOM[k]<0.006 and k not in out: out[k]=r
    return out
M={p:match(p) for p in PS}
ratios=[float(np.median([M[p][k]['freq']/M[p][0]['freq'] for p in cand if k in M[p]])) for k in range(13)]
# tuning of the fundamental (cents from equal temperament)
cents=np.array([1200*np.log2(M[p][0]['freq']/(440*2**((p-69)/12))) for p in PS])
cst=np.polyfit(PS,cents,3)
# release decay: log rate = a + b k + c (p-61), all partials 1..13 at all pitches
X=[];Y=[]
for p in PS:
    for k,r in M[p].items(): X.append([1,k,p-61]); Y.append(np.log(r['decay_db_s']))
a,b,c=np.linalg.lstsq(np.array(X),np.array(Y),rcond=None)[0]; res=np.array(Y)-np.array(X)@[a,b,c]
print('ratios',np.round(ratios,4))
print('cents of the fundamental: %s  fit residual rms %.2f cents (cubic)'%(np.round(cents,2),np.sqrt(np.mean((np.polyval(cst,PS)-cents)**2))))
print('release decay: rate1(61) %.3f dB/s, x%.4f per partial, x%.4f per semitone; residual rms %.2f %% (max %.1f %%)'%(np.exp(a),np.exp(b),np.exp(c),100*np.sqrt(np.mean(res**2)),100*np.abs(res).max()))
# held key: hold rate / release rate
H={}
for f in glob.glob(W+'/tab/hold20_*.json'): H.update({int(k):v for k,v in json.load(open(f)).items()})
hr=[r['hold_db_s']/r['rel_db_s'] for p,rows in H.items() for r in rows[:13] if r['ratio']<18]
print('hold / release decay rate: mean %.4f sd %.4f over %d partials at pitches %s'%(np.mean(hr),np.std(hr),len(hr),sorted(H)))
# level at the note-off per partial: cubic in pitch where measured
lev=[];span=[]
for k in range(13):
    ps=[p for p in PS if k in M[p]]; y=[M[p][k]['power_off_db'] for p in ps]
    deg=3 if len(ps)>=8 else (2 if len(ps)>=5 else 1)
    co=np.polyfit(ps,y,deg); r=np.array(y)-np.polyval(co,ps)
    lev.append([float(x) for x in np.concatenate([np.zeros(3-deg),co])]); span.append((min(ps),max(ps)))
    print('partial %2d: measured at %d pitches %d..%d, cubic fit residual rms %.2f dB (max %.2f)'%(k+1,len(ps),min(ps),max(ps),np.sqrt(np.mean(r**2)),np.abs(r).max()))
json.dump(dict(pitches=PS,ratios=ratios,cents_poly=[float(x) for x in cst],rate1_61=float(np.exp(a)),k_partial=float(np.exp(b)),k_semitone=float(np.exp(c)),
               hold=float(np.mean(hr)),level_poly=lev,level_span=span),open(W+'/prism_law.json','w'),indent=1)
