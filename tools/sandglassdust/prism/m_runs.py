# The model graph on the same events as r_runs.py
import sys
from graph import *
from r_runs import runs,passage,RP,L0,NOTES,T0,RP8,NR8,RP9
def render(notes,out,dur,stage='full',seed=11,**kw):
    g=G(seed=seed); pr=Prism(g,stage=stage,**kw); pr.events(notes); return g.render(out,dur,nch=2)
if __name__=='__main__':
    NR=24
    for a in sys.argv[1:]:
        if a in ('A','B'):
            for st,tag in (('full','sav'),('dry','dry')):
                y=render(runs(a,NR),W+'/nrt/mruns%s_%s.wav'%(a,tag),(L0+NR*RP)/SR,st); print(a,tag,y.shape,flush=True)
        if a in ('A8','B8'):
            for st,tag in (('full','sav'),('dry','dry')):
                y=render(runs(a[0],NR8,RP8),W+'/nrt/mruns8%s_%s.wav'%(a[0],tag),(L0+NR8*RP8)/SR,st,seed=21 if a=='A8' else 22); print(a,tag,y.shape,flush=True)
        if a in ('A9','B9'):
            y=render(runs(a[0],NR8,RP9),W+'/nrt/mruns9%s_sav.wav'%a[0],(L0+NR8*RP9)/SR,'full',seed=31 if a=='A9' else 32); print(a,y.shape,flush=True)
        if a=='P':
            for st,tag in (('full','sav'),('dry','dry')):
                y=render(passage(),W+'/nrt/mpass_%s.wav'%tag,L0/SR+156.0,st); print('passage',tag,y.shape,flush=True)
