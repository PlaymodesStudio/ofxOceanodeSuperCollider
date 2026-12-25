# fit CompensatedSVF (BP) res + gain to the Reaktor preset-82 steps (third-octave |H|, all steps whose peak is above P 50)
import numpy as np, svfresp as S
SR=44100; x=np.load('wn34.npy'); y=np.load('lb_p82.npy')[:,0]; st=np.load('steps_82.npy')
E=S.edges; fc=np.sqrt(np.array(E[:-1])*np.array(E[1:]))
def third_step(k):
    a=int((2.0+k*0.375+0.015)*SR); b=int((2.0+(k+1)*0.375-0.005)*SR)
    return S.third(y,x,a,b)
sel=[int(k) for k,p,g in st if p>50 and p<92]
R={k:third_step(k) for k in sel}
best=None
for res in (0.72,0.75,0.78,0.80,0.82,0.85):
    errs=[]; gains=[]
    for k in sel[:10]:
        p=st[k,1]; m=S.render(p,res,1,'fit%d'%k)
        h=S.third(m,S.noise)
        ok=(fc>60)&(fc<5000)&~np.isnan(R[k])&~np.isnan(h)
        g=np.mean(R[k][ok]-h[ok]); errs.append(np.sqrt(np.mean((R[k][ok]-h[ok]-g)**2))); gains.append(g)
    e=np.mean(errs); print('res %.2f  rms shape error %.2f dB  gain %+.2f dB (sd %.2f)'%(res,e,np.mean(gains),np.std(gains)),flush=True)
    if best is None or e<best[0]: best=(e,res,np.mean(gains))
e,res,g=best
# residual by band above 5 kHz with the best: extra HF loss of the Reaktor filter
ex=[]
for k in sel[:10]:
    m=S.render(st[k,1],res,1,'fx%d'%k); h=S.third(m,S.noise); ex.append(R[k]-h-g)
ex=np.nanmedian(np.array(ex),0)
print('best res %.2f gain %+.2f dB; Reaktor minus model per band (dB):'%(res,g)); print(' '.join('%.0f:%.1f'%(f,v) for f,v in zip(fc,ex)))
