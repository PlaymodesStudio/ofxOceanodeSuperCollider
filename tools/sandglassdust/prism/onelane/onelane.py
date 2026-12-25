# The one-lane PRISM design (macros/prism_design.py) rendered offline (scsynth -N), driven as the app drives it: the note track
# allocates 6 voices (computePianoVoicing), the Formula's outputs are sent to the synths when a note starts or ends (optionally on
# the app's frame grid), the resonators' arrays with their 1/30 s lag (built into CustomResonatorFreqs).
import sys,os,numpy as np
from scr import *
sys.path.insert(0,'/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust/macros')
import prism_design as PD
V=PD.V; NP=PD.NP
B=dict(envd=176,env=16,noise=32,imp=48,exc=64,hp=80,lp=96,res=112,mono=128,st=144,rev=148,clip=152,cube=156,c3=160,sub=164)
def allocate(notes,voices=V,eps=1e-6,min_len=0.0):
    """notes [(start, dur, pitch, vel)] -> [(start, open, end, slot, pitch, vel)] as the timeline's computePianoVoicing (no kit):
    the free slot free the longest, else the slot whose note started first (that note ends there). open = start, or start +
    the retrigger gap when the slot was still busy at the start."""
    order=sorted(range(len(notes)),key=lambda i:(notes[i][0],notes[i][2]))
    end=[n[0]+max(min_len,n[1]) for n in notes]; cur=[-1]*voices; fs=[-np.inf]*voices; slot=[-1]*len(notes); rt=[0]*len(notes)
    for n in order:
        st=notes[n][0]; ch=-1
        for s in range(voices):
            free= True if cur[s]<0 else end[cur[s]]<=st+eps
            if not free: continue
            since=fs[s] if cur[s]<0 else end[cur[s]]
            best=0.0 if ch<0 else (fs[ch] if cur[ch]<0 else end[cur[ch]])
            if ch<0 or since<best-eps: ch=s
        if ch<0:
            sa=lambda s: -np.inf if cur[s]<0 else notes[cur[s]][0]
            for s in range(voices):
                if ch<0 or sa(s)<sa(ch)-eps: ch=s
        prev=cur[ch]
        if prev>=0:
            if end[prev]>st: end[prev]=max(notes[prev][0],st)
            if end[prev]>=st-eps: rt[n]=1
            fs[ch]=end[prev]
        cur[ch]=n; slot[n]=ch
    return [(notes[i][0],end[i],slot[i],notes[i][2],notes[i][3],rt[i]) for i in range(len(notes))]
class OneLane:
    def __init__(s,g,t=0.01,out=0,stage='full',decay=1.0,bright=0.0,level=1.0,rev=None,t_rev=None,exc_delay=PD.ONSET_DELAY,compensate=True):
        """stage: 'dry' = the voices summed (no reverb, no clip) on 2 channels; 'full' = with reverb, soft clip and Level"""
        s.g=g; s.stage=stage; s.decay=decay; s.bright=bright; s.onset=exc_delay; s.shift=exc_delay/1000.0 if compensate else 0.0   # analysis: events moved earlier by the onset delay
        s.pitch=[60.0]*V; s.gate=[0.0]*V; s.vel=[1.0]*V
        a=PD.arrays(s.pitch,s.gate,s.vel,decay,bright,exc_delay); vec=lambda x:[float(x)]*V
        s.env=g.synth(t,'EventADSR%d'%V,dict(out=B['env']),dict(trigger=vec(0),gate=vec(1),attack=vec(0.01),decay=list(a['tau']),sustain=vec(0),release=vec(1),peak=vec(1)))
        eb=B['env']
        if exc_delay>0: s.dly=g.synth(t,'Delay%d'%V,{'in':B['env'],'out':B['envd']},dict(delayms=vec(exc_delay),mix=vec(1))); eb=B['envd']
        s.noise=g.synth(t,'Noise%d@type0'%V,dict(out=B['noise'],levels_sel=1),dict(density=vec(0.5),levels=vec(0)))
        g.add(t,'/n_mapan',s.noise,'levels_ar',eb,V)
        s.impg=g.synth(t,'LinearGain%d'%V,{'in':eb,'out':B['imp']},dict(gain=vec(PD.T['imp'])))
        s.merge=g.synth(t,'AudioMerge%d_2'%V,dict(in1=B['noise'],in2=B['imp'],out=B['exc']))
        s.hp=g.synth(t,'HPF%d'%V,{'in':B['exc'],'out':B['hp']},dict(freq=list(a['hp']),drywet=vec(1)))
        s.lp=g.synth(t,'LPF%d'%V,{'in':B['hp'],'out':B['lp']},dict(freq=list(a['lp']),drywet=vec(1)))
        s.res=g.synth(t,'CustomResonatorFreqs%d_%d'%(V,NP),{'in':B['lp'],'out':B['res']},dict(freqarray=list(a['freqs']),decayarray=list(a['decays']),amparray=list(a['amps']),levels=vec(1),mix=vec(1),send=vec(1)))
        s.mono=g.synth(t,'ChannelMapper%d'%V,{'in':B['res'],'out':B['mono']},dict(mapping=vec(1),gaincomp=vec(0)))
        last=B['st'] if stage=='full' else out
        s.dup=g.synth(t,'ChannelDuplicator2',{'in':B['mono'],'out':last},dict(idx=[0,0]))
        if stage!='full': return
        r=dict(PD.REVERB); r.update(rev or {})
        s.rev=g.synth(t if t_rev is None else t_rev,'MetaVerb2',dict(**{'in':last,'out':B['rev']},**r),action=3 if t_rev is not None else 1,target=s.dup if t_rev is not None else 0)
        s.c1=g.synth(t,'ClipMinMax2',{'in':B['rev'],'out':B['clip']},dict(min=[-1.5,-1.5],max=[1.5,1.5]))
        s.c2=g.synth(t,'UnaryOps2',{'in':B['clip'],'out':B['cube']},dict(operation=[4,4]))
        s.c3=g.synth(t,'LinearGain2',{'in':B['cube'],'out':B['c3']},dict(gain=[4/27.0,4/27.0]))
        s.c4=g.synth(t,'Arithmetic2@operation1',dict(in1=B['clip'],in2=B['c3'],out=B['sub']))
        s.out=g.synth(t,'LinearGain2',{'in':B['sub'],'out':out},dict(gain=[level,level]))
    def send(s,t,which=('freqs','decays','amps','trig','tau','hp','lp')):
        a=PD.arrays(s.pitch,s.gate,s.vel,s.decay,s.bright,s.onset); g=s.g
        if 'freqs' in which: g.set(t,s.res,'freqarray',list(a['freqs']))
        if 'decays' in which: g.set(t,s.res,'decayarray',list(a['decays']))
        if 'amps' in which: g.set(t,s.res,'amparray',list(a['amps']))
        if 'trig' in which: g.set(t,s.env,'trigger',list(a['trig']))
        if 'tau' in which: g.set(t,s.env,'decay',list(a['tau']))
        if 'hp' in which: g.set(t,s.hp,'freq',list(a['hp']))
        if 'lp' in which: g.set(t,s.lp,'freq',list(a['lp']))
    def events(s,notes,fps=None,gap=0.75/48,voices=V,pretune=None,prewhich=('freqs','decays','amps','tau','hp','lp')):
        """notes [(start s, dur s, pitch, vel 0..1)]. fps: values reach the synths on the app's frame grid (None: exactly).
        gap: the timeline's retrigger gap (1/48 beat at 80 BPM). pretune: seconds before each note-on to send its pitch alone (a test
        of what the arrays' lag costs: the voice is already retuned when the burst starts)."""
        q=(lambda t: np.ceil(t*fps-1e-9)/fps-s.shift) if fps else (lambda t: t-s.shift)
        ev=[]
        for st,en,sl,p,v,rt in allocate(notes,voices):
            op=st+gap if rt else st
            ev.append((q(op),1,sl,p,v)); ev.append((q(en),0,sl,p,v))
            if pretune: ev.append((q(op)-pretune,2,sl,p,v))
        for t,kind,sl,p,v in sorted(ev,key=lambda e:(e[0],e[1])):
            if kind==2: s.pitch[sl]=float(p); s.vel[sl]=float(v); s.send(t,prewhich); continue
            if kind==1: s.pitch[sl]=float(p); s.vel[sl]=float(v); s.gate[sl]=1.0
            else:
                if s.pitch[sl]!=float(p): continue          # the slot plays another note now
                s.gate[sl]=0.0
            s.send(t)
