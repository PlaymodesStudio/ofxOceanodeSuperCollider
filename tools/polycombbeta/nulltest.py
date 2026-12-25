# Old build against new build of PolycombBetaBox4 on bank presets: same controls, same note, sample difference
import sys,os,json,struct,subprocess,numpy as np
R='/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider'
sys.path.insert(0,R+'/tools/polycombbeta'); sys.path.insert(0,R+'/tools/sandglassdust'); import bank
from nrtlib import bundle
sys.path.insert(0,R+'/tools/polycombbeta/pitchdesign')
from nullrender import msg          # (OSC arrays)
from pvmod_test import for_build    # a build since the pitch map takes the old pitch controls as arrays
SC=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider')
S=os.path.dirname(os.path.abspath(__file__)); SR=44100
BY={c['key']:c for c in bank.sound_controls()+bank.legacy_pitch_controls()}
def render(defdir,out,controls,ext=None,dur=5.0,note=57):
    ev=[]
    ev.append((0.0,msg('/s_new','pcbSeed',999,0,0)))        # the server's random generator from a fixed seed: two runs draw the same
    args=['PolycombBetaBox4',1000,0,0,'out',0,'gate',0.0,'pitch',float(note)]
    for k,v in for_build(defdir,'PolycombBetaBox4',controls).items(): args+=[k,[float(x) for x in v] if isinstance(v,(list,tuple)) else float(v)]
    ev.append((0.05,msg('/s_new',*args)))
    if ext is not None: ev.append((0.05,msg('/n_setn',1000,'ext',len(ext),*[float(x) for x in ext])))
    ev.append((0.2,msg('/n_set',1000,'gate',1.0))); ev.append((dur-2.0,msg('/n_set',1000,'gate',0.0)))
    ev.append((dur,msg('/g_freeAll',0))); ev.append((dur+0.01,msg('/c_set',0,0)))
    with open(out+'.osc','wb') as f:
        for t,m in ev:
            b=bundle(t,[m]); f.write(struct.pack('>i',len(b))+b)
    E=SC+'/Extensions/'
    cmd=[SC+'/Scsynth/bin/scsynth','-N',out+'.osc','_',out,'44100','WAV','float','-o','4','-U',SC+'/Scsynth/bin/plugins:'+E+'OceanodeAnalog:'+E+'OceanodePrimitives:'+E+'Oceanode','-m','262144']
    env=dict(os.environ); env['SC_SYNTHDEF_PATH']=defdir
    r=subprocess.run(cmd,capture_output=True,text=True,timeout=600,env=env)
    bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l]
    if bad: print(bad[:3])
    b=open(out,'rb').read(); i=b.index(b'data'); return np.frombuffer(b[i+8:],'<f4').reshape(-1,4)
def slots():
    out=[]
    for bn in ('SELECTED','Bank 2','2018'):
        import census   # (the banks as the older controls: census.BANKS)
        j=json.load(open(str(census.BANKS)+'/%s.json'%bn))
        for i,s in enumerate(j['slots']):
            if s: out.append((bn,i,s))
    return out
def controls_of(slot): return {BY[k]['sc']:v for k,v in slot.items() if k in BY and BY[k]['sc']!='bpm'}
if __name__=='__main__':
    step=int(sys.argv[1]) if len(sys.argv)>1 else 9
    allslots=slots(); worst=0; n=0
    for bn,i,s in allslots[::step]:
        c=controls_of(s)
        a=render(S+'/out_base/PolycombBetaBox',S+'/a.wav',c); b=render(S+'/out_new/PolycombBetaBox',S+'/b.wav',c)
        m=min(len(a),len(b)); d=float(np.abs(a[:m]-b[:m]).max()); pk=float(np.abs(a).max()); worst=max(worst,d); n+=1
        print('%-9s %3d %-28s peak %.4f  max |new-old| %g'%(bn,i,str(s.get('name'))[:28],pk,d),flush=True)
    print('presets',n,'of',len(allslots),'worst difference',worst)
