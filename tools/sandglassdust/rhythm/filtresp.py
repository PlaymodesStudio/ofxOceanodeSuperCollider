# today's BandpassFilter (Q 0.65): magnitude response at several cutoffs, and how fast a cutoff jump takes effect
# by audio cable (the app's stepper) and by a plain parameter change (control path, OceanodeParameterLag 1/30 s)
import app,numpy as np,os
from rlib import HERE,SR,LEAD,load
rng=np.random.default_rng(5); N=int(12*SR); noise=(0.1*rng.standard_normal(N)).astype(np.float32)
def render(cut_kr=None,cut_ar=None,dur=12.0,name='fr'):
    a=app.App(); sc=a.sc
    app.wavwrite(HERE+'/nrt/n_%s.wav'%name,np.stack([noise[:int(dur*SR)]]*2,1)); sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/n_%s.wav'%name,0,0)
    sb=a.newbus(); sc.add(0.0,'/s_new','play2',1999,0,0,'out',sb,'buf',0)
    n=a.node('BandpassFilter2',{'in':sb,'out':0},{'cutp':[cut_kr[0][1]]*2 if cut_kr else [70,70],'q':[0.65,0.65],'amp':[1,1],'levels':[1,1]})
    if cut_kr:
        for t,v in cut_kr[1:]: sc.add(t,'/n_setn',n,'cutp',2,float(v),float(v))
    if cut_ar is not None:
        app.wavwrite(HERE+'/nrt/c_%s.wav'%name,np.stack([cut_ar]*2,1)); sc.add(0.0,'/b_allocRead',1,HERE+'/nrt/c_%s.wav'%name,0,0)
        cb=a.newbus(); sc.add(0.0,'/s_new','play2',1998,0,0,'out',cb,'buf',1); a.cable(n,'cutp',cb,2)
    o=HERE+'/nrt/%s.wav'%name; sc.render(o,dur,nch=2); y,_=__import__('wavio').read(o); os.remove(o)
    for f in ('n_%s.wav'%name,'c_%s.wav'%name):
        if os.path.exists(HERE+'/nrt/'+f): os.remove(HERE+'/nrt/'+f)
    return y[:,0]
def H(y,x,i0,i1,n=8192):
    P=np.zeros(n//2+1); C=np.zeros(n//2+1,complex)
    for i in range(i0,i1-n,n//2):
        X=np.fft.rfft(x[i:i+n]*np.hanning(n)); Y=np.fft.rfft(y[i:i+n]*np.hanning(n)); C+=Y*np.conj(X); P+=np.abs(X)**2
    return np.fft.rfftfreq(n,1/SR),20*np.log10(np.abs(C/P)+1e-12)
if __name__=='__main__':
    FR=[30,48,60,100,200,400,800,1600,3200,6400,10000]
    print('BandpassFilter Q 0.65, magnitude (dB) at   '+' '.join('%6d'%f for f in FR)+'   (48 Hz = the kick body, measured)')
    for cp in (30,45,60,70,80,100,120):
        y=render(cut_kr=[(0,cp)],dur=4.0,name='m%d'%cp); f,h=H(y,noise,SR,4*SR)
        print('  Cutp %3d (%5.0f Hz)                    '%(cp,440*2**((cp-69)/12))+' '.join('%6.1f'%h[np.argmin(abs(f-fr))] for fr in FR))
    # cutoff jump 100 -> 40 at 2.0 s: level in the 40-pitch band (82 Hz) over time, 1 ms steps
    step=np.where(np.arange(int(4*SR))<2*SR,100.0,40.0).astype(np.float32)
    ya=render(cut_ar=step,dur=4.0,name='sa'); yk=render(cut_kr=[(0,100),(2.0,40)],dur=4.0,name='sk')
    # instantaneous centre frequency estimate: zero-crossing rate of the output in 2 ms windows, and level
    def track(y):
        out=[]
        for ms in [-5,0,1,2,3,5,8,10,15,20,30,40,60,80,120]:
            i=int((2.0+ms/1000)*SR); w=y[i:i+int(0.010*SR)]
            zc=np.count_nonzero(np.diff(np.signbit(w)))/2/0.010
            out.append((ms,zc,20*np.log10(np.sqrt((w**2).mean())+1e-12)))
        return out
    ta=track(ya); tk=track(yk)
    print('cutoff jump Cutp 100 -> 40 (2637 Hz -> 82 Hz) at t=0, output zero-crossing frequency (Hz) in the next 10 ms:')
    print('   t(ms)          '+' '.join('%6d'%m for m,_,_ in ta))
    print('   audio cable    '+' '.join('%6.0f'%z for _,z,_ in ta))
    print('   control param  '+' '.join('%6.0f'%z for _,z,_ in tk))
    # time for the control path to reach within 1 semitone: invert the low-frequency share
    np.save('step_ar.npy',ya.astype(np.float32)); np.save('step_kr.npy',yk.astype(np.float32))
