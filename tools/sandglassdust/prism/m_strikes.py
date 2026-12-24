# The model's resonator stage: NS strikes of every pitch at once (one channel per pitch) -> nrt/m<pitch>.wav, same layout as Prism's s<pitch>.wav
import sys,json
from graph import *
from r_strikes import NS,PER,L0,D
def run(table=None,tag='m',seed=7,ns=NS,**kw):
    g=G(seed=seed); pr=Prism(g,table or pmodel.table(boost={}),stage='res',**kw)      # single strikes: no voice-taking boost
    pr.events([((L0+k*PER)/SR,D,p) for k in range(ns) for p in pmodel.PITCHES],voices=99)
    y=g.render(W+'/nrt/%s_all.wav'%tag,(L0+ns*PER)/SR,nch=V)
    for i,p in enumerate(pmodel.PITCHES): wf.write(W+'/nrt/%s%d.wav'%(tag,p),np.stack([y[:,i],y[:,i]],1))
    return y
if __name__=='__main__':
    y=run(); print(y.shape,np.round(20*np.log10(np.sqrt((y**2).mean(0))+1e-12),1))
