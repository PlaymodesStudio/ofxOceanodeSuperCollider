# PolycombBetaBox offline: renders the SynthDef (4 outputs) with given controls and timed control changes.
#   render(params, auto=[(seconds, name, value)], dur, out)            (cwd: scratchpad sgd)
# beta.py ring <A|B>  : the ring-out test of t13ring.py on the SynthDef      beta.py static <A|B> [name=value ...]
import os,sys,struct,subprocess,json,numpy as np
from nrtlib import msg,bundle,SC,HERE
from wavio import read
A=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider'); SR=44100
DEF=os.environ.get('BETADEF',HERE+'/nrt/beta_out/PolycombBetaBox/PolycombBetaBox4.scsyndef')
# the ensemble's state "B" of the project (the SynthDef's defaults are state "A")
STATE_B=dict(octrand=0,combtype=1,combfb=0.99,color=18,combmix=0.28,combmixmod=1.0,combkey=0.0,oscmap=1,oscbase=-3,combbase=-27,combstep=1,combrand=9,
    oscdet=0.0,combdet=0.0,detbeats=0,osckey=0.62,precut=60.16,premod1=0.0,premod2=56.5,postres=0.224,postmod2=57.0,postmono=0.0,
    pretrem=0.0,posttrem=0.661,posttremrate=5.125,lfo1wave=1,lfo1beats=9,lfo1rnd=0.0,lfo1spread=1.0,lfo1exp=1.0,
    lfo2beats=5,lfo2rnd=0.6406,lfo2exp=1.75,lfo2steps=12,lfo2smooth=0.2,oscvib=0.055,combvib=0.102,combvibrate=8.0,
    level=2.0,attack=0.0316,release=1.0,osclevel=0.57)
def state(which,over=None):
    p=dict(STATE_B) if which=='B' else {}
    p.update(over or {}); return p
def setm(node,name,v): return msg('/n_setn',node,name,1,float(v)) if name in('pitch','gate') else msg('/n_set',node,name,float(v))
def render(params,auto=(),dur=20.0,out='pc/beta.wav',nch=4):
    ev=[(0.0,0,msg('/d_recv',open(DEF,'rb').read())),(0.05,1,msg('/s_new','PolycombBetaBox%d'%nch,1000,0,0,'out',0))]
    for k,v in params.items(): ev.append((0.05,2,setm(1000,k,v)))
    for t,k,v in auto: ev.append((0.05+t,3,setm(1000,k,v)))
    ev.append((0.05+dur,4,msg('/c_set',0,0)))
    with open(out+'.osc','wb') as f:
        for t,_,m in sorted(ev,key=lambda e:(e[0],e[1])):
            b=bundle(t,[m]); f.write(struct.pack('>i',len(b))+b)
    env=dict(os.environ); env['SC_SYNTHDEF_PATH']=HERE+'/nrt/emptydefs'
    r=subprocess.run([SC+'/Scsynth/bin/scsynth','-N',out+'.osc','_',out,str(SR),'WAV','float','-o',str(nch),'-U',SC+'/Scsynth/bin/plugins:'+A+'/ugens/OceanodeAnalog','-a','1024','-m','262144','-n','4096','-w','8192'],capture_output=True,text=True,env=env)
    bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'xceeded' in l]
    if bad: print(bad[:4])
    os.remove(out+'.osc'); x,_=read(out); return x[int(0.05*SR):]
def lv(x,a,b): return 10*np.log10((x[int(a*SR):int(b*SR)]**2).mean()*x.shape[1]+1e-30)
if __name__=='__main__':
    mode,which=sys.argv[1],sys.argv[2]; over={a.split('=')[0]:float(a.split('=')[1]) for a in sys.argv[3:]}
    if mode=='ring':
        p=state(which,dict(pitch=57,cut=1.0,postmod2=0,postmono=0,pretrem=0,posttrem=0)); p.update(over)
        x=render(p,[(8.0,'premod1',0),(8.0,'premod2',0),(8.0,'precut',0)],20.0,'pc/beta_ring%s.wav'%which)
        print(which,'before',round(lv(x,6,8),1),'| after the cut, per 0.25 s:',' '.join('%.0f'%lv(x,8+k*0.25,8.25+k*0.25) for k in range(24)))
    else:
        p=state(which,dict(pitch=57)); p.update(over); x=render(p,[],float(os.environ.get('DUR','40')),'pc/beta_static%s.wav'%which)
        print(which,'level',round(lv(x,5,38),1),'per channel',np.round(10*np.log10((x[5*SR:38*SR]**2).mean(0)+1e-30),1),'peak',round(float(np.abs(x).max()),3))
