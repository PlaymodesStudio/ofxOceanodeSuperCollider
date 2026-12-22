from chain import *
import struct
# a steady 1 kHz tone through blackholes at several "chance" values: how often and for how long does it let sound through?
t=np.arange(int(26*SR))/SR; tone=0.5*np.sin(2*np.pi*1000*t); x4=np.stack([tone,tone,tone,tone],1).astype(np.float32)
open(HERE+'/nrt/tone4.wav','wb').write(b'RIFF'+struct.pack('<I',36+x4.nbytes)+b'WAVEfmt '+struct.pack('<IHHIIHH',16,3,4,SR,SR*16,16,32)+b'data'+struct.pack('<I',x4.nbytes)+x4.tobytes())
tr=TS[0]; fx=[f for f in tr['fx'] if f['slot']==2][0]
for chance in (None,0.9,0.5,0.2):
    sc=Score(); loaddefs(sc)
    sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/tone4.wav',0,0); sc.add(LEAD,'/s_new','sgdPlay4',900,0,0,'out',16,'buf',0)
    vq(sc,1000,fx,np.eye(4),np.eye(4),np.zeros((4,4)),16,0)
    if chance is not None: sc.ucmd(0.05,1000,'vstQuad','/set',205,float(chance))
    sc.render(HERE+'/nrt/bh.wav',24.5); y=load(HERE+'/nrt/bh.wav')[:int(24*SR)]
    e=np.abs(y[:,0]); env=np.convolve(e,np.ones(64)/64,'same'); on=env>0.1
    ed=np.flatnonzero(np.diff(on.astype(int))); iv=np.diff(ed)/SR*1000
    lv=sorted(set(np.round(env[::441],2)))[-3:]
    print('chance',chance,'| on-fraction %.2f'%on.mean(),'| edges',len(ed),'| shortest segments ms',np.round(np.sort(iv)[:4],1) if len(iv) else '','| grid: segments/187.5ms',np.round(np.sort(iv)[:4]/187.5,2) if len(iv) else '','| levels',lv,'| ch equal',bool(np.allclose(y[:,0],y[:,2],atol=1e-4)))
