# Reaktor chain of track 9 offline: TRK-01 -> blackholes -> LiveBuffer, stage taps on outputs 0-1 / 2-3 / 4-5
#   rk_chain.py <t0> <t1> <name> [lbpreset]
import sys,os
from rlib import *
import model
M,TS=model.build(HERE+'/presets'); tr=TS[8]; F={f['slot']:f for f in tr['fx']}
IDX['rkF22m']=2
t0=float(sys.argv[1]); t1=float(sys.argv[2]); name=sys.argv[3]; lbp=sys.argv[4] if len(sys.argv)>4 else F[3]['preset']
sc=Score(); loaddefs(sc)
sc.vst(1000,'rkI2',F[1]['key'],F[1]['preset'],outbus=0); transport(sc,1000,'rkI2',0.0,t0)
sc.vst(1001,'rkF22',F[2]['key'],F[2]['preset'],inbus=0,outbus=2); transport(sc,1001,'rkF22',0.0,t0)
sc.vst(1002,'rkF22m',F[3]['key'],lbp,inbus=2,outbus=4); transport(sc,1002,'rkF22m',0.0,t0)
for a,b,p,v in tr['notes']:
    if b<=t0 or a>=t1: continue
    a=max(a,t0)
    for nd,dd in ((1000,'rkI2'),(1001,'rkF22'),(1002,'rkF22m')): sc.note(nd,dd,a-t0+LEAD,b-a,p,v)
out=HERE+'/nrt/%s.wav'%name; r=sc.render(out,t1-t0+LEAD,nch=6)
print(r.returncode)
x=load(out); np.save(HERE+'/%s.npy'%name,x.astype(np.float32)); os.remove(out)      # 0-1 TRK-01, 2-3 blackholes, 4-5 LiveBuffer
