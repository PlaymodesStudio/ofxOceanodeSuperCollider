# the app's sampled bar -> Reaktor blackholes -> LiveBuffer (VSTPlugin, 80 BPM), with notes "p:t0:dur,..." (song seconds) to blackholes + LiveBuffer
#   rk_bar.py <name> [notes]      -> <name>.npy: 0-1 bar, 2-3 blackholes, 4-5 LiveBuffer (song 60 s at index 0)
import sys,os
from rlib import *
import model, app
M,TS=model.build(HERE+'/presets'); tr=TS[8]; F={f['slot']:f for f in tr['fx']}
IDX['rkF22m']=2
name=sys.argv[1]; notes=sys.argv[2] if len(sys.argv)>2 else ''
t0,t1=60.0,216.0
src=np.load('src_bar.npy'); app.wavwrite(HERE+'/nrt/bar_%s.wav'%name,np.stack([src,src],1))
sc=Score(); loaddefs(sc)
sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/bar_%s.wav'%name,0,0)
sc.add(LEAD,'/s_new','play2',900,0,0,'out',0,'buf',0)
sc.vst(1001,'rkF22',F[2]['key'],F[2]['preset'],inbus=0,outbus=2); transport(sc,1001,'rkF22',0.0,t0)
sc.vst(1002,'rkF22m',F[3]['key'],F[3]['preset'],inbus=2,outbus=4); transport(sc,1002,'rkF22m',0.0,t0)
for it in [n for n in notes.split(',') if n]:
    p,a,d=it.split(':'); a=float(a); d=float(d)
    for nd,dd in ((1001,'rkF22'),(1002,'rkF22m')): sc.note(nd,dd,a-t0+LEAD,d,int(p),127)
out=HERE+'/nrt/%s.wav'%name; r=sc.render(out,t1-t0+LEAD,nch=6); print(r.returncode)
x=load(out); np.save(HERE+'/%s.npy'%name,x.astype(np.float32)); os.remove(out); os.remove(HERE+'/nrt/bar_%s.wav'%name)
