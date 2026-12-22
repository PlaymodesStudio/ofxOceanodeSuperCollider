# Vibrato depth and rate of a PolyComb render: the frequency track of the strongest partial near a pitch (short windows),
# its swing in cents (p95-p5) and main rate, at chosen song times. Reaktor reference against a PolyCombBox render.
import sys,numpy as np
from wavio import read
from tracks import envval
def track(x,sr,t0,dur,lo,hi):
    N=4096; Z=1<<16; H=512; s=x[int(t0*sr):int((t0+dur)*sr)].sum(1); out=[]
    f=np.fft.rfftfreq(Z,1/sr); b=(f>440*2**((lo-69)/12))&(f<440*2**((hi-69)/12))
    for i in range(0,len(s)-N,H):
        X=np.abs(np.fft.rfft(s[i:i+N]*np.hanning(N),Z)); k=np.argmax(X[b]); out.append(69+12*np.log2(f[b][k]/440))
    return np.array(out),H/sr
def desc(v,hop):
    sw=(np.percentile(v,95)-np.percentile(v,5))*100; d=v-v.mean(); S=np.abs(np.fft.rfft(d*np.hanning(len(d)))); fr=np.fft.rfftfreq(len(d),hop); k=1+np.argmax(S[1:]); return sw,fr[k]
if __name__=='__main__':
    r,sr=read(sys.argv[1]); o,_=read(sys.argv[2]); trk=sys.argv[3]
    for a in sys.argv[4:]:
        t,p=a.split(':'); t=float(t); p=float(p)
        va=float(envval((trk,'Global Pitch:VibA / Reaktor 6'),np.array([t+1.5]))[0]); vf=float(envval((trk,'Global Pitch:VibF / Reaktor 6'),np.array([t+1.5]))[0]); dt=float(envval((trk,'Global Pitch:Detune / Reaktor 6'),np.array([t+1.5]))[0])
        R=desc(*track(r,sr,t-96+0.5,3.0,p-0.7,p+0.7)); O=desc(*track(o,sr,t-96,3.0,p-0.7,p+0.7))
        print('t %5.1f pitch %g | VibA %.2f VibF %.2f Detune %.2f | reaktor swing %4.0f cents at %.1f Hz | ours %4.0f cents at %.1f Hz'%(t,p,va,vf,dt,R[0],R[1],O[0],O[1]))
