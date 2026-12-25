# cutoff track of a preset render at ~11.6 ms hop: log-frequency centre of the band where H is within 6 dB of its max
import numpy as np,sys; SR=44100
x=np.load('wn34.npy'); note=int(sys.argv[1]); t0=float(sys.argv[2]); t1=float(sys.argv[3])
y=np.load('lb_p%d.npy'%note)[:,0]
n=1024; hop=512; f=np.fft.rfftfreq(n,1/SR); w=np.hanning(n); band=(f>30)&(f<16000)
P=lambda h: 69+12*np.log2(h/440)
out=[]
for i in range(int(t0*SR),int(t1*SR),hop):
    X=np.abs(np.fft.rfft(x[i:i+n]*w))**2; Y=np.abs(np.fft.rfft(y[i:i+n]*w))**2
    Xs=np.convolve(X,np.ones(5)/5,'same'); Ys=np.convolve(Y,np.ones(5)/5,'same')
    h=10*np.log10(Ys[band]/Xs[band]+1e-20); fb=f[band]
    m=h>h.max()-6; c=np.exp(np.mean(np.log(fb[m])))
    out.append((i/SR,P(c),h.max()))
out=np.array(out); np.save('track_%d.npy'%note,out)
for k in range(0,len(out),int(sys.argv[4]) if len(sys.argv)>4 else 4): print('%.3f P%.1f'%(out[k,0],out[k,1]),end='  ' if (k//4)%8!=7 else '\n')
