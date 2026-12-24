# The graph of existing SynthDefs that stands for Prism on track 11, rendered offline (scsynth -N)
#   EventADSR15 (exciter envelope) -> Noise15 (white, level = envelope)  \
#                                  -> LinearGain15 (x IMP)               -> AudioMerge15_2 -> CustomResonatorFreqs15_18
#   -> LinearGain15 (gain = "alive" EventADSR15: cuts a voice Prism takes away) -> ChannelMapper15 (sum on channel 1) -> ChannelDuplicator2
#   -> MetaVerb2 -> soft clip: ClipMinMax2 (+-1.5) -> [UnaryOps2 Cube -> LinearGain2 4/27] -> Arithmetic2 Subtract
from scr import *
import pmodel
V=len(pmodel.VOICES); NP=pmodel.NP
REV=dict(size=0.73,locut=0.305,hicut=0.555,mix=0.65)
B=dict(hp=176,lp=192,env=16,noise=32,imp=48,exc=64,res=80,alive=96,vca=112,mono=128,st=144,rev=148,clip=152,cube=156,c3=160)
class Prism:
    def __init__(s,g,table=None,t=0.01,out=0,stage='full',exc=None,imp=None,rev=None,clip=True,filt=None,t_rev=None):
        """stage: 'res' = the resonator channels on out, 'dry' = mono sum on 2 channels (+ soft clip), 'full' = with the reverb"""
        filt=pmodel.FILT if filt is None else filt
        tb=table or pmodel.table(filt=filt); s.tb=tb; exc=exc or pmodel.EXC; imp=pmodel.IMP if imp is None else imp; s.g=g
        vec=lambda v:[float(v)]*V
        s.env=g.synth(t,'EventADSR%d'%V,dict(out=B['env']),dict(trigger=vec(0),gate=vec(0),attack=vec(exc['attack']),decay=vec(exc['decay']),sustain=vec(exc['sustain']),release=vec(exc['release']),peak=vec(exc['peak'])))
        s.noise=g.synth(t,'Noise%d@type0'%V,dict(out=B['noise'],levels_sel=1),dict(density=vec(0.5),levels=vec(0)))
        g.add(t,'/n_mapan',s.noise,'levels_ar',B['env'],V)
        s.impg=g.synth(t,'LinearGain%d'%V,{'in':B['env'],'out':B['imp']},dict(gain=vec(imp)))
        s.merge=g.synth(t,'AudioMerge%d_2'%V,dict(in1=B['noise'],in2=B['imp'],out=B['exc'])); x=B['exc']
        if filt.get('hp'): s.hp=g.synth(t,'HPF%d'%V,{'in':x,'out':B['hp']},dict(freq=[filt['hp']*v['f0'] for v in tb],drywet=vec(1))); x=B['hp']
        if filt.get('lp'): s.lp=g.synth(t,'LPF%d'%V,{'in':x,'out':B['lp']},dict(freq=[min(20000.0,filt['lp']*v['f0']) for v in tb],drywet=vec(1))); x=B['lp']
        # arrays are channel by channel: [voice 0 partials..., voice 1 partials...]
        fr=[x for v in tb for x in v['freq']]; dc=[x for v in tb for x in v['t60']]; am=[x for v in tb for x in v['amp']]
        s.res=g.synth(t,'CustomResonatorFreqs%d_%d'%(V,NP),{'in':x,'out':B['res'] if stage!='res' else out},dict(freqarray=fr,decayarray=dc,amparray=am,levels=vec(1),mix=vec(1),send=vec(1)))
        s.stage=stage
        if stage=='res': return
        s.alive=g.synth(t,'EventADSR%d'%V,dict(out=B['alive']),dict(trigger=vec(0),gate=vec(0),attack=vec(0.01),decay=vec(100.0),sustain=vec(1.0),release=vec(1.0),peak=vec(1.0)))
        s.vca=g.synth(t,'LinearGain%d'%V,{'in':B['res'],'out':B['vca'],'gain_sel':1},dict(gain=vec(1)))
        g.add(t,'/n_mapan',s.vca,'gain_ar',B['alive'],V)
        s.mono=g.synth(t,'ChannelMapper%d'%V,{'in':B['vca'],'out':B['mono']},dict(mapping=vec(1),gaincomp=vec(0)))
        last=B['st']; s.dup=g.synth(t,'ChannelDuplicator2',{'in':B['mono'],'out':last},dict(idx=[0,0]))
        if stage=='full':
            r=dict(REV); r.update(rev or {}); s.rev=g.synth(t if t_rev is None else t_rev,'MetaVerb2',dict(**{'in':last,'out':B['rev']},**r),action=3 if t_rev is not None else 1,target=s.dup if t_rev is not None else 0); last=B['rev']
        if clip:
            s.c1=g.synth(t,'ClipMinMax2',{'in':last,'out':B['clip']},dict(min=[-1.5,-1.5],max=[1.5,1.5]))
            s.c2=g.synth(t,'UnaryOps2',{'in':B['clip'],'out':B['cube']},dict(operation=[4,4]))
            s.c3=g.synth(t,'LinearGain2',{'in':B['cube'],'out':B['c3']},dict(gain=[4/27.0,4/27.0]))
            s.c4=g.synth(t,'Arithmetic2@operation1',dict(in1=B['clip'],in2=B['c3'],out=out))
        else: g.synth(t,'LinearGain2',{'in':last,'out':out},dict(gain=[1,1]))
    @staticmethod
    def plan(notes,voices=6,alive_max=7.0,ringing=1.5):
        """notes: (start s, length s, pitch) -> [(start, length, voice index, end of 'alive')]. Prism has 6 voices and takes the
        oldest: a note is cut when the 6th note after it starts. The note that takes a voice still ringing (younger than
        'ringing' s) plays on the pitch's 's' voice when it has one (pitch 73)."""
        notes=sorted(notes); out=[]; names=pmodel.VOICES
        for i,(t,d,p) in enumerate(notes):
            steals=i>=voices and t-notes[i-voices][0]<ringing
            v=names.index((p,'s')) if steals and (p,'s') in names else names.index((p,''))
            end=t+alive_max
            if i+voices<len(notes) and notes[i+voices][0]<end: end=notes[i+voices][0]
            out.append((t,d,v,end))
        return out
    def events(s,notes,**kw):
        ev=[]
        # the exciter's gate is the voice's burst length, not the note's (pmodel.burst); the note's length plays no part
        for t,d,v,end in s.plan(notes,**kw): ev+=[(t,'gate',v,1,t),(t+s.tb[v]['burst'],'gate',v,0,t),(t,'alive',v,1,t),(end,'alive',v,0,t)]
        st={'gate':[0]*V,'alive':[0]*V}; last={}
        for t,kind,v,val,t0 in sorted(ev,key=lambda e:(e[0],e[3])):
            if val: last[kind,v]=t0
            elif last.get((kind,v))!=t0: continue                  # a later note of this voice re-opened it
            st[kind][v]=val
            if kind=='gate': s.g.set(t,s.env,'gate',st['gate']); s.g.set(t,s.env,'trigger',st['gate'])
            elif s.stage!='res': s.g.set(t,s.alive,'gate',st['alive']); s.g.set(t,s.alive,'trigger',st['alive'])
