import numpy as np
from fwd import *
from svf import *
def rbj_lp(f,fc,Q,sr=44100.0):
    w0=2*np.pi*fc/sr; al=np.sin(w0)/(2*Q); c=np.cos(w0); z=np.exp(-1j*2*np.pi*f/sr)
    b0=(1-c)/2; return (b0*(1+z)**2)/((1+al)-2*c*z+(1-al)*z*z)
def fitmag(a,fmax=12000,model=rbj_lp,fc0=None):
    """a = |H| normalised to its low-frequency gain; least squares in dB over 60..fmax"""
    m=(F>60)&(F<fmax); db=20*np.log10(a[m]); best=(1e9,0,0)
    j=a[F<20000].argmax(); f0=F[j] if fc0 is None else fc0
    for fc in np.geomspace(f0*0.9,f0*1.3,81):
        for Q in np.linspace(1.6,3.0,57):
            e=np.mean((db-20*np.log10(np.abs(model(F[m],fc,Q))))**2)
            if e<best[0]: best=(e,fc,Q)
    e,fc,Q=best
    for it in range(3):
        for fc2 in np.linspace(fc*0.99,fc*1.01,21):
            for Q2 in np.linspace(Q-0.03,Q+0.03,13):
                e2=np.mean((db-20*np.log10(np.abs(model(F[m],fc2,Q2))))**2)
                if e2<best[0]: best=(e2,fc2,Q2)
        e,fc,Q=best
    return fc,Q,np.sqrt(e)
if __name__=='__main__':
    ts,H=analyse('o_fwdL.wav')
    for i in (241,261,281,321,361,401,441,470,481):
        Hm=H[i,0]+H[i,1]; lo=np.abs(Hm[(F>40)&(F<90)]).mean(); a=np.abs(Hm)/lo
        fc,Q,e=fitmag(a)
        print('t %.2f  rbj fit fc %.1f Q %.3f rms %.3f dB (60 Hz..12 kHz)'%(ts[i],fc,Q,e))
        mod=rbj_lp(F,fc,Q)
        fs=[30,50,100,200,400,800,1200,1600,2000,3000,4000,5000,6000,8000,10000,12000,16000,20000]
        # phase: remove model and a pure delay estimated from the slope
        ph=np.unwrap(np.angle(Hm/mod)); m=(F>100)&(F<min(fc*2,10000)); p=np.polyfit(2*np.pi*F[m],ph[m],1); tau=-p[0]*SR
        print('     delay vs nominal 24806 samples: %+.3f samples; phase offset %.2f deg'%(tau-11.5e-3*SR+24806-24806,np.degrees(p[1])))
        print('     f:    '+' '.join('%6d'%f for f in fs)); 
        print('     dmag: '+' '.join('%6.2f'%(20*np.log10(a[np.argmin(abs(F-f))]/abs(mod[np.argmin(abs(F-f))]))) for f in fs))
        print('     dph:  '+' '.join('%6.1f'%np.degrees(ph[np.argmin(abs(F-f))]-(p[0]*2*np.pi*F[np.argmin(abs(F-f))]+p[1])) for f in fs))
