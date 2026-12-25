from r_strikes import *
import partials
for p in (30,36,42,48,54,61,67,76,84,90,96,102):
    S=partials.load(p)[:48]
    f0=440*2**((p-69)/12)
    # the fundamental's mean power (demodulated narrow enough to separate it, wide enough for time) and the whole signal's
    from het import demod
    bw=min(0.9*f0,400.0)
    E=np.mean([np.abs(demod(np.concatenate([np.zeros(4410),s[:int(0.3*SR)]]),f0,bw)[4410:])**2 for s in S],0)
    W_=np.mean([s[:int(0.3*SR)]**2 for s in S],0); W_=np.convolve(W_,np.ones(44)/44,'same')
    def times(e,ref_t=0.085):
        ref=e[int(ref_t*SR)]; c=[np.argmax(e>=ref*q)/SR*1000 for q in (0.1,0.5,0.9)]; return c
    print('pitch %3d  fundamental (bw %.0f Hz): 10/50/90 %% of its 85 ms power at %s ms;  whole signal %s ms'%(p,bw,np.round(times(E),1),np.round(times(W_),1)))
