# The quad effect as regular SynthDefs: 4 x SaturatingCompressor (mono, as the ensemble's unlinked cells) -> FilteredFeedbackDelay -> MicroSpace
import sys,os,glob,subprocess,struct,numpy as np; sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from nrtlib import *
LEAD=0.5; SR=44100; BPM=80.0
def params(st):
    """st: the state's normalized values by snapshot id -> node parameters"""
    STEP={3:1,11:1,12:1,4:1,5:.02,6:.02,7:.02,8:.5,13:1,14:.01,15:.25,16:.25,17:.01,18:.01,23:1,24:1,25:1,26:.01,27:.5,28:.25,29:1}
    def f(i,lo,hi):
        # Reaktor's older faders: the position's value floored to the fader's step (measured: Size 71.65 plays as 71)
        v=lo+(hi-lo)*st[i]; q=STEP[i]; return lo+np.sign(hi-lo)*np.floor(abs(v-lo)/q+1e-4)*q
    p={}
    p['comp_on']=st.get(34,1)==1
    p['comp']=dict(threshold=f(24,-60,0),ratio=f(26,0,1),knee=f(29,1,48),attack=10**(f(23,-20,80)/20),release=10**(f(25,0,100)/20),drive=f(28,24,-6),makeup=f(27,-24,24),mix=1.0)
    dt=round(f(3,1,16)); t=240000.0*dt/(BPM*16); dec=10**(f(8,46,100)/20); m=f(7,0,1)
    p['delay_on']=st.get(2,0)>0
    dry=1.414*np.sqrt(1-m); wet=1.414*np.sqrt(m); r=wet/dry      # the ensemble's equal power crossfade x 1.414
    mm=(-1+np.sqrt(1+r*(1+r)))/(1+r) if r>0 else 0.0              # FilteredFeedbackDelay's parabolic law with the same wet / dry ratio: m(2-m)/(1-m^2) = r
    p['delay']=dict(time=t,feedback=10**(-3*t/dec),cutp=f(5,0,127),res=f(6,0,0.9),type=TYPE,mix=mm); p['delay_gain']=dry; p['wetdry']=r
    p['rev']=dict(size=f(13,0,100),mod=f(14,0,1),lo=f(15,-12,12),hi=f(16,-12,12),position=f(17,0,1),mix=f(18,0,1))
    return p
TYPE=int(os.environ.get('QTYPE','0'))
def state(trk):
    sys.path.insert(0,'/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust'); import pcstate
    o,r,e=pcstate.state_records(HERE+'/presets/%d_fx%d.vstpreset'%(trk,1 if trk==10 else 2)); return {k:v[1] for k,v in r.items() if not isinstance(v[1],(bytes,bytearray))}
def run(inp,out,trk=13,over=None):
    p=params(state(trk)); 
    if over: over(p)
    for k in os.environ.get('QOFF','').split(','):
        if k: p[k+'_on']=False
    sc=Score()
    from wavio import read
    x,_=read(inp); dur=len(x)/SR; nid=1000; bus=16
    g=p['delay_gain'] if p['delay_on'] else 1.0
    if p['comp_on']:
        for c in range(4):
            sc.add(0.01,'/s_new','SaturatingCompressor1',nid,1,0,'in',16+c,'out',24+c)
            for k,v in p['comp'].items(): sc.add(0.01,'/n_set',nid,k,float(v)+(20*np.log10(g) if k=='makeup' else 0.0))
            nid+=1
        bus=24
    if p['delay_on']:
        d=dict(p['delay']); wetdry=p['wetdry']; d['mix']=1.0; d['type']=2
        # wet branch: the filter (before the delay: the same as after it, both linear), the delay with its feedback filter, the wet / dry ratio; summed onto the dry bus
        sc.add(0.01,'/s_new','CompensatedSVF4',nid,1,0,'in',bus,'out',40)
        for k,v in dict(cutp=d['cutp'],res=d['res'],type=2).items(): sc.add(0.01,'/n_setn',nid,k,4,*[float(v)]*4)
        nid+=1
        sc.add(0.01,'/s_new','FilteredFeedbackDelay4',nid,1,0,'in',40,'out',44)
        for k,v in d.items(): sc.add(0.01,'/n_setn',nid,k,4,*[float(v)]*4)
        nid+=1
        sc.add(0.01,'/s_new','LinearGain4',nid,1,0,'in',44,'out',bus); sc.add(0.01,'/n_setn',nid,'gain',4,*[float(wetdry)]*4); nid+=1      # Out.ar sums onto the dry bus (the app: AudioMerge)
    if not p.get('rev_on',True): p['rev']=dict(p['rev'],mix=0.0)
    sc.add(0.01,'/s_new','MicroSpace4',nid,1,0,'in',bus,'out',0)
    for k,v in p['rev'].items(): sc.add(0.01,'/n_setn',nid,k,4,*[float(v)]*4)
    sc.add(0.0,'/b_allocRead',0,inp,0,0); sc.add(LEAD,'/s_new','sgdPlay4',900,0,0,'out',16,'buf',0)
    sc.add(dur+LEAD,'/g_freeAll',0); sc.add(dur+LEAD+0.01,'/c_set',0,0)
    osc=out+'.osc'
    with open(osc,'wb') as f:
        for t,_,m in sorted(sc.ev,key=lambda e:(e[0],e[1])):
            b=bundle(t,[m]); f.write(struct.pack('>i',len(b))+b)
    E=SC+'/Extensions/'
    cmd=[SC+'/Scsynth/bin/scsynth','-N',osc,'_',out,'44100','WAV','float','-o','4','-U',SC+'/Scsynth/bin/plugins:'+E+'OceanodeAnalog:'+E+'OceanodePrimitives:'+E+'Oceanode','-a','4096','-m','262144']
    env=dict(os.environ); env['SC_SYNTHDEF_PATH']=HERE+'/qfx/defs'
    r=subprocess.run(cmd,capture_output=True,text=True,timeout=600,env=env)
    bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'not installed' in l]
    if bad: print(bad[:6])
    return p
if __name__=='__main__':
    p=run(sys.argv[1],sys.argv[2],int(sys.argv[3]) if len(sys.argv)>3 else 13); print(p)
