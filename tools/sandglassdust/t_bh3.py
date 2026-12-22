from nrtlib import *
import numpy as np, struct
from wavio import read
SR=44100; S=SC+'/Synthdefs/'
t=np.arange(int(26*SR))/SR; tone=0.5*np.sin(2*np.pi*1000*t); x2=np.stack([tone,tone],1).astype(np.float32)
open(HERE+'/nrt/tone2.wav','wb').write(b'RIFF'+struct.pack('<I',36+x2.nbytes)+b'WAVEfmt '+struct.pack('<IHHIIHH',16,3,2,SR,SR*8,8,32)+b'data'+struct.pack('<I',x2.nbytes)+x2.tobytes())
for chance in (0.9,0.5,0.2):
    sc=Score()
    for f in ('Modulation/Trigger/TransportPulse/TransportPulse1','Modulation/Random/RandomValues/RandomValues1','Utilities/Math/LogicOps/LogicOps2'): sc.add(0.0,'/d_recv',open(S+f+'.scsyndef','rb').read())
    sc.add(0.0,'/d_recv',open(HERE+'/nrt/defs/sgdPlay2.scsyndef','rb').read())
    sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/tone2.wav',0,0)
    sc.add(0.1,'/s_new','sgdPlay2',900,1,0,'out',40,'buf',0)
    sc.add(0.1,'/s_new','TransportPulse1',1000,1,0,'out',50,'beattransport',0.0,'playing',1.0,'bpm',80.0,'division',3.0,'barbeats',4.0)
    sc.add(0.0,'/d_recv',open('/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider/Synthdefs/Routing/ChannelDuplicator'+'/ChannelDuplicator2.scsyndef','rb').read())
    sc.add(0.1,'/s_new','RandomValues1',1001,1,0,'out',60,'trigger_sel',1.0,'min',chance-1,'max',chance); sc.add(0.1,'/n_mapa',1001,'trigger_ar',50)
    sc.add(0.1,'/s_new','ChannelDuplicator2',1003,1,0,'in',60,'out',52); sc.add(0.1,'/n_setn',1003,'idx',2,0.0,0.0)
    sc.add(0.1,'/s_new','LogicOps2',1002,1,0,'in1',52,'in2',40,'out',0); sc.add(0.1,'/n_setn',1002,'threshold',2,0.0,0.0); sc.add(0.1,'/n_setn',1002,'operation',2,10.0,10.0)
    r=sc.render(HERE+'/nrt/bh2.wav',24.5,nch=2); y,_=read(HERE+'/nrt/bh2.wav'); y=y[int(0.2*SR):]
    e=np.abs(y[:,0]); env=np.convolve(e,np.ones(64)/64,'same'); on=env>0.1; ed=np.flatnonzero(np.diff(on.astype(int))); iv=np.diff(ed)/SR*1000
    print('chance',chance,'| on-fraction %.2f'%on.mean(),'| edges',len(ed),'| shortest segments ms',np.round(np.sort(iv)[:3],1) if len(iv) else '','| peak %.2f'%np.abs(y).max(),'| L==R',bool(np.allclose(y[:,0],y[:,1])), [l for l in r.stdout.split('\n') if 'FAIL' in l][:2])
