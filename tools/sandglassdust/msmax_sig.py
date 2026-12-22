# Test signal for the MSMAX study: one stereo float wav + a table of its sections (name, start s, length s, info).
import numpy as np,json,os,sys
SR=44100
HERE='/private/tmp/claude-501/s/082639364471/scratchpad/sgd'
def build():
    parts=[];sec=[];t=[0.0]
    def add(name,x,info=None):
        x=np.asarray(x,float)
        if x.ndim==1: x=np.stack([x,x],1)
        gap=np.zeros((int(0.3*SR),2)); sec.append((name,t[0],len(x)/SR,info)); parts.extend([x,gap]); t[0]+=(len(x)+len(gap))/SR
    def sine(f,db,dur): n=int(dur*SR); return 10**(db/20)*np.sin(2*np.pi*f*np.arange(n)/SR)
    imp=np.zeros(int(0.2*SR)); imp[100]=0.01; add('impulse',imp)
    for f in (1000,80,6000):
        lv=list(range(-60,13,4)); add('static%d'%f,np.concatenate([sine(f,l,0.6) for l in lv]),lv)
    add('step',np.concatenate([sine(1000,-30,1.0),sine(1000,-6,1.0),sine(1000,-30,1.5)]))
    add('stephot',np.concatenate([sine(1000,-30,1.0),sine(1000,6,1.0),sine(1000,-30,1.5)]))
    rng=np.random.default_rng(1)
    for db in (-50,-26,-12):
        n=rng.standard_normal(int(3*SR)); n*=10**(db/20)/np.sqrt((n**2).mean()); add('noise%d'%db,n,db)
    s=sine(1000,-12,1.0); z=np.zeros_like(s)
    add('Lonly',np.stack([s,z],1)); add('Ronly',np.stack([z,s],1)); add('side',np.stack([s,-s],1))
    s=sine(1000,0,1.0); z=np.zeros_like(s)
    add('LonlyHot',np.stack([s,z],1)); add('sideHot',np.stack([s,-s],1))
    add('twotone',sine(80,-6,1.5)+sine(3000,-26,1.5))            # multiband? does the loud low tone duck the quiet high one
    add('twotoneB',sine(3000,-6,1.5)+sine(80,-26,1.5))
    d=np.load(HERE+'/nrt/trk.npy')[int(3.0*SR):int(9.0*SR)]; d=np.stack([d[:,0],d[:,0]],1)
    for g in (0.5,1.0,2.0,4.0): add('drums%g'%g,d*g,g)
    return np.concatenate(parts),sec
if __name__=='__main__':
    sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
    x,sec=build()
    import struct
    def wavwrite(path,x):
        x=np.asarray(x,'<f4'); h=struct.pack('<4sI4s4sIHHIIHH4sI',b'RIFF',36+x.nbytes,b'WAVE',b'fmt ',16,3,x.shape[1],SR,SR*4*x.shape[1],4*x.shape[1],32,b'data',x.nbytes)
        open(path,'wb').write(h+x.tobytes())
    wavwrite(HERE+'/msmax_in.wav',x); json.dump(sec,open(HERE+'/msmax_sec.json','w')); print(len(x)/SR,'s',len(sec),'sections')
