# Reaktor preset 82: per step, cutoff (peak) and peak gain and -3 dB bandwidth, against CompensatedSVF res 0.75 at the same cutoff (gain folded +5.91)
import numpy as np, svfresp as S, sys
SR=44100; x=np.load('wn34.npy'); y=np.load('lb_p82.npy')[:,0]
n=8192; f=np.fft.rfftfreq(n,1/SR); w=np.hanning(n)
def Hof(yy,xx,a,b):
    C=np.zeros(n//2+1,complex); P=np.zeros(n//2+1)
    for i in range(a,b-n+1,1024):
        X=np.fft.rfft(xx[i:i+n]*w); Y=np.fft.rfft(yy[i:i+n]*w); C+=Y*np.conj(X); P+=np.abs(X)**2
    return np.abs(C/P)
def peak(H):
    sm=np.convolve(H**2,np.ones(3)/3,'same'); band=(f>15)&(f<17000); j=np.flatnonzero(band)[np.argmax(sm[band])]
    pk=sm[j]; lo=j; hi=j
    while lo>1 and sm[lo]>pk/2: lo-=1
    while hi<len(sm)-1 and sm[hi]>pk/2: hi+=1
    return f[j],10*np.log10(pk),f[j]/max(f[hi]-f[lo],1e-9)
rows=[]
for k in range(78):
    a=int((2.0+k*0.375+0.015)*SR); b=int((2.0+(k+1)*0.375-0.005)*SR)
    if b>len(y): break
    fr,g,q=peak(Hof(y,x,a,b)); rows.append((69+12*np.log2(fr/440),g,q))
r=np.array(rows); o=np.argsort(r[:,0])
mod=[]
for P in (25,30,35,40,50,60,70,80,90):
    m=S.render(P,0.75,1,'gp'); Hm=Hof(m,S.noise,SR,4*SR); fr,g,q=peak(Hm); mod.append((P,69+12*np.log2(fr/440),g+5.91,q))
print('Reaktor steps sorted by cutoff: P / peak dB / Q(-3dB)'); print(' '.join('%.0f/%.1f/%.1f'%tuple(r[i]) for i in o))
print('model CompensatedSVF res .75 +5.91 dB: P set / P peak / peak dB / Q'); print(' '.join('%.0f/%.0f/%.1f/%.1f'%m_ for m_ in mod))
