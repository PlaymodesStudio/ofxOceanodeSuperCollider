# What the resonators' 1/30 s retuning lag costs: 48 strikes of pitch P, each on a voice that last played P +- 12 (the burst starts
# while the voice glides), against the same strikes on voices that last played P (tab/o<P>.json).
from onelane import *
from r_strikes import NS,PER,L0,D
import fitpart,json,wf
P=int(sys.argv[1]) if len(sys.argv)>1 else 61
PRE=sys.argv[2].split(',') if len(sys.argv)>2 and sys.argv[2]!='-' else None
J=int(sys.argv[3]) if len(sys.argv)>3 else 12
DL=float(sys.argv[4]) if len(sys.argv)>4 else 0.0
seq=[]; k=0
while len([x for x in seq if x==P])<NS:
    seq.append(P if (k//6)%2==0 else (P-J if (k//12)%2==0 else P+J)); k+=1
g=G(seed=7); o=OneLane(g,stage='dry',exc_delay=DL)
o.events([((L0+i*PER)/SR,D,p,1.0) for i,p in enumerate(seq)],pretune=0.1 if PRE else None,prewhich=tuple(PRE or ()))
y=g.render(W+'/nrt/lagall.wav',(L0+len(seq)*PER)/SR,nch=2)
segs=[y[L0+i*PER:L0+(i+1)*PER] for i,p in enumerate(seq) if p==P]
wf.write(W+'/nrt/lag%d.wav'%P,np.concatenate([np.zeros((L0,2))]+segs)); os.remove(W+'/nrt/lagall.wav')
rows=fitpart.analyse(P,'lag',verbose=False,nmax=20); json.dump(rows,open(W+'/tab/lag%d.json'%P,'w'),indent=1)
a={round(r['ratio'],1):r for r in json.load(open(W+'/tab/o%d.json'%P))}
for r in rows[:10]:
    b=a.get(round(r['ratio'],1))
    if b: print('partial ratio %.2f: level at note-off retuned - same pitch %+.2f dB, energy %+.2f dB, coherent %.2f / %.2f'%(r['ratio'],r['power_off_db']-b['power_off_db'],r['energy_db']-b['energy_db'],r['coherent'],b['coherent']))
