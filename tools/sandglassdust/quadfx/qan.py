import numpy as np,sys,os; sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from wavio import read
SR=44100
def an(path,lead=0.5):
    y,_=read(path); y=y[int(lead*SR):]
    db=lambda v:20*np.log10(np.abs(v)+1e-9)
    print(path, 'peak',np.round(db(np.abs(y).max(0)),1))
    # impulse: ch c at 0.2+0.1c
    for c in range(4):
        o=int((0.2+0.1*c)*SR); seg=y[o-50:o+int(0.09*SR),c]; k=np.argmax(np.abs(seg))
        print(' imp ch%d: peak %.4f at %+d smp; cross to others %s'%(c,seg[k],k-50,np.round(db(np.abs(y[o-50:o+4000]).max(0)),1)))
    # echoes of ch0 impulse: rms in 20 ms windows around multiples of 0.5625
    o=int(0.2*SR)
    for m in range(1,5):
        p=o+int(m*0.5625*SR); seg=y[p-200:p+2000,0]; k=np.argmax(np.abs(seg)); print('  echo %d ch0 peak %.5f at %+d'%(m,seg[k],k-200), 'others',np.round(np.abs(y[p-200:p+2000]).max(0),5))
    # reverb tail energy after impulse ch0 (before next impulses contaminate: use windows)
    # sine steps
    for k,dbin in enumerate(range(-66,1,6)):
        o=int((6+1.2*k)*SR); a=y[o+int(0.5*SR):o+int(0.78*SR)]; e=y[o:o+int(0.02*SR)]
        print(' step %4d dB: out rms %s (gain %s)  first20ms peak %s'%(dbin,np.round(db(np.sqrt((a**2).mean(0))*np.sqrt(2)),1),np.round(db(np.sqrt((a**2).mean(0))*np.sqrt(2))-dbin,1),np.round(db(np.abs(e).max(0)),1)))
    a=y[23*SR:26*SR]; print(' noise ch0 only: out rms',np.round(db(np.sqrt((a**2).mean(0))),1),' in -30.5')
    a=y[29*SR:32*SR]; print(' noise all: out rms',np.round(db(np.sqrt((a**2).mean(0))),1))
    a=y[33*SR:36*SR]; print(' tail 1-4 s after noise',np.round(db(np.sqrt((a**2).mean(0))),1))
if __name__=='__main__':
    for p in sys.argv[1:]: an(p)
