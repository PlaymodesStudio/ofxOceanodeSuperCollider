# Offline render of a graph of installed SynthDef builds (scsynth NRT), with the nodes' audio cables and Sync To Transport
import sys,os,struct,subprocess,numpy as np
W=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,W)
from nrtlib import msg,bundle,SC
from wavio import read
SR=44100; BLK=64; LEAD=0.5; BPM=80.0
DEFS=W+'/gdefs'
class G:
    """nodes run in the order they are added. cable(src,dst,param): src's Out bus mapped onto dst's audio-rate parameter"""
    def __init__(s,nch=2): s.ev=[]; s.nid=1000; s.bus=16; s.nch=nch; s.out={}; s.t=0.0
    def add(s,t,*m): s.ev.append((t,len(s.ev),msg(*m)))
    def newbus(s,n=None): b=s.bus; s.bus+=(n or s.nch); return b
    def node(s,name,defname,params=None,ins=None,out=None,sync=False,outname='out'):
        nid=s.nid; s.nid+=1; ob=s.newbus() if out is None else out; s.out[name]=(nid,ob)
        a=[defname,nid,1,0,outname,ob]
        for k,src in (ins or {}).items(): a+=[k,s.out[src][1] if isinstance(src,str) else src]
        s.add(s.t,'/s_new',*a)
        for k,v in (params or {}).items():
            v=list(v) if isinstance(v,(list,tuple,np.ndarray)) else [v]*s.nch
            s.add(s.t,'/n_setn',nid,k,len(v),*[float(x) for x in v])
        if sync:
            # Sync To Transport as scSynthdef sends it: the timeline's beat is 0 at LEAD; one anchor at a block boundary
            ta=4*BLK/SR; beat=(ta-LEAD)*BPM/60.0
            s.add(ta+1e-7,'/n_set',nid,'tsync',1.0,'tbpm',BPM,'trate',BPM/60.0,'tposhi',0.0,'tposlo',float(beat),'thard',1.0,'tanchor',1.0)
        return name
    def cable(s,src,dst,param):
        nid=s.out[dst][0]; s.add(s.t,'/n_set',nid,param+'_sel',1.0); s.add(s.t,'/n_mapan',nid,param+'_ar',s.out[src][1],s.nch)
    def play(s,path,bus):
        s.add(0.0,'/b_allocRead',0,os.path.abspath(path),0,0); s.add(LEAD,'/s_new','sgdPlay2',900,0,0,'out',bus,'buf',0)
    def render(s,out,dur):
        out=os.path.abspath(out); s.add(dur,'/g_freeAll',0); s.add(dur+0.01,'/c_set',0,0)
        with open(out+'.osc','wb') as f:
            for t,_,m in sorted(s.ev,key=lambda e:(e[0],e[1])):
                b=bundle(t,[m]); f.write(struct.pack('>i',len(b))+b)
        E=SC+'/Extensions/'
        cmd=[SC+'/Scsynth/bin/scsynth','-N',out+'.osc','_',out,str(SR),'WAV','float','-o',str(s.nch),'-U',SC+'/Scsynth/bin/plugins:'+E+'OceanodeAnalog:'+E+'OceanodePrimitives:'+E+'Oceanode:'+E+'PortedPlugins','-a','1024','-m','262144']
        env=dict(os.environ); env['SC_SYNTHDEF_PATH']=DEFS
        r=subprocess.run(cmd,capture_output=True,text=True,timeout=1200,env=env,cwd=W+'/nrt')
        bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'not installed' in l or 'not found' in l]
        if bad: print(bad[:6])
        return r
def load(path):
    x,_=read(path); return x[int(LEAD*SR):]
