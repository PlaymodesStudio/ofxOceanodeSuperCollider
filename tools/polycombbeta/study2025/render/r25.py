# r25.py out.wav [note] [dur] : POLYCOMB_2025_8ch (the user's REAPER state) through VSTPlugin offline, one held note, 8 outputs
import sys,os,struct,subprocess
sys.path.insert(0,'/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust')
from nrtlib import msg,bundle
SC=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Supercollider')
P=os.environ.get('P25_WORK') or os.path.dirname(os.path.abspath(__file__))   # defs/ (compiled from defs.scd) and renders
def render(out,note=60,dur=16.0,hold=8.0,preset=os.path.join(os.path.dirname(os.path.abspath(__file__)),'p25.vstpreset'),bpm=120.0,lead=0.5,nch=8,extra=()):
    ev=[]; u=lambda t,cmd,*a: ev.append((t,msg('/u_cmd',1000,1,cmd,*a)))
    ev.append((0.0,msg('/s_new','p25I%d'%nch,1000,0,0,'out',0)))
    u(0.0,'/open','Reaktor 6.vst3',0,0,0)
    u(0.0,'/program_read',preset,0)
    u(0.0,'/tempo',bpm); u(0.0,'/transport_set',0.0); u(0.0,'/transport_play',1)
    for t,cmd,a in extra: u(t,cmd,*a)
    u(lead,'/midi_msg',bytes([0x90,note,100]),0.0); u(lead+hold,'/midi_msg',bytes([0x80,note,64]),0.0)
    ev.append((dur,msg('/g_freeAll',0))); ev.append((dur+0.01,msg('/c_set',0,0)))
    with open(out+'.osc','wb') as f:
        for t,m in sorted(ev,key=lambda e:e[0]):
            b=bundle(t,[m]); f.write(struct.pack('>i',len(b))+b)
    env=dict(os.environ); env['SC_SYNTHDEF_PATH']=P+'/defs'
    r=subprocess.run([SC+'/Scsynth/bin/scsynth','-N',out+'.osc','_',out,'44100','WAV','float','-o',str(nch),'-U',SC+'/Scsynth/bin/plugins:'+SC+'/Extensions/VSTPlugin/plugins','-a','4096','-m','262144'],capture_output=True,text=True,timeout=900,env=env,cwd=P)
    bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'ould not' in l]
    return r.returncode,bad
if __name__=='__main__':
    print(render(sys.argv[1],int(sys.argv[2]) if len(sys.argv)>2 else 60,float(sys.argv[3]) if len(sys.argv)>3 else 16.0))
