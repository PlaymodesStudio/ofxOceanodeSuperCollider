# Renders msmax_in.wav through the project's MSMAX (Reaktor 6 FX with the track's saved state) offline -> msmax_rk.wav
import sys,os
from tracks import *
def run(out='msmax_rk.wav',params=()):
    tr=TS[8]; fx=[f for f in tr['fx'] if f['slot']==6][0]; sc=Score(); loaddefs(sc)
    from wavio import read
    x,_=read(HERE+'/msmax_in.wav'); dur=len(x)/SR
    sc.vst(1000,'sgdF22',fx['key'],fx['preset'],inbus=16,outbus=0,t=0.0); transport(sc,1000,'sgdF22',0.0)
    for i,v in params: sc.ucmd(0.1,1000,'sgdF22','/set',int(i),float(v))
    sc.add(0.0,'/b_allocRead',0,HERE+'/msmax_in.wav',0,0)
    sc.add(LEAD,'/s_new','sgdPlay2',900,0,0,'out',16,'buf',0)
    r=sc.render(HERE+'/'+out,dur+LEAD+0.5,nch=2)
    bad=[l for l in r.stdout.split('\n') if 'FAIL' in l or 'rror' in l]
    if bad: print(bad[:5])
if __name__=='__main__':
    ps=[a.split('=') for a in sys.argv[2:]]; run(sys.argv[1] if len(sys.argv)>1 else 'msmax_rk.wav',ps)
