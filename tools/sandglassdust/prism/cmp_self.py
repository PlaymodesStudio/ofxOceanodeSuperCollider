# The comparison's own noise floor: Prism against Prism (runs 1..48 against runs 49..96 of the same render), same features as cmp_runs.py
import numpy as np
from cmp_runs import *
for kind in ('A','B'):
    for tag,rp,name in (('runs8%s_dry',RP8,'dry'),('runs9%s_sav',RP9,'with reverb')):
        T=table(W+'/nrt/'+tag%kind+'.wav',NR8,rp); A,B=T[:48],T[48:]; keys=list(A[0].keys()); out=[]
        for k in keys:
            a=np.array([r[k] for r in A]); b=np.array([r[k] for r in B]); se=np.sqrt(a.var(ddof=1)/48+b.var(ddof=1)/48); out.append((k,b.mean()-a.mean(),(b.mean()-a.mean())/(se+1e-12)))
        d=np.array([o[1] for o in out if not o[0].startswith('corr') and o[0]!='L-R dB' and abs(o[1])>0]); z=np.array([o[2] for o in out if abs(o[1])>0])
        print('run %s %s: Prism half 2 - half 1: level features mean |diff| %.2f dB, max %.2f dB (%s); |z| mean %.1f, max %.1f'%(kind,name,np.abs(d).mean(),np.abs(d).max(),max(out,key=lambda o:abs(o[1]) if not o[0].startswith('corr') else 0)[0],np.abs(z).mean(),np.abs(z).max()))
        print('     rms L %+.2f, band 250 %+.2f, band 500 %+.2f, band 2000 %+.2f, env 1.0-1.5 %+.2f, env 3-4 %+.2f'%tuple(dict((o[0],o[1]) for o in out)[k] for k in ('rms L','band 250','band 500','band 2000','env 1.00-1.50','env 3.00-4.00')))
