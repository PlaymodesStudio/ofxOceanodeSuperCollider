# PolyComb A / B on PolyCombBox over the song (96..216 s), offline: the converted slot + overrides, the track's notes through the
# node's pitch maps, and the six automated parameters as preset 204 maps them. 4 speakers, before the quad effect and the fader.
#   pcsong.py <A|B> '<overrides json>' [tag]     -> pc/song<A|B><tag>.wav      (cwd: scratchpad sgd)
import os,sys,json,io,contextlib,shutil,numpy as np,pcrender,pcmap,pcab
from tracks import TS,envval
T0,T1=96.0,216.0
def build(which,over,cut,vibscale=1.0,n=16):
    idx={'A':13,'B':14}[which]; tr=TS[idx-1]; ev=lambda name: (lambda t: envval((str(idx),name),t))
    vibA,vibF,fine,bend,det,cutv=[ev(n) for n in ('Global Pitch:VibA / Reaktor 6','Global Pitch:VibF / Reaktor 6','Global Pitch:fine / Reaktor 6','Global Pitch:bend / Reaktor 6','Global Pitch:Detune / Reaktor 6','Comb_oscillator:POST-CUT:Cut / Reaktor 6')]
    s=json.load(open('polycomb/polycomb%s_converted.json'%which))['slots'][0]; c=dict(s['controls']); c.update(pcab.BASE[which]); c.update(over)
    base=s['controls']['Vib_Amount']; notes=sorted((a,p) for a,b,p,v in tr['notes'] if b>T0 and a<T1); auto=[]; last={}
    def put(t,name,k,ctl,vals):
        key=(name,k,ctl); vals=[round(float(v),4) for v in vals]
        if last.get(key)!=vals: last[key]=vals; auto.append((t-T0,name,k,ctl,vals))
    for t in np.arange(T0,T1,0.05):
        ta=np.array([t]); note=[p for a,p in notes if a<=t+1e-6][-1] if notes[0][0]<=t+1e-6 else notes[0][1]
        o,k=pcmap.pitches(c,note,n); tp=24.0*(bend(ta)[0]-0.5)+2.0*(fine(ta)[0]-0.5); d=float(np.clip(det(ta)[0],0,1))
        put(t,'PCPitch%d'%n,0,'pitch',o); put(t,'PCPitch%d'%n,0,'transpose',[tp]); put(t,'PCPitch%d'%n,0,'detune',[d])
        put(t,'PCPitch%d'%n,0,'vibamt',[min(2.0,base+0.4*vibscale*vibA(ta)[0])]); put(t,'PCPitch%d'%n,0,'vibrate',[0.06+15.85*vibF(ta)[0]])   # depth and rate measured on the Reaktor song render (pcvib.py)
        put(t,'PCCombR%d'%n,0,'combpitch',k); put(t,'PCCombR%d'%n,0,'combtranspose',[tp]); put(t,'PCCombR%d'%n,0,'combdetune',[d])
        put(t,'PCFilterR%d'%n,1,'cutoff',[min(135.0,cut[0]+cut[1]*cutv(ta)[0])])
    o,k=pcmap.pitches(c,notes[0][1],n); c['_Osc_Pitches']=[float(v) for v in o]; c['Comb_Mode']=1; c['Comb_Pitch']=[float(v) for v in k]
    c['_Auto']=auto; c['_Channels']=4; return dict(s,controls=c),len(auto)
def render(which,over,cut,tag='',n=16,**kw):
    s,na=build(which,over,cut,n=n,**kw); out='pc/song%s%s_%d'%(which,tag,os.getpid())
    with contextlib.redirect_stdout(io.StringIO()): pcrender.render(s,57,80,n,(T1-T0)/0.9,out)
    dst='pc/song%s%s.wav'%(which,tag); shutil.move(out+'/bank.wav',dst); shutil.rmtree(out,ignore_errors=True); return dst
if __name__=='__main__':
    which=sys.argv[1]; over=json.loads(sys.argv[2]); cut=over.pop('_cut'); n=over.pop('_voices',16); print(render(which,over,cut,sys.argv[3] if len(sys.argv)>3 else '',n=n))
