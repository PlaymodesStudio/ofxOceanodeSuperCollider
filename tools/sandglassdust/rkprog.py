# Does Reaktor recall a snapshot through its VST3 "Program Change" parameter in the offline rig?
#   rkprog.py <normalized value 0..1> [name|index]
import sys,os
from chain import *
from pcpitch import peaks
t=13; tr=TS[t-1]; F={f['slot']:f for f in tr['fx']}; v=float(sys.argv[1]); how=sys.argv[2] if len(sys.argv)>2 else 'name'
sc=Score(); loaddefs(sc); vq(sc,1000,F[1],np.eye(4),np.eye(4),np.zeros((4,4)),16,0)
if v>=0:
    if how=='name': sc.ucmd(0.25,1000,'vstQuad','/set','Program Change',v)
    else: sc.ucmd(0.25,1000,'vstQuad','/set',int(how),v)
sc.note(1000,'vstQuad',LEAD+0.5,30.0,57,96); out=HERE+'/nrt/c13pc_%s_%s.wav'%(sys.argv[1],how); r=sc.render(out,LEAD+14.0); x=load(out); s=x[4*SR:13*SR]
print('value',v,how,'level %.1f'%(10*np.log10((s**2).mean()*4+1e-30)),'|',peaks(s[:,0]+s[:,2],SR,6),'|',[l for l in r.stdout.split('\n') if 'rogram' in l or 'param' in l.lower()][:2])
