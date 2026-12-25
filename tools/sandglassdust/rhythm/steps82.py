# preset 82 per 1/8 step: peak frequency of the measured |H| (1/12-octave smoothing, 4096 FFT averaged over the plateau) and peak gain
import numpy as np,sys; SR=44100
x=np.load('wn34.npy'); note=int(sys.argv[1]) if len(sys.argv)>1 else 82; y=np.load('lb_%s.npy'%(sys.argv[2] if len(sys.argv)>2 else 'p%d'%note))[:,0]
n=4096; f=np.fft.rfftfreq(n,1/SR); w=np.hanning(n); lf=np.log2(np.maximum(f,1)); grid=np.arange(np.log2(20),np.log2(16000),1/48)
out=[]
for k in range(78):
    a=int((2.0+k*0.375+0.015)*SR); b=int((2.0+(k+1)*0.375-0.005)*SR)
    if b>len(y): break
    C=np.zeros(n//2+1,complex); P=np.zeros(n//2+1)
    for i in range(a,b-n,256):
        X=np.fft.rfft(x[i:i+n]*w); Y=np.fft.rfft(y[i:i+n]*w); C+=Y*np.conj(X); P+=np.abs(X)**2
    H=np.abs(C/P)**2
    s=np.array([H[(lf>g-1/24)&(lf<g+1/24)].mean() if ((lf>g-1/24)&(lf<g+1/24)).any() else np.nan for g in grid])
    j=np.nanargmax(s); out.append((k,69+12*(grid[j]-np.log2(440)),10*np.log10(s[j])))
o=np.array(out); np.save('steps_%s.npy'%(sys.argv[2] if len(sys.argv)>2 else note),o)
print('P:',' '.join('%.0f'%p for p in o[:,1])); print('peak dB:',' '.join('%.0f'%g for g in o[:,2]))
print('P min %.1f max %.1f, peak gain dB p10/50/90 %s'%(o[:,1].min(),o[:,1].max(),np.round(np.percentile(o[:,2],[10,50,90]),1)))
