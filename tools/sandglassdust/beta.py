# PolycombBetaBox offline: renders the SynthDef (4 outputs) with given controls and timed control changes.
#   render(params, auto=[(seconds, name, value)], dur, out)            (cwd: scratchpad sgd)
# beta.py ring <A|B>  : the ring-out test of t13ring.py on the SynthDef      beta.py static <A|B> [name=value ...]
import os,sys,struct,subprocess,json,numpy as np
from nrtlib import msg,bundle,SC,HERE
from wavio import read
A=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider'); SR=44100
DEF=os.environ.get('BETADEF',HERE+'/nrt/beta_out/PolycombBetaBox/PolycombBetaBox4.scsyndef')
# the ensemble's state "B" of the project (the SynthDef's defaults are state "A")
STATE_B=dict(combtype=1,combfb=0.99,color=18,combmix=0.28,combmixmod=1.0,combkey=0.0,
    osckey=0.62,precut=60,premod1=0.0,premod2=56.5,postres=0.22,postmod2=57.0,
    pretrem=0.0,pretremrate=5.125,posttrem=0.66,posttremrate=5.125,
    # the modulators (tools/polycombbeta/convert/conv_mod.py on the state): LFO 1 a sine of 9 beats spread once over the
    # voices, LFO 2 the random walk of 5 beats (each voice a little faster by its own amount), restarted by the notes, in
    # 12 steps, smoothed; both mono LFOs at amount 0
    lfo1wave=4,lfo1beats=9,lfo1rnd=0.085,lfo1phase=0.54,lfo1spread=1.0,lfo1phrand=0,lfo1exp=1.0,
    lfo2beats=5,lfo2rnd=0.625,lfo2sync=1,lfo2spread=1.0,lfo2phrand=0,lfo2exp=1.75,lfo2steps=12,lfo2smooth=1.26326,
    mono1wave=6,mono1beats=1,mono1width=0,mono1ease=0,mono1gate=0,mono1dest=6,mono2wave=3,mono2beats=0.5,mono2amt=0,mono2dest=5,
    level=2.0,attack=0.0316,release=1.0,fmratio=0,fmamp=1104,fmlfo2=0,
    # the pitch system (tools/polycombbeta/convert/conv_pitch.py on the state): Triangle + Invert on the oscillators, a step
    # of 1 + random 0..9 on the resonators, no detune, both random octaves drawn on their clocks' ticks (range 0: none)
    gpitch=-3,glide=0.014419,osctrans=0,combtrans=0,oscdet=0.0,combdet=0.0,oscdettick=0,combdettick=0,oscvib=0.05,combvib=0.1,combvibrate=8.0,
    oscmapwave=1,oscstep=1,oscrand=0,oscinv=1,combstep=1,combrand=9,oscoct=5,oscoctrand=0,oscoctstep=1,osctrstep=0,oscgliss=0.0001,osctick=1,
    combscale2=0,combscale2trans=0,comboctrand=0,comboctstep=1,combkeyrand=0,combgliss=0.0001,combtick=0.25)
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
        p=state(which,dict(pitch=57,cut=1.0,postmod2=0,mono1amt=0,mono2amt=0,pretrem=0,posttrem=0)); p.update(over)
        x=render(p,[(8.0,'premod1',0),(8.0,'premod2',0),(8.0,'precut',0)],20.0,'pc/beta_ring%s.wav'%which)
        print(which,'before',round(lv(x,6,8),1),'| after the cut, per 0.25 s:',' '.join('%.0f'%lv(x,8+k*0.25,8.25+k*0.25) for k in range(24)))
    else:
        p=state(which,dict(pitch=57)); p.update(over); x=render(p,[],float(os.environ.get('DUR','40')),'pc/beta_static%s.wav'%which)
        print(which,'level',round(lv(x,5,38),1),'per channel',np.round(10*np.log10((x[5*SR:38*SR]**2).mean(0)+1e-30),1),'peak',round(float(np.abs(x).max()),3))
