# How loud is a note that takes a ringing voice? Run A with other spacings between its notes (Prism dry), 24 times each
from plib import *
from het import demod
from r_runs import RUNA,L0,render
import pmodel,sys
D=0.09375
def test(step,nr=24,per=None,notes=RUNA,tag=''):
    per=per or int((8*step+9.0)*SR/64)*64
    ev=[((L0+k*per)/SR+i*step,D,p) for k in range(nr) for i,p in enumerate(notes)]
    out=W+'/nrt/steal_%s%g.wav'%(tag,step)
    x=render(ev,out,(L0+nr*per)/SR,W+'/presets/dry.vstpreset')[L0:,0]; tb=pmodel.targets(); res=[]
    for i,p in enumerate(notes):
        row=[]
        for h in (1,2,4):
            f,d,pw=tb[p][h-1]; v=[]
            for k in range(nr):
                s=x[k*per:k*per+int((8*step+1.5)*SR)]; e=np.abs(demod(np.concatenate([np.zeros(8820),s]),f,12.0))[8820:]; v.append(e[int((i*step+0.15)*SR)]**2)
            row.append(10*np.log10(np.mean(v))-(pw-d*(0.15-D)))
        res.append(row)
    print('step %g s: level of each note against the single-strike target, partial 1 / 2 / 4 (dB):'%step)
    for p,r in zip(notes,res): print('   %d  %+.1f  %+.1f  %+.1f'%(p,*r))
if __name__=='__main__':
    for s in sys.argv[1:]: test(float(s))
