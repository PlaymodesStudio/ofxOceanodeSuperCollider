# MASS post filter over time: Reaktor's LFOs move the cutoff, so compare the spread (min / median / max over 1 s windows)
# of each band's level, Reaktor reference against several PolyCombBox renders, at one Cut value.
import json,sys,io,contextlib,numpy as np,massfit
from pccmp import *
E_=[45,90,180,360,720,1500,3000,6000,12000]
def stat(x):
    rows=[]
    for i in range(0,len(x)-SR,SR//2):
        seg=x[i:i+SR]*np.hanning(SR); X=np.abs(np.fft.rfft(seg))**2; f=np.fft.rfftfreq(SR,1/SR)
        rows.append([10*np.log10(X[(f>=a)&(f<b)].sum()/SR+1e-30) for a,b in zip(E_[:-1],E_[1:])])
    return np.array(rows)
def show(tag,r): print('%-10s min %s\n%-10s med %s\n%-10s max %s'%(tag,' '.join('%5.0f'%v for v in r.min(0)),'',' '.join('%5.0f'%v for v in np.median(r,0)),'',' '.join('%5.0f'%v for v in r.max(0))))
if __name__=='__main__':
    over=json.loads(sys.argv[1]); n=int(sys.argv[3]) if len(sys.argv)>3 else 3
    for cut in [float(c) for c in sys.argv[2].split(',')]:
        reff={0.0:'nrt/c15s.wav',0.3:'nrt/c15s_03.wav',0.6:'nrt/c15s_06.wav',1.0:'nrt/c15s_10.wav'}[cut]
        ref,_=read(reff); print('cut',cut,'bands',E_); show('reaktor',stat(ref[int(4.5*SR):int(19*SR),0]))
        rows=[]
        for k in range(n):
            with contextlib.redirect_stdout(io.StringIO()): w=massfit.run(over,cut,'ms')
            y,_=read(str(w)); rows.append(stat(y[int(4*SR):int(12.5*SR),0]))
        show('polycomb',np.concatenate(rows))
