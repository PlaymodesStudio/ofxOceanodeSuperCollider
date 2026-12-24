# fit the sample-level model's constants to the plugin's wet signal (pink noise, full state)
import numpy as np,time,json
import sim,compare,ob
from wavio import read
SR=44100
x,_=read('p_noise.wav'); x=x[34:34+SR*46]
ref=compare.plugin_wet('noise','full'); ref=np.roll(ref,-4,axis=0)[:len(x)]      # the plugin is 4 samples late
s=slice(4*SR,len(x)-SR)
den=(ref[s]**2).sum()
def cost(p):
    y=sim.run(x,fb=p['fb'],q=p['q'],gwet=p['g'],dly=p['dly'],dry=0.0,off=p['off'],pitch0=p['p0'],pitchd=p['pd'])
    return 10*np.log10(((y[s]-ref[s])**2).sum()/den)
p=dict(fb=0.5,q=2.22,g=0.446,dly=24806.25,off=0.0,p0=sim.PITCH0,pd=sim.PITCHD)
steps=dict(fb=0.002,q=0.01,g=0.002,dly=0.05,off=200.0,p0=0.05,pd=0.05)
c=cost(p); print('start',round(c,2),p,flush=True)
for it in range(4):
    for k in ('q','p0','pd','off','fb','dly','g'):
        improved=True
        while improved:
            improved=False
            for sgn in (1,-1):
                p2=dict(p); p2[k]+=sgn*steps[k]; c2=cost(p2)
                if c2<c-0.005: p,c=p2,c2; improved=True; break
        steps[k]*=0.5
    print(it,round(c,2),{k:round(v,5) for k,v in p.items()},flush=True)
json.dump(p,open('simfit.json','w'))
