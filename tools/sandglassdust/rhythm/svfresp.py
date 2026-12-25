# CompensatedSVF (type BP) third-octave response at Cutp P for several res values, against preset 82's measured step
import app,numpy as np,os,sys
from rlib import HERE,SR
import filtresp as F
noise=F.noise
def render(cp,res,typ=1,name='sv'):
    a=app.App(); sc=a.sc
    app.wavwrite(HERE+'/nrt/n_%s.wav'%name,np.stack([noise[:int(4*SR)]]*2,1)); sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/n_%s.wav'%name,0,0)
    sb=a.newbus(); sc.add(0.0,'/s_new','play2',1999,0,0,'out',sb,'buf',0)
    a.node('CompensatedSVF2',{'in':sb,'out':0},{'cutp':[cp,cp],'res':[res,res],'type':[typ,typ]})
    o=HERE+'/nrt/%s.wav'%name; sc.render(o,4.0,nch=2); y,_=__import__('wavio').read(o); os.remove(o); os.remove(HERE+'/nrt/n_%s.wav'%name); return y[:,0]
edges=[25*2**(k/3) for k in range(0,30)]
def third(y,x,a=SR,b=4*SR,n=4096):
    f=np.fft.rfftfreq(n,1/SR); w=np.hanning(n); C=np.zeros(n//2+1,complex); P=np.zeros(n//2+1)
    for i in range(a,b-n,512):
        X=np.fft.rfft(x[i:i+n]*w); Y=np.fft.rfft(y[i:i+n]*w); C+=Y*np.conj(X); P+=np.abs(X)**2
    H=np.abs(C/P); return np.array([20*np.log10(np.sqrt((H[(f>=lo)&(f<hi)]**2).mean())+1e-9) if ((f>=lo)&(f<hi)).any() else np.nan for lo,hi in zip(edges[:-1],edges[1:])])
if __name__=='__main__':
    cp=float(sys.argv[1])
    print('band Hz   '+' '.join('%6.0f'%e for e in edges[:-1]))
    for res in [float(r) for r in sys.argv[2:]]:
        print('res %.2f  '%res+' '.join('%6.1f'%v for v in third(render(cp,res),noise)))
