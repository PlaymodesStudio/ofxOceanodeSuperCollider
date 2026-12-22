# PolycombBetaBox over the song (96..216 s) with the track's notes and the six automated knobs given their raw REAPER values
# (the SynthDef takes the ensemble's own 0..1 ranges). -> pc/beta_song<A|B><tag>.wav, compared with pcsong_ref.py's Reaktor render.
import sys,os,json,numpy as np,beta
from tracks import TS,envval
T0,T1=96.0,216.0
KNOBS={'cut':'Comb_oscillator:POST-CUT:Cut / Reaktor 6','viba':'Global Pitch:VibA / Reaktor 6','vibf':'Global Pitch:VibF / Reaktor 6',
       'fine':'Global Pitch:fine / Reaktor 6','bend':'Global Pitch:bend / Reaktor 6','detune':'Global Pitch:Detune / Reaktor 6'}
def render(which,over=None,tag=''):
    idx={'A':13,'B':14}[which]; tr=TS[idx-1]; notes=sorted((a,p) for a,b,p,v in tr['notes'] if b>T0 and a<T1); auto=[]; last={}
    for t in np.arange(T0,T1,0.02):
        vals={k:float(envval((str(idx),e),np.array([t]))[0]) for k,e in KNOBS.items()}
        vals['pitch']=float([p for a,p in notes if a<=t+1e-6][-1] if notes[0][0]<=t+1e-6 else notes[0][1])
        for k,v in vals.items():
            v=round(v,4)
            if last.get(k)!=v: last[k]=v; auto.append((t-T0,k,v))
    p=beta.state(which,over); out='pc/beta_song%s%s.wav'%(which,tag); beta.render(p,auto,T1-T0,out)
    return out          # (the file starts 0.05 s before 96 s: the SynthDef's lead in beta.render)
if __name__=='__main__':
    over={a.split('=')[0]:float(a.split('=')[1]) for a in sys.argv[3:]}; print(render(sys.argv[1],over,sys.argv[2] if len(sys.argv)>2 else ''))
