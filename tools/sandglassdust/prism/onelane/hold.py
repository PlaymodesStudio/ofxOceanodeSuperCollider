# Prism with the key held 2 s (dry state, 24 strikes 6 s apart): decay of each partial while held and after the release
from r_strikes import *
import partials, fitpart, json, sys
HOLD=2.0
out={}
for p in [int(a) for a in sys.argv[1:]]:
    path=W+'/nrt/h20_%d.wav'%p
    if os.path.exists(path): x=read(path)[0][L0:,0]
    else: x=strikes(p,ns=24,dur=HOLD,tag='h20_')
    S=np.array([x[k*PER:(k+1)*PER] for k in range(len(x)//PER)])
    f0=440*2**((p-69)/12); pk=partials.find(S,f0,nmax=16,thr=-60); rows=[]
    for fr,l in pk:
        bw=60.0 if fr<2.5*f0 else 100.0
        if fr<1.6*f0: bw=min(bw,0.5*f0)
        Z=fitpart.dem(S,fr,bw,T=5.5); P=(np.abs(Z)**2).mean(0); dB=10*np.log10(P+1e-30); t=np.arange(len(P))/SR
        a,b=int(0.15*SR),int((HOLD-0.05)*SR); sh,ih=np.polyfit(t[a:b],dB[a:b],1)
        a2=int((HOLD+0.05)*SR); lv=dB[a2]; st=np.argmax(dB[a2:]<max(lv-30,-110)); b2=a2+max(st,int(0.05*SR)); sr_,ir=np.polyfit(t[a2:b2],dB[a2:b2],1)
        rows.append(dict(freq=fr,ratio=fr/f0,hold_db_s=-sh,rel_db_s=-sr_,lev_015=float(dB[a]),lev_off=float(sh*HOLD+ih)))
    out[p]=rows
    print(p,' '.join('%.2f:%.1f/%.1f=%.3f'%(r['ratio'],r['hold_db_s'],r['rel_db_s'],r['hold_db_s']/r['rel_db_s']) for r in rows),flush=True)
    json.dump(out,open(W+'/tab/hold20_%s.json'%('_'.join(sys.argv[1:])),'w'),indent=1)
