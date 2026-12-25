# LiveBuffer_espills (track 9's saved state) measured alone with VSTPlugin, transport at 80 BPM:
# needs lb_noise / lb_sweep / lb_note76 / lb_note3 from rk_lb.py (inputs tnoise.npy, tsweep.npy)
import numpy as np; SR=44100
x=np.load('tnoise.npy'); y=np.load('lb_noise.npy')
n=8192; f=np.fft.rfftfreq(n,1/SR); C=np.zeros(n//2+1,complex); P=np.zeros(n//2+1)
for i in range(SR,7*SR,n//2):
    X=np.fft.rfft(x[i:i+n]*np.hanning(n)); Y=np.fft.rfft(y[i:i+n,0]*np.hanning(n)); C+=Y*np.conj(X); P+=np.abs(X)**2
H=20*np.log10(np.abs(C/P))
print('no note held: transfer function (dB) at 20/50/100/400/1.6k/6.4k/15k/19k Hz:',' '.join('%.2f'%H[np.argmin(abs(f-fr))] for fr in (20,50,100,400,1600,6400,15000,19000)))
imp=y[int(9*SR)-200:int(9*SR)+3000,0]; k=np.argmax(abs(imp)); print('impulse: one sample, %.3f of the input, energy after it %.0f dB (no reverb, no repeat, no latency)'%(abs(imp[k])/0.5,10*np.log10((imp[k+2:]**2).sum()/(imp**2).sum()+1e-30)))
xs=np.load('tsweep.npy'); ys=np.load('lb_sweep.npy')[:,0]
print('sine 200 Hz level sweep (input dBFS: gain dB / 3rd harmonic dBc):',end=' ')
for i,L in enumerate([-40,-30,-20,-12,-6,-3,0,3]):
    a=int((i*1.5+0.5)*SR); b=a+int(0.4*SR); g=20*np.log10(np.sqrt((ys[a:b]**2).mean())/np.sqrt((xs[a:b]**2).mean()))
    Y=np.abs(np.fft.rfft(ys[a:b]*np.hanning(b-a))); ff=np.fft.rfftfreq(b-a,1/SR); h=20*np.log10(Y[np.argmin(abs(ff-600))]/Y[np.argmin(abs(ff-200))])
    print('%d: %.2f/%.0f'%(L,g,h),end='  ')
print()
for nm,lab in (('note76','note 76 held 1..7 s (the Filter instrument, notes 76-83)'),('note3','note 3 held 1..1.56 s (the track\'s own note)')):
    y=np.load('lb_%s.npy'%nm)[:,0]; n=2048; f=np.fft.rfftfreq(n,1/SR); row=[]
    for t in (0.5,1.25,2.0,3.0,4.0,5.0,6.0,6.75,7.25):
        i=int(t*SR); X=np.abs(np.fft.rfft(x[i:i+n]*np.hanning(n)))**2; Y=np.abs(np.fft.rfft(y[i:i+n]*np.hanning(n)))**2
        Hh=10*np.log10(Y/(X+1e-20)+1e-20); row.append('%.2fs: 1.6-3.2k %+.1f, 6.4-12.8k %+.1f'%(t,Hh[(f>=1600)&(f<3200)].mean(),Hh[(f>=6400)&(f<12800)].mean()))
    print(lab+':\n   '+' | '.join(row))
