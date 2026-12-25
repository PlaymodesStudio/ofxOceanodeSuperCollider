# LiveBuffer alone (saved state of track 9), transport at 80 BPM, input from a mono wav/npy, optional notes "p:t0:dur,..."
#   rk_lb.py <input.npy> <dur s> <name> [notes]
import sys
from rlib import *
import model
M,TS=model.build(HERE+'/presets'); tr=TS[8]; F={f['slot']:f for f in tr['fx']}
IDX['rkF22m']=2
src=sys.argv[1]; dur=float(sys.argv[2]); name=sys.argv[3]; notes=sys.argv[4] if len(sys.argv)>4 else ''
x=np.load(src).astype(np.float32); x=x[:int(dur*SR)]
import struct
def wavwrite(path,x):
    x=np.asarray(x,np.float32).reshape(len(x),-1); n,ch=x.shape
    open(path,'wb').write(b'RIFF'+struct.pack('<I',36+x.nbytes)+b'WAVEfmt '+struct.pack('<IHHIIHH',16,3,ch,SR,SR*ch*4,ch*4,32)+b'data'+struct.pack('<I',x.nbytes)+x.tobytes())
wavwrite(HERE+'/nrt/in_%s.wav'%name,x)
sc=Score(); loaddefs(sc)
sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/in_%s.wav'%name,0,0)
sc.add(LEAD,'/s_new','play1',900,0,0,'out',2,'buf',0)
sc.vst(1002,'rkF22m',F[3]['key'],F[3]['preset'],inbus=2,outbus=0,t=0.0,target=0,action=1)
transport(sc,1002,'rkF22m',0.0,60.0)
for it in [n for n in notes.split(',') if n]:
    p,t,d=it.split(':'); sc.note(1002,'rkF22m',float(t)+LEAD,float(d),int(p),127)
out=HERE+'/nrt/lb_%s.wav'%name; r=sc.render(out,dur+LEAD,nch=4)
y=load(out)[:,:2]; np.save(HERE+'/lb_%s.npy'%name,y.astype(np.float32)); import os; os.remove(out); os.remove(HERE+'/nrt/in_%s.wav'%name)
print(r.returncode,y.shape)
