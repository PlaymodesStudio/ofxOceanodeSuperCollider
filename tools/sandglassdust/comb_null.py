#!/usr/bin/env python3.14
# Comb Damp null test: PCCombR16 alone on a deterministic 16-voice source, old build against new.
#   A: installed def + installed UGen   B: installed def + new UGen   C: new def + new UGen, damp 0   D: C with damp 0.5 (must differ)
import os,struct,subprocess,numpy as np
from nrtlib import msg,bundle,SC,HERE
from wavio import read
A=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider')
OLDU=os.environ.get('OLD_UGEN',SC+'/Extensions/OceanodeAnalog'); NEWU=A+'/ugens/OceanodeAnalog'
OLDD=os.environ.get('OLD_DEF',SC+'/Synthdefs/Defaults/PolyComb/PCCombR16.scsyndef'); NEWD=HERE+'/nrt/combr_out/PCCombR16.scsyndef'
CASES=[dict(combfeed=.9,combpitch=45,satlevel=12,combmix=1),dict(combfeed=-.95,combpitch=57,satlevel=6,combmix=.7),dict(combfeed=1.1,combpitch=33,satlevel=24,combmix=1),dict(combfeed=.6,combpitch=72,satlevel=48,combmix=.5)]
def render(tag,defp,ugens,damp=None):
    ev=[(0.0,msg('/d_recv',open(defp,'rb').read())),(0.0,msg('/d_recv',open(HERE+'/nrt/combr_out/NullSrc16.scsyndef','rb').read()))]
    for k,c in enumerate(CASES):
        t=0.05+k*4.0
        ev.append((t,msg('/s_new','NullSrc16',1000+k,0,0,'out',100)))
        ev.append((t,msg('/s_new','PCCombR16',2000+k,1,0,'in',100,'out',0,'note',200,'combmode',1.0,'mcpitch',400,'mcfb',400,'mcmix',400)))
        for name,v in c.items():
            ev.append((t,msg('/n_setn',2000+k,name,16,*[float(v)+(0.37*i if name=='combpitch' else 0.0) for i in range(16)])))
        if damp is not None: ev.append((t,msg('/n_setn',2000+k,'combdamp',16,*[float(damp)]*16)))
        ev.append((t+3.9,msg('/n_free',1000+k))); ev.append((t+3.9,msg('/n_free',2000+k)))
    ev.append((0.05+4.0*len(CASES),msg('/c_set',0,0)))
    out=HERE+'/pc/combnull_%s.wav'%tag
    with open(out+'.osc','wb') as f:
        for t,m in sorted(ev,key=lambda e:e[0]):
            b=bundle(t,[m]); f.write(struct.pack('>i',len(b))+b)
    env=dict(os.environ); env['SC_SYNTHDEF_PATH']=HERE+'/nrt/emptydefs'
    r=subprocess.run([SC+'/Scsynth/bin/scsynth','-N',out+'.osc','_',out,'44100','WAV','float','-o','16','-U',SC+'/Scsynth/bin/plugins:'+ugens,'-a','1024','-m','262144'],capture_output=True,text=True,env=env)
    bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l]
    if bad: print(tag,bad[:3])
    return read(out)[0]
def db(x): return 20*np.log10(np.abs(x).max()+1e-300)
if __name__=='__main__':
    a=render('A',OLDD,OLDU); b=render('B',OLDD,NEWU); c=render('C',NEWD,NEWU); d=render('D',NEWD,NEWU,0.5); a2=render('A2',OLDD,OLDU)
    print('signal peak %.1f dB, any NaN %s'%(db(a),bool(np.isnan(a).any())))
    print('same build twice (test repeatability): max difference %.1f dB'%db(a-a2))
    print('installed def, new UGen vs old UGen:     max difference %.1f dB'%db(a-b))
    print('new def at damp 0 vs installed build:    max difference %.1f dB'%db(a-c))
    print('new def at damp 0.5 vs damp 0 (control works): max difference %.1f dB'%db(c-d))
