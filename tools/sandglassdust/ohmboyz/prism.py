# The track's instrument (Reaktor Prism, saved state, the track's notes) rendered alone, project 60..216 s -> prism_dry.wav (stereo)
import sys,os,json
W=os.path.dirname(os.path.abspath(__file__)); R='/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust'
sys.path.insert(0,W); sys.path.append(R)
from nrtlib import *
import nrtlib; nrtlib.IDX['sgdI2']=1
LEAD=0.5; T0,T1=60.0,216.0
def notes():
    if os.path.exists(W+'/notes11.json'): return json.load(open(W+'/notes11.json'))
    import model
    M,TS=model.build(W+'/presets_model'); t=[t for t in TS if t['idx']==11][0]; json.dump(t['notes'],open(W+'/notes11.json','w')); return t['notes']
def run(out=W+'/prism_dry.wav',t1=T1):
    sc=Score(); loaddefs(sc); d='sgdI2'
    sc.vst(1000,d,'Reaktor 6.vst3',W+'/presets/11_fx1.vstpreset',outbus=0,t=0.0)
    sc.ucmd(0.0,1000,d,'/tempo',80.0); sc.ucmd(0.0,1000,d,'/transport_set',80.0-LEAD/0.75); sc.ucmd(0.0,1000,d,'/transport_play',1)
    for a,b,p,v in notes():
        if b<=T0 or a>=t1: continue
        a=max(a,T0); sc.note(1000,d,a-T0+LEAD,b-a,p,v)
    r=sc.render(out,t1-T0+LEAD,nch=2); print(r.returncode,[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l][:5])
if __name__=='__main__': run()
