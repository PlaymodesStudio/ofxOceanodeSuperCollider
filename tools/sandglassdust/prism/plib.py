import sys,os,json,numpy as np
W=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,W)
from nrtlib import *
from wavio import read
import wf
LEAD=0.5; SR=44100; T0=60.0; T1=216.0
TR=json.load(open(W+'/track11.json'))
NOTES=[tuple(n) for n in TR['notes'] if n[1]>T0 and n[0]<T1]
PRESET=W+'/presets/11_fx1.vstpreset'; KEY='Reaktor 6.vst3'
def transport(sc,node,d,t):
    sc.ucmd(t,node,d,'/tempo',80.0); sc.ucmd(t,node,d,'/transport_set',80.0-LEAD/0.75); sc.ucmd(t,node,d,'/transport_play',1)
def prism(notes,out,dur,preset=PRESET,tp=True,nch=2):
    """notes: (t, dur, pitch, vel) with t from 0 (LEAD added). Returns the wav without the lead."""
    sc=Score(); loaddefs(sc)
    sc.vst(1000,'sgdI2',KEY,preset,outbus=0,t=0.0)
    if tp: transport(sc,1000,'sgdI2',0.0)
    for t,d,p,v in notes: sc.note(1000,'sgdI2',t+LEAD,d,int(p),int(v))
    r=sc.render(out,dur+LEAD,nch=nch)
    bad=[l for l in (r.stdout+r.stderr).split('\n') if 'FAIL' in l or 'rror' in l or 'not installed' in l]
    if bad: print(bad[:6])
    x,_=read(out); return x[int(LEAD*SR):]
def db(x): return 20*np.log10(np.abs(x)+1e-12)
def rms(x): return np.sqrt((np.asarray(x)**2).mean(0))
