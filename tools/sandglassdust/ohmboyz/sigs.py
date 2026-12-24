# test signals (stereo, 44.1 kHz float)
import numpy as np,wf
SR=44100
def pink(n,rng):
    X=np.fft.rfft(rng.standard_normal(n)); f=np.fft.rfftfreq(n,1/SR); f[0]=f[1]; X/=np.sqrt(f); X[f<20]=0
    x=np.fft.irfft(X,n); return x/np.sqrt((x**2).mean())
def noise(path='p_noise.wav',dur=64,db=-26.0,seed=7):
    rng=np.random.default_rng(seed); n=SR*dur; x=np.stack([pink(n,rng),pink(n,rng)],1)*10**(db/20)
    wf.write(path,x); return x
def bursts(path='p_bursts.wav',dur=64,db=-20.0,seed=9):
    """pink noise bursts of 150 ms every 1.37 s (never digital silence: floor at -160 dB), alternating L, R, both"""
    rng=np.random.default_rng(seed); n=SR*dur; x=rng.standard_normal((n,2))*1e-8; p=pink(n,rng)*10**(db/20); k=0; t=1.0
    while t<dur-1:
        a=int(t*SR); m=int(0.15*SR); w=np.hanning(m*2)[:m]**0.25*np.hanning(m*2)[m:]**0.25
        for c in ((0,),(1,),(0,1))[k%3]: x[a:a+m,c]+=p[a:a+m]*w
        t+=1.37; k+=1
    wf.write(path,x); return x
def sines(path='p_sines.wav',seed=3):
    """steady sines at four levels (-40, -20, -6, 0 dBFS peak), 220 / 880 / 3520 Hz, 6 s each with 2 s gaps (floor, not silence)"""
    rng=np.random.default_rng(seed); segs=[]
    for f in (220.0,880.0,3520.0):
        for db in (-40,-20,-6,0):
            n=int(6*SR); t=np.arange(n)/SR; s=np.sin(2*np.pi*f*t)*10**(db/20); e=np.minimum(1,np.minimum(t,6-t)/0.02); segs.append(s*e); segs.append(np.zeros(2*SR))
    x=np.concatenate(segs); x=np.stack([x,x],1)+rng.standard_normal((len(x),2))*1e-8; wf.write(path,x); return x
def sat(path='p_sat.wav'):
    """110 Hz bursts of 0.3 s, L = R = amp / 2, amp (of the sum) rising from 0.05 to 3: the limiter in the delay"""
    amps=[0.05,0.1,0.25,0.5,0.75,1.0,1.25,1.5,2.0,3.0]; n=SR*32; x=np.random.default_rng(2).standard_normal((n,2))*1e-8
    for k,a in enumerate(amps):
        s=int((21.0+0.7*k)*SR); m=int(0.3*SR); t=np.arange(m)/SR; e=np.minimum(1,np.minimum(t,0.3-t)/0.03); sig=a*np.sin(2*np.pi*110*t)*e
        x[s:s+m,0]+=sig/2; x[s:s+m,1]+=sig/2
    wf.write(path,x); return x
def lim(path='p_lim.wav'):
    """110 Hz on L alone at 0.5 .. 2.0, with 173 Hz at 0.1 on R: the limiter of each input channel, and whether the output is limited"""
    n=SR*40; x=np.random.default_rng(2).standard_normal((n,2))*1e-8
    for k,a in enumerate([0.5,0.9,1.0,1.1,1.25,1.5,2.0]):
        s=int((20+2.0*k)*SR); m=int(1.5*SR); tt=np.arange(m)/SR; e=np.minimum(1,np.minimum(tt,1.5-tt)/0.05)
        x[s:s+m,0]+=a*np.sin(2*np.pi*110*tt)*e; x[s:s+m,1]+=0.1*np.sin(2*np.pi*173*tt)*e
    wf.write(path,x); wf.write(path.replace('.wav','_q.wav'),x*0.25); return x
if __name__=='__main__':
    noise(); bursts(); sines(); sat(); lim()
