# Analysis of a render of msmax_in.wav (Reaktor's MSMAX or the SynthDef): static curves, timing, M/S, bands, drums.
import sys,json,numpy as np
from wavio import read
SR=44100; HERE='/private/tmp/claude-501/s/082639364471/scratchpad/sgd'; LEAD=0.5
def db(v): return 20*np.log10(np.maximum(np.abs(v),1e-9))
def rms(x): return np.sqrt((np.asarray(x,float)**2).mean(0))
def load(name,lat=0):
    y,_=read(HERE+'/'+name); return y[int(LEAD*SR)+lat:]
def sect(x,sec,name):
    for n,t,d,info in sec:
        if n==name: return x[int(t*SR):int((t+d)*SR)],info
def tone(x,f):   # amplitude of the component at f (rms*sqrt2 of projection)
    n=len(x); t=np.arange(n)/SR; w=np.hanning(n); return 2*abs((x*w*np.exp(-2j*np.pi*f*t)).sum())/w.sum()
def bands(x):
    X=np.abs(np.fft.rfft(x*np.hanning(len(x))))**2; f=np.fft.rfftfreq(len(x),1/SR); e=[20,60,120,250,500,1000,2000,4000,8000,16000,22050]
    return np.array([10*np.log10(X[(f>=a)&(f<b)].sum()+1e-20) for a,b in zip(e[:-1],e[1:])])
def report(name,lat=0,verbose=True):
    x,_=read(HERE+'/msmax_in.wav'); sec=json.load(open(HERE+'/msmax_sec.json')); y=load(name,lat); out={}
    a,_=sect(x,sec,'impulse'); b,_=sect(y,sec,'impulse'); out['imp']=(int(np.abs(b[:,0]).argmax()-np.abs(a[:,0]).argmax()),float(np.abs(b[:,0]).max()/0.01))
    for f in (1000,80,6000):
        a,lv=sect(x,sec,'static%d'%f); b,_=sect(y,sec,'static%d'%f); n=int(0.6*SR); row=[]
        for k,l in enumerate(lv):
            s=b[k*n+int(0.35*n):(k+1)*n-200,0]; row.append((l,db(tone(s,f)),db(np.abs(s).max()),db(rms(s)*np.sqrt(2))))
        out['static%d'%f]=row
    for nm in ('step','stephot'):
        b,_=sect(y,sec,nm); e=np.abs(b[:,0]); w=int(0.002*SR); env=np.array([e[i:i+w].max() for i in range(0,len(e)-w,w)]); out[nm]=db(env)
    for d in (-50,-26,-12):
        a,_=sect(x,sec,'noise%d'%d); b,_=sect(y,sec,'noise%d'%d); out['noise%d'%d]=(bands(b[:,0])-bands(a[:,0]),db(rms(b[:,0]))-db(rms(a[:,0])))
    for nm in ('Lonly','Ronly','side','LonlyHot','sideHot'):
        b,_=sect(y,sec,nm); s=b[int(0.4*SR):-200]; out[nm]=(db(tone(s[:,0],1000)),db(tone(s[:,1],1000)),float(np.sign((s[:,0]*s[:,1]).sum())))
    for nm,fa,fb in (('twotone',80,3000),('twotoneB',3000,80)):
        b,_=sect(y,sec,nm); s=b[int(0.6*SR):-200,0]; out[nm]=(db(tone(s,fa)),db(tone(s,fb)))
    for g in (0.5,1.0,2.0,4.0):
        a,_=sect(x,sec,'drums%g'%g); b,_=sect(y,sec,'drums%g'%g); out['drums%g'%g]=(db(rms(a[:,0])),db(rms(b[:,0])),db(np.abs(b).max()),bands(b[:,0])-bands(a[:,0]))
    if verbose:
        print('impulse: latency %d samples, gain %.3f'%out['imp'])
        for f in (1000,80,6000):
            print('static %5d Hz  in dB -> out fundamental dB / peak dB'%f); print('   '+' '.join('%d:%.1f/%.1f'%(l,a,p) for l,a,p,r in out['static%d'%f]))
        for nm in ('step','stephot'):
            e=out[nm]; i1=int(1.0/0.002); i2=int(2.0/0.002)
            print(nm,'env dB (2 ms): before %.1f | after up-step %s | end of loud %.1f | after down-step %s | end %.1f'%(e[i1-5],np.round(e[i1:i1+12],1),e[i2-5],np.round(e[i2:i2+400:25],1),e[-5]))
        for d in (-50,-26,-12): print('noise %d dB: gain %.1f dB, bands out-in %s'%(d,out['noise%d'%d][1],np.round(out['noise%d'%d][0],1)))
        for nm in ('Lonly','Ronly','side','LonlyHot','sideHot'): print('%-9s outL %.1f dB outR %.1f dB polarity %+d'%((nm,)+out[nm]))
        print('two tones: 80 Hz -6 & 3 kHz -26 -> %.1f / %.1f ; 3 kHz -6 & 80 Hz -26 -> %.1f / %.1f'%(out['twotone']+out['twotoneB']))
        for g in (0.5,1.0,2.0,4.0): o=out['drums%g'%g]; print('drums x%g: in rms %.1f out rms %.1f peak %.1f | bands out-in %s'%(g,o[0],o[1],o[2],np.round(o[3],1)))
    return out,x,y,sec
if __name__=='__main__': report(sys.argv[1] if len(sys.argv)>1 else 'msmax_rk.wav',int(sys.argv[2]) if len(sys.argv)>2 else 0)
