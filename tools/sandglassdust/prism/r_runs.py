# Prism (saved state, with its reverb; and dry): the track's two kinds of run, NR times each, 12 s apart (block aligned) + the whole passage
from plib import *
import sys
RUNA=[61,63,64,68,69,73,75,76]; RUNB=[59,61,62,66,67,71,73,74]; STEP=0.09375; D=0.09375
RP=8268*64        # samples between runs: 11.9989 s
L0=344*64
def runs(kind,nr,rp=RP): return [((L0+k*rp)/SR+i*STEP,D,p) for k in range(nr) for i,p in enumerate(RUNA if kind=='A' else RUNB)]
RP8=5512*64; NR8=96     # the long sets: 96 runs 7.9993 s apart
RP9=6300*64             # 9.1429 s: not a multiple of the reverb's LFO period (1.333 s), so the runs meet every phase of it
def passage(): return [(a-T0+L0/SR,b-a,p) for a,b,p,v in NOTES]
def render(notes,out,dur,preset):
    sc=Score(); loaddefs(sc); sc.vst(1000,'sgdI2',KEY,preset,outbus=0,t=0.0); transport(sc,1000,'sgdI2',0.0)
    for t,d,p in notes: sc.note(1000,'sgdI2',t,d,int(p),127)
    sc.render(out,dur,nch=2); return read(out)[0]
if __name__=='__main__':
    NR=24
    for a in sys.argv[1:]:
        if a in ('A','B'):
            for tag,pre in (('sav',PRESET),('dry',W+'/presets/dry.vstpreset')):
                x=render(runs(a,NR),W+'/nrt/runs%s_%s.wav'%(a,tag),(L0+NR*RP)/SR,pre); print(a,tag,x.shape,flush=True)
        if a in ('A8','B8'):
            for tag,pre in (('sav',PRESET),('dry',W+'/presets/dry.vstpreset')):
                x=render(runs(a[0],NR8,RP8),W+'/nrt/runs8%s_%s.wav'%(a[0],tag),(L0+NR8*RP8)/SR,pre); print(a,tag,x.shape,flush=True)
        if a in ('A9','B9'):
            x=render(runs(a[0],NR8,RP9),W+'/nrt/runs9%s_sav.wav'%a[0],(L0+NR8*RP9)/SR,PRESET); print(a,x.shape,flush=True)
        if a=='P':
            for tag,pre in (('sav',PRESET),('dry',W+'/presets/dry.vstpreset')):
                x=render(passage(),W+'/nrt/pass_%s.wav'%tag,L0/SR+156.0,pre); print('passage',tag,x.shape,np.round(db(rms(x)),2),flush=True)
            x=render(passage(),W+'/nrt/pass_sav2.wav',L0/SR+156.0,PRESET); y=read(W+'/nrt/pass_sav.wav')[0]; print('passage rendered twice: max diff',np.abs(x-y).max())
