# The track's 48 notes (60..216 s): Prism, the song's two-lane track graph (graph.py = gen.py prism_graph) and the one-lane design.
# Levels per run, octave bands, time windows (cmp_pass.summary), mean over seeds; and how notes 1-2 of each run are cut.
import sys,json,os,numpy as np
from plib import *
from r_runs import passage,L0
import cmp_pass,m_runs,onelane
from het import demod
TREV=0.085; NS=int(os.environ.get('NS','8'))
DUR=L0/SR+156.0
def prism(tag,preset):
    out=W+'/nrt/pass_%s.wav'%tag
    if not os.path.exists(out):
        import r_runs; r_runs.render(passage(),out,DUR,preset)
    return read(out)[0]
def two(seed,stage):
    return m_runs.render(passage(),W+'/nrt/tl_%s.wav'%stage,DUR,stage,seed=seed,t_rev=TREV if stage=='full' else None)
def one(seed,stage,fps=None):
    g=onelane.G(seed=seed); o=onelane.OneLane(g,stage='full' if stage=='full' else 'dry',t_rev=TREV if stage=='full' else None)
    o.events([(t,d,p,1.0) for t,d,p in passage()],fps=fps); return g.render(W+'/nrt/ol_%s.wav'%stage,DUR,nch=2)
def cut(x):
    """per run: note 1 / note 2 fundamental, dB after the cut (7th / 8th note-on + 60..300 ms) minus before (its last 120 ms before)"""
    st=cmp_pass.run_starts(); ns=sorted(passage()); res=[]
    for t0 in st:
        run=[n for n in ns if t0-1e-6<=n[0]<t0+1.0]; r=[]
        for i in (0,1):
            f=440*2**((run[i][2]-69)/12); tc=run[i+6][0]
            z=np.abs(demod(x[int((t0-0.2)*SR):int((t0+1.6)*SR),0],f,30.0)); off=int(0.2*SR)
            q=lambda a,b: 20*np.log10(np.sqrt(np.mean(z[off+int((a-t0)*SR):off+int((b-t0)*SR)]**2))+1e-12)
            r.append(q(tc+0.06,tc+0.30)-q(tc-0.12,tc-0.01))
        res.append(r)
    return np.array(res)
if __name__=='__main__':
    R={}
    R['Prism']=[cmp_pass.summary(prism('sav',PRESET))]; C={'Prism':[cut(prism('dry',W+'/presets/dry.vstpreset'))]}
    R['two-lane']=[cmp_pass.summary(two(s,'full')) for s in range(1,NS+1)]; C['two-lane']=[cut(two(s,'dry')) for s in range(1,4)]
    R['one-lane']=[cmp_pass.summary(one(s,'full')) for s in range(1,NS+1)]; C['one-lane']=[cut(one(s,'dry')) for s in range(1,4)]
    R['one-lane 60 fps']=[cmp_pass.summary(one(s,'full',60.0)) for s in range(1,5)]
    keys=[k for k in R['Prism'][0]]
    print('%-14s'%'feature'+''.join('| %-22s'%k for k in R))
    for k in keys:
        line='%-14s'%k
        for n,v in R.items():
            a=np.array([x[k] for x in v]); line+='| %8.2f (sd %4.2f)     '%(a.mean(),a.std()) if len(a)>1 else '| %8.2f               '%a[0]
        print(line)
    print('\ncut of notes 1 / 2 of each run (dB after the 7th / 8th note-on minus before), runs 1..6:')
    for n,v in C.items():
        a=np.mean(v,0); print('  %-9s note 1: %s   note 2: %s'%(n,np.round(a[:,0],1),np.round(a[:,1],1)))
    json.dump({n:[{k:float(x[k]) for k in x} for x in v] for n,v in R.items()},open(W+'/tab/cmp_lanes.json','w'))
