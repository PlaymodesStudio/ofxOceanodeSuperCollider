import sys,subprocess,json,numpy as np
sys.path.insert(0,'/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust/macros')
import prism_design as PD
open('prism.f','w').write(PD.formula_text())
rng=np.random.default_rng(1); worst={}
for trial in range(12):
    pitch=rng.uniform(20,110,6).round(2); gate=(rng.uniform(0,1,6)>0.5)*rng.uniform(0.3,1,6); vel=rng.uniform(0,1,6); dec=rng.uniform(0.5,2); br=rng.uniform(-1,1)
    if trial==0: pitch=np.array([36,48,61,76,84,96.]); gate=np.array([1,0,1,0,1,0.]); vel=np.ones(6); dec=1.0; br=0.0
    inp='i1 %s\ni2 %s\ni3 %s\ni4 %r\ni5 %r\ni6 20\n'%(' '.join(str(float(x)) for x in pitch),' '.join(str(float(x)) for x in gate),' '.join(str(float(x)) for x in vel),float(dec),float(br))
    r=subprocess.run(['./fe','prism.f'],input=inp,capture_output=True,text=True)
    if 'error' in r.stdout or r.returncode: print(r.stdout[:300], r.stderr[:300]); break
    o={v['label']:np.array(v['v']) for v in json.loads(r.stdout)['outputs'].values()}
    m=PD.arrays(pitch,gate,vel,dec,br)
    for k in m:
        a,b=o[k],m[k]
        if k=='amps':
            nz=b>1e-9; err=np.abs(20*np.log10(a[nz]/b[nz])).max(); err=max(err, np.abs(a[~nz]).max() if (~nz).any() else 0)
        else: err=np.abs(a/b-1).max() if len(a)==len(b) else 99
        worst[k]=max(worst.get(k,0),err)
print('worst relative error (amps: dB) evaluator vs mirror:',{k:float('%.3g'%v) for k,v in worst.items()})
m=PD.arrays([36,48,61,76,84,96],[1]*6,[1]*6)
print('amp max',m['amps'].max(),'freq of voice 0',np.round(m['freqs'][:18],1))
print('T60 hold v0',np.round(m['decays'][:5],2),'release', np.round(PD.arrays([36]*6,[0]*6,[1]*6)['decays'][:5],3))
