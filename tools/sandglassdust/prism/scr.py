# Offline renders of SynthDef graphs (scsynth -N), all files inside this folder
import os,struct,subprocess,numpy as np
from nrtlib import msg,bundle,SC
from wavio import read
import wf
W=os.path.dirname(os.path.abspath(__file__)); SR=44100
class G:
    def __init__(s,seed=None):
        s.ev=[]; s.nid=1000; s.buf=0
        if seed is not None: s.add(0.0,'/s_new','prSeed',999,0,0,'seed',int(seed))
    def add(s,t,*m): s.ev.append((t,len(s.ev),msg(*m)))
    def synth(s,t,name,ctl=None,vec=None,action=1,target=0):
        """new synth at the tail (so later synths read what earlier ones wrote); ctl: scalar controls, vec: vector controls"""
        nid=s.nid; s.nid+=1; a=[]
        for k,v in (ctl or {}).items(): a+=[k,float(v)]
        s.add(t,'/s_new',name,nid,action,target,*a)
        for k,v in (vec or {}).items(): s.add(t,'/n_setn',nid,k,len(v),*[float(x) for x in v])
        return nid
    def set(s,t,nid,k,v):
        if isinstance(v,(list,tuple,np.ndarray)): s.add(t,'/n_setn',nid,k,len(v),*[float(x) for x in v])
        else: s.add(t,'/n_set',nid,k,float(v))
    def play(s,t,path,out,defname='prPlay1',amp=1.0,action=0):
        b=s.buf; s.buf+=1; s.add(0.0,'/b_allocRead',b,path,0,0)
        nid=s.nid; s.nid+=1; s.add(t,'/s_new',defname,nid,action,0,'out',out,'buf',b,'amp',float(amp)); return nid
    def render(s,out,dur,nch=2,defdir=None):
        s.add(dur,'/g_freeAll',0); s.add(dur+0.01,'/c_set',0,0)
        with open(out+'.osc','wb') as f:
            for t,_,m in sorted(s.ev,key=lambda e:(e[0],e[1])):
                b=bundle(t,[m]); f.write(struct.pack('>i',len(b))+b)
        E=SC+'/Extensions/'
        cmd=[SC+'/Scsynth/bin/scsynth','-N',out+'.osc','_',out,str(SR),'WAV','float','-o',str(nch),'-U',SC+'/Scsynth/bin/plugins:'+E+'OceanodeAnalog:'+E+'OceanodePrimitives:'+E+'Oceanode','-a','4096','-m','262144','-n','4096']
        env=dict(os.environ); env['SC_SYNTHDEF_PATH']=defdir or W+'/scdefs'
        r=subprocess.run(cmd,capture_output=True,text=True,timeout=3600,env=env,cwd=W+'/nrt')
        bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'not installed' in l or 'not found' in l]
        if bad: print(bad[:6])
        return read(out)[0]
