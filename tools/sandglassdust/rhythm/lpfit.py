# Filter4Pole (low-pass) fitted to the extra top roll-off of Reaktor's band-pass (Reaktor minus CompensatedSVF, per third octave)
import app,numpy as np,os, svfresp as S
from rlib import HERE,SR
T={4525:-1.1,5702:-2.6,7184:-6.2,9051:-12.1,11404:-20.9,14368:-33.1,18102:-47.7, 2851:-0.2, 1796:-0.1, 898:0.5}
E=S.edges; fc=np.sqrt(np.array(E[:-1])*np.array(E[1:]))
def render(cp,q,name='lp'):
    a=app.App(); sc=a.sc
    app.wavwrite(HERE+'/nrt/n_%s.wav'%name,np.stack([S.noise[:int(4*SR)]]*2,1)); sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/n_%s.wav'%name,0,0)
    sb=a.newbus(); sc.add(0.0,'/s_new','play2',1999,0,0,'out',sb,'buf',0)
    a.node('Filter4Pole2',{'in':sb,'out':0},{'cutp':[cp,cp],'q':[q,q],'type':[0,0],'mix':[1,1],'fm_in':[0,0]})
    o=HERE+'/nrt/%s.wav'%name; sc.render(o,4.0,nch=2); y,_=__import__('wavio').read(o); os.remove(o); os.remove(HERE+'/nrt/n_%s.wav'%name); return y[:,0]
best=None
for cp in np.arange(112,121,1.0):
    for q in (0.6,0.8,1.0,1.2,1.4,1.7,2.0):
        h=S.third(render(cp,q),S.noise)
        e=np.sqrt(np.mean([(h[np.argmin(abs(fc-f))]-v)**2*(2 if f<12000 else 1) for f,v in T.items()]))
        if best is None or e<best[0]: best=(e,cp,q,h)
e,cp,q,h=best; print('best Cutp %.1f (%.0f Hz) q %.2f, rms error %.2f dB'%(cp,440*2**((cp-69)/12),q,e))
print(' '.join('%d: target %.1f got %.1f |'%(f,v,h[np.argmin(abs(fc-f))]) for f,v in sorted(T.items())))
