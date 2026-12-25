import struct,subprocess,os
SC=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider')
HERE=os.environ.get('RHYTHM_W') or os.getcwd()     # the work folder setup.sh made (run the scripts from it)
IDX={'rkF22':2,'rkI2':1,'rkI4':1}
def pad(b): return b+b'\0'*((4-len(b)%4)%4)
def s(x): return pad(x.encode()+b'\0')
def msg(addr,*args):
    tags=',';data=b''
    for a in args:
        if isinstance(a,bool): a=int(a)
        if isinstance(a,int): tags+='i';data+=struct.pack('>i',a)
        elif isinstance(a,float): tags+='f';data+=struct.pack('>f',a)
        elif isinstance(a,str): tags+='s';data+=s(a)
        elif isinstance(a,(bytes,bytearray)): tags+='b';data+=struct.pack('>i',len(a))+pad(bytes(a))
    return s(addr)+s(tags)+data
def bundle(t,msgs):
    tt=struct.pack('>Q',int(round(t*2**32)))
    b=b'#bundle\0'+tt
    for m in msgs: b+=struct.pack('>i',len(m))+m
    return b
class Score:
    def __init__(s): s.ev=[]
    def add(s,t,*m): s.ev.append((t,len(s.ev),msg(*m)))
    def ucmd(s,t,node,defname,cmd,*a): s.add(t,'/u_cmd',node,IDX[defname],cmd,*a)
    def vst(s,node,defname,key,preset=None,inbus=0,outbus=0,t=0.0,target=0,action=1):
        s.add(t,'/s_new',defname,node,action,target,'in',inbus,'out',outbus)
        s.ucmd(t,node,defname,'/open',key,0,0,0)
        if preset: s.ucmd(t,node,defname,'/program_read',preset,0)
    def note(s,node,defname,t,dur,pitch,vel,ch=0):
        s.ucmd(t,node,defname,'/midi_msg',bytes([0x90|ch,pitch,vel]),0.0)
        s.ucmd(t+dur,node,defname,'/midi_msg',bytes([0x80|ch,pitch,64]),0.0)
    def render(s,out,dur,nch=4,sr=44100):
        s.add(dur,'/g_freeAll',0); s.add(dur+0.01,'/c_set',0,0)
        ev=sorted(s.ev,key=lambda e:(e[0],e[1]))
        osc=out+'.osc'
        with open(osc,'wb') as f:
            for t,_,m in ev:
                b=bundle(t,[m]); f.write(struct.pack('>i',len(b))+b)
        cmd=[SC+'/Scsynth/bin/scsynth','-N',osc,'_',out,str(sr),'WAV','float','-o',str(nch),'-U',SC+'/Scsynth/bin/plugins:'+SC+'/Extensions/VSTPlugin/plugins:'+SC+'/Extensions/OceanodeAnalog:'+SC+'/Extensions/OceanodePrimitives','-a','4096','-m','262144']
        env=dict(os.environ); env['SC_SYNTHDEF_PATH']=HERE+'/nrt/emptydefs'
        r=subprocess.run(cmd,capture_output=True,text=True,timeout=3600,cwd=HERE+'/nrt',env=env)
        return r
def loaddefs(sc):
    for n in os.listdir(HERE+'/nrt/defs'):
        if n.endswith('.scsyndef'): sc.add(0.0,'/d_recv',open(HERE+'/nrt/defs/'+n,'rb').read())
import sys,numpy as np
sys.path.insert(0,'/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust')
from wavio import read
LEAD=0.5; SR=44100
def transport(sc,node,d,t=0.0,t0=60.0):
    sc.ucmd(t,node,d,'/tempo',80.0)
    sc.ucmd(t,node,d,'/transport_set',t0*80/60.0-LEAD/0.75)
    sc.ucmd(t,node,d,'/transport_play',1)
def load(path): x,_=read(path); return x[int(LEAD*SR):]
