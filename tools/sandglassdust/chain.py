from tracks import *
from pins import *
IDX['vstQuad']=23
def vq(sc,node,fx,I,O,T,inbus,outbus):
    sc.add(0.0,'/s_new','vstQuad',node,1,0,'in',inbus,'out',outbus)
    sc.add(0.0,'/n_setn',node,'inMap',16,*[float(v) for v in I.flatten()])
    sc.add(0.0,'/n_setn',node,'outMap',16,*[float(v) for v in O.flatten()])
    sc.add(0.0,'/n_setn',node,'thruMap',16,*[float(v) for v in T.flatten()])
    sc.ucmd(0.0,node,'vstQuad','/open',fx['key'],0,0,0)
    sc.ucmd(0.0,node,'vstQuad','/program_read',fx['preset'],0)
    transport(sc,node,'vstQuad',0.0)
def notes(sc,node,tr,t0,t1):
    for a,b,p,v in tr['notes']:
        if b<=t0 or a>=t1: continue
        a=max(a,t0); sc.note(node,'vstQuad',a-t0+LEAD,b-a,p,v)
def run(idx,stages,t0,t1,auto=(),dry=False,name=None,extra=None):
    """stages: list of (slot, I,O,T) ; buses 16,20,24.. -> last to 0"""
    tr=TS[idx-1]; sc=Score(); loaddefs(sc)
    if dry: playdry(sc,idx,t0,bus=16)
    for k,(slot,I,O,T) in enumerate(stages):
        fx=[f for f in tr['fx'] if f['slot']==slot][0]
        node=1000+k; vq(sc,node,fx,I,O,T,16+4*k,0 if k==len(stages)-1 else 20+4*k)
        if is_inst(fx): notes(sc,node,tr,t0,t1)
        for (s,envname,param) in auto:
            if s==slot: automate(sc,node,'vstQuad',idx,envname,param,t0,t1)
    if extra: extra(sc)
    out=HERE+'/nrt/%s.wav'%(name or 'c%d'%idx); r=sc.render(out,t1-t0+LEAD)
    if r.returncode or 'FAIL' in r.stdout: print('\n'.join(l for l in r.stdout.split('\n') if 'nextOSC' not in l)[-1500:])
    return load(out)
