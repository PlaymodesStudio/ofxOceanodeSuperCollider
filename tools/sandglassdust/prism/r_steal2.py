# The boost of the two voice-stealing notes of each run, partial by partial: 96 runs of each kind 6 s apart (Prism dry)
from plib import *
from het import demod
from r_runs import RUNA,RUNB,L0,render,STEP
import pmodel,sys,json
D=0.09375; NR=96; PER=4134*64
def test(kind):
    notes=RUNA if kind=='A' else RUNB
    out=W+'/nrt/steal2_%s.wav'%kind
    if not os.path.exists(out): render([((L0+k*PER)/SR+i*STEP,D,p) for k in range(NR) for i,p in enumerate(notes)],out,(L0+NR*PER)/SR,W+'/presets/dry.vstpreset')
    x=read(out)[0][L0:,0]; tb=pmodel.targets(); res={}
    for i,p in enumerate(notes):
        row=[]
        for h in range(1,9):
            f,d,pw=tb[p][h-1]; v=[]; at=0.13 if h>4 else 0.15; bw=12.0 if h<3 else 20.0
            for k in range(NR):
                s=x[k*PER:k*PER+int(1.5*SR)]; e=np.abs(demod(np.concatenate([np.zeros(8820),s]),f,bw))[8820:]; v.append(e[int((i*STEP+at)*SR)]**2)
            row.append(float(10*np.log10(np.mean(v))-(pw-d*(at-D))))
        res[p]=row; print(kind,i+1,p,' '.join('%+.1f'%r for r in row),flush=True)
    json.dump(res,open(W+'/tab/steal2_%s.json'%kind,'w'))
if __name__=='__main__': test(sys.argv[1])
