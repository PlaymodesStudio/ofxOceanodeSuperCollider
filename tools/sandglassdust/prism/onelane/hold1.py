# Held 2 s: the one-lane design against Prism (tab/hold20_*.json): decay while held, after the release, level at 0.15 s and at the note-off
import m1_strikes, partials, fitpart, json, sys, glob
import numpy as np
from r_strikes import PER,L0,SR
HOLD=2.0
P=json.load(open(glob.glob(m1_strikes.W+'/tab/hold20_*.json')[0]))
for p in [int(a) for a in sys.argv[1:]]:
    m1_strikes.run(p,'oh20_',ns=24,dur=HOLD)
    x=partials.read(m1_strikes.W+'/nrt/oh20_%d.wav'%p)[0][L0:,0]; S=np.array([x[k*PER:(k+1)*PER] for k in range(len(x)//PER)])
    out=[]
    for r in P[str(p)][:8]:
        fr=r['freq']; bw=60.0 if fr<2.5*fr/r['ratio'] else 100.0
        if r['ratio']<1.6: bw=min(bw,0.5*fr)
        Z=fitpart.dem(S,fr,bw,T=5.5); Pw=(np.abs(Z)**2).mean(0); dB=10*np.log10(Pw+1e-30); t=np.arange(len(Pw))/SR
        a,b=int(0.15*SR),int((HOLD-0.05)*SR); sh,ih=np.polyfit(t[a:b],dB[a:b],1)
        a2=int((HOLD+0.05)*SR); lv=dB[a2]; st=np.argmax(dB[a2:]<max(lv-30,-110)); b2=a2+max(st,int(0.05*SR)); sr_,ir=np.polyfit(t[a2:b2],dB[a2:b2],1)
        out.append((r['ratio'],-sh,r['hold_db_s'],-sr_,r['rel_db_s'],dB[a]-r['lev_015'],sh*HOLD+ih-r['lev_off']))
    o=np.array(out)
    print('pitch %d, partials 1..%d: hold dB/s graph/Prism %s | release %s | level at 0.15 s graph-Prism %s dB | at the note-off %s dB'%(p,len(o),
        ' '.join('%.1f/%.1f'%(a,b) for a,b in o[:,1:3]),' '.join('%.0f/%.0f'%(a,b) for a,b in o[:,3:5]),np.round(o[:,5],1),np.round(o[:,6],1)),flush=True)
