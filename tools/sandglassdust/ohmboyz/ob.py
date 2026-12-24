# OhmBoyz (track 11 state) offline: a stereo wav through the plugin with the saved state
import sys,os,json,numpy as np
W=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,W)
from nrtlib import *
from wavio import read
import wf
LEAD=0.5; SR=44100
KEY='/Library/Audio/Plug-Ins/VST3/OhmBoyz Infinity.vst3'
PRESET=W+'/presets/11_fx2.vstpreset'
def transport(sc,node,d,t,beat0=80.0,bpm=80.0,play=1):
    sc.ucmd(t,node,d,'/tempo',float(bpm))
    sc.ucmd(t,node,d,'/transport_set',float(beat0-LEAD/(60.0/bpm)))
    sc.ucmd(t,node,d,'/transport_play',int(play))
def run(inp,out,preset=PRESET,params=(),beat0=80.0,bpm=80.0,play=1,tail=0.0,sets=()):
    """sets: [(time, index, normalized value)] sent with /set"""
    inp=os.path.abspath(inp); out=os.path.abspath(out); sc=Score(); loaddefs(sc); x,_=read(inp); dur=len(x)/SR+tail
    sc.vst(1000,'sgdF22',KEY,preset,inbus=16,outbus=0,t=0.0); transport(sc,1000,'sgdF22',0.0,beat0,bpm,play)
    for i,v in params: sc.ucmd(0.1,1000,'sgdF22','/set',int(i),float(v))
    for t,i,v in sets: sc.ucmd(float(t),1000,'sgdF22','/set',int(i),float(v))
    sc.add(0.0,'/b_allocRead',0,inp,0,0)
    sc.add(LEAD,'/s_new','sgdPlay2',900,0,0,'out',16,'buf',0)
    r=sc.render(out,dur+LEAD,nch=2)
    bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'ould not' in l]
    if bad: print(bad[:5])
    return r
def load(path):
    x,_=read(path); return x[int(LEAD*SR):]
def patch(out,edits=(),mods=None,macros=None):
    """a copy of the state with settings changed, same byte length (the JSON is padded with spaces)"""
    b=open(PRESET,'rb').read(); i=b.find(b'{'); depth=0
    for j in range(i,len(b)):
        if b[j:j+1]==b'{': depth+=1
        elif b[j:j+1]==b'}':
            depth-=1
            if depth==0: break
    js=json.loads(b[i:j+1].decode()); n=j+1-i
    for k,v in edits: js['settings'][str(k)]=v
    if mods is not None: js['settings']['modulations']=mods(js['settings']['modulations'])
    if macros is not None: js['settings']['macros']=macros(js['settings']['macros'])
    s=json.dumps(js,separators=(',',':')).encode()
    assert len(s)<=n,(len(s),n)
    s=s[:-1]+b' '*(n-len(s))+b'}'
    open(out,'wb').write(b[:i]+s+b[j+1:]); return out
if __name__=='__main__':
    r=run(sys.argv[1],sys.argv[2]); print(r.returncode, r.stdout[-600:])
