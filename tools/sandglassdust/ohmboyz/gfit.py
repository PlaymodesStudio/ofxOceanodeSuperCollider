# fit the graph's constants to the plugin's wet signal (pink noise, full state): coordinate descent on real renders of the graph
import numpy as np,time,json,sys
import graph,compare,ob,wf
from wavio import read
SR=44100; N=SR*46
x,_=read('p_noise.wav'); wf.write('p_noise46.wav',x[:N])
ref=compare.plugin_wet('noise','full'); ref=np.roll(ref,-4,axis=0)[:N]
s=slice(4*SR,N-SR); den=(ref[s]**2).sum()
tag=sys.argv[1] if len(sys.argv)>1 else 'a'
def cost(p):
    P=graph.params(level=int(p.get('level',2)),p0=p['p0'],pd=p['pd'],q=p['q'],fb=p['fb'],gwet=p['g'],dph1=p['dph1'],dt_ms=p['dt'])
    graph.run('p_noise46.wav','g_fit_%s.wav'%tag,P,dry=False); y=graph.load('g_fit_%s.wav'%tag)[:N]
    return 10*np.log10(((y[s]-ref[s])**2).sum()/den)
p=dict(fb=0.49875,q=2.20125,g=0.446,dt=562.5,dph1=-1.416e-4,p0=69.96575,pd=43.627)
if len(sys.argv)>2: p.update(json.load(open(sys.argv[2])))
steps=dict(fb=0.001,q=0.008,dph1=1e-4,p0=0.04,pd=0.04,dt=0.0005)
c=cost(p); print('start',round(c,2),p,flush=True)
for it in range(3):
    for k in ('q','p0','pd','dph1','fb'):
        improved=True
        while improved:
            improved=False
            for sgn in (1,-1):
                p2=dict(p); p2[k]+=sgn*steps[k]; c2=cost(p2)
                if c2<c-0.005: p,c=p2,c2; improved=True; break
        steps[k]*=0.5
    print(it,round(c,2),{k:round(v,6) for k,v in p.items()},flush=True); json.dump(p,open('gfit_%s.json'%tag,'w'))
