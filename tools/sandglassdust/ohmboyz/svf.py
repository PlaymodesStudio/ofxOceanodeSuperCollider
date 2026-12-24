# python copies of the UGens' maths (ugens/OceanodePrimitives/CoreDSP.h), float64
import numpy as np
def csvf_ir(hz,res,n=4096,sr=44100.0,typ=2,x=None):
    """CompensatedSVF impulse response (or response to x); hz, res scalars or arrays"""
    if x is None: x=np.zeros(n); x[0]=1.0
    n=len(x); hz=np.broadcast_to(np.asarray(hz,float),(n,)); res=np.broadcast_to(np.asarray(res,float),(n,))
    y=np.zeros(n); prev=0.0; s1=0.0; s2=0.0
    for i in range(n):
        w=min(max(6.28318548*hz[i]/sr,0.0),1.89999998); d=max(.02,2.0*(1.0-res[i]))
        wd=((2.0+w)*(2.0-w)*d)/(2.0*((2.0-w)+w*d))
        fir=(x[i]+prev)*.25; prev=x[i]
        b=(fir-(s1*wd+s2))*w+s1; l=b*w+s2
        lp=l+s2; bp=b+b; hp=x[i]-(b*wd+lp); s1=b; s2=l
        y[i]=(hp,bp,lp)[typ]
    return y
def analog_lp(f,fc,Q): 
    w=f/fc; return 1.0/(1.0-w*w+1j*w/Q)
def zdf_lp(f,fc,Q,sr=44100.0):
    # trapezoidal (bilinear) SVF low pass
    g=np.tan(np.pi*fc/sr); z=np.exp(1j*2*np.pi*f/sr); s=(z-1)/(z+1)/g
    return 1.0/(s*s+s/Q+1.0)
