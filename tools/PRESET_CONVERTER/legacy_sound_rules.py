"""What a legacy synth's saved numbers must become on today's synth to sound the same.

rule(legacy name, {legacy control: value}) -> {today's control: formula over $legacycontrol}
ev(formula, {control: value or list}) works a formula out; the Formula node reads the same syntax (with $1, $2 ...).
Used by oceanode_preset_converter.py; repair_legacy_sound_plan.json was made with the same table. Every rule was
checked in scsynth -N against the legacy binaries with the values the presets hold (2027-01-01):
  linear mixes    the new effects cross-fade at equal power: Mix and Send / Inputlevel together give the old sum exactly
  Comb            both paths run through Send: angle and length
  Membrane        loss 0..1 meant .9..1, now .9..4 does; TB303 resonance runs the other way; Envelope was always percussive
  LFO, Tremolo    came out as 1 - lfo * level; power is an exponent, now -1..1
  x 13, / 13      legacy channels summed into each other (AliasingSynth, SuperPulse) or were averaged (Monoize)
  PrayerBell x 64 its strike is the first sample of a gate that now ramps over 64
  other factors   measured, for synths whose model changed (Kalimba, Sitar, WoodBlock ...): level only, not exact
"""
import math,re
AC='acos(1-clamp($mix,0,1))*0.636619772'
SN='*(clamp($mix,0,1)/sqrt(max(1-(1-clamp($mix,0,1))*(1-clamp($mix,0,1)),0.000000001))+1-min(clamp($mix,0,1)*1000000,1))'   # (at mix 0 the send stays what it was)
def two(wet): # dry and wet both go through one gain s in the new synth
    return [('angle','atan2(%s,1-clamp($mix,0,1))*0.636619772'%wet),('gain','sqrt((1-clamp($mix,0,1))*(1-clamp($mix,0,1))+(%s)*(%s))'%(wet,wet))]
comb=two('clamp($mix,0,1)*$inputgain');mbd=two('clamp($drywet,0,1)')
mbd=[(a,f.replace('$mix','$drywet')) for a,f in mbd]
LFO=[('Min','1'),('Max','1-$levels'),('Pow','max($pow-1,0)/15+min($pow-1,0)')]
R=[
 (r'reverb(13|6|2)$',dict(Mix=AC,Inputlevel='$inputlevel'+SN)),
 (r'flanger(13)?$|flangerpitch(13)?$|chorus(13)?$|chorusb13$|phaserc?13$',dict(Mix=AC,Send='1'+SN)),
 (r'comb(13|48|6)?$',dict(Mix=comb[0][1],Send=comb[1][1])),
 (r'multibanddistortion13$',dict(Lowgain='$lowgain*$lowdrive',Midgain='$midgain*$middrive',Highgain='$highgain*$highdrive',Lowdrive='1',Middrive='1',Highdrive='1',Mix=mbd[0][1],Level='$level*'+mbd[1][1])),
 (r'delay(13|2)$',dict(Mix='1')),
 (r'membrane13$|membranestereo$',dict(Loss='0.9+3.1*$loss')),
 (r'membranefx13$',dict(Exciter='1',Exciterlevel='1',Loss='0.9+3.1*$loss')),
 (r'tb303(13|mono)$',dict(Resonance='1-$resonance',Envmode='1')),
 (r'satfmfilter13$',dict(Lpres='1-$lpres',Hpres='1-$hpres')),
 (r'noise(13|78)$',dict(Type='$type+6*clamp($type-1,0,1)')),   # Crackle and Dust are types 8 and 9
 (r'distort13$',dict(Mixlaw='1')),
 (r'limiter13$',dict(Dcfilter='1')),
 (r'envelope13$',dict(Type='2')),
 (r'lfo(13|6)$',dict(LFO)),
 (r'tremolo13$',dict(Mix='acos(1-clamp($amp,0,1))*0.636619772',Amp='clamp($amp,0,1)/sqrt(max(1-(1-clamp($amp,0,1))*(1-clamp($amp,0,1)),0.000000001))',Invert='1',Shape='0')),
 (r'overdub$',dict(Send='1',Decay='100')),
 (r'aliasingsynth13d?$|superpulse13$',dict(Levels='$levels*13')),
 (r'fmpulsar13$',dict(Levels='$levels*8.6')),
 (r'monoize13$',dict(Level='$level/13')),
 (r'malletdrone13$',dict(Levels='$amp*0.1')),
 (r'prayerbell13$',dict(Levels='$levels*64')),
 (r'prayerbell2$',dict(Levels='$levels*100')),
 (r'dwgflute13$',dict(Levels='$levels*$amp')),
 (r'mdapiano13$',dict(Levels='$levels*0.6')),
 (r'metal13$',dict(Levels='$amp*1.15')),
 (r'handpan13$',dict(Levels='$amp')),
 (r'kick_808$',dict(Envmode='1',Attack='$attack/100',Levels='$levels*0.707107')),   # fell by itself: a gate that only dips between hits left a drone
 (r'kalimba13$',dict(Levels='$level*1.66')),
 (r'steeldrum$',dict(Levels='$amp*0.75')),
 (r'sitar13$',dict(Levels='$amp*2.5')),
 (r'analogmono$',dict(Levels='$levels*0.35')),
 (r'brushedcymbal13$',dict(Levels='$amp*12.6*sqrt(clamp($resonum,15,100)/15)')),
 (r'woodblock13$',dict(Ampmode='1',Lpf='clamp(163.516*exp($pitch*0.057762265)*(1-0.3*$hollow),20,20000)')),
 (r'woodenbar13$',dict(Ampmode='1',Amp='$amp*1.3',Pitch='$pitch+20.7',Decay='0.5',Hollow='0',Bright='0.95',Lpf='5000')),   # the nearest WoodBlock
 (r'panazdoppler6$',dict(Law='1',Falloff='0.158113883',Angle='2')),   # unlike panazdoppler13
 (r'snare_808$',dict(Tone='0.283',Decay='0.062',Hp='3680',Amp='$levels*4.87')),
]
F=dict(acos=math.acos,exp=math.exp,atan2=math.atan2,sqrt=math.sqrt,max=max,min=min,clamp=lambda x,a,b:min(b,max(a,x)))
def names(e): return list(dict.fromkeys(re.findall(r'\$([a-z]\w*)',e)))
def ev(e,v):
    """value (scalar or list) of a formula"""
    ns=names(e);L=[len(v[n]) for n in ns if isinstance(v[n],list)];k=max(L) if L else 1;c=compile(re.sub(r'\$([a-z]\w*)',r'_\1',e),'f','eval')
    o=[float(eval(c,dict(F,**{'_'+n:(v[n][i] if i<len(v[n]) else v[n][0]) if isinstance(v[n],list) else v[n] for n in ns}))) for i in range(k)]
    return o if L else o[0]
def first(v): return v[0] if isinstance(v,list) else v
def rule(l,vals=None):
    l=l.lower();d=dict(_rule(l));g=lambda k,x:first({re.sub('[^a-z0-9]','',a.lower()):b for a,b in (vals or {}).items()}.get(k,x))
    if l=='chorusb13' and g('feedback',.5)>.45: d=dict(Mix='atan2(clamp($mix,0,1),1-clamp($mix,0,1))*0.636619772')
    if l in('lfo13','lfo6'):
        s=round(g('shape',0));d['Phoff']=['$phoff+0.5','0.5+$phoff*0.159154943','0.25+$phoff*0.25','$phoff','$phoff'][int(s)]
        if s==3: d['Pw']='($pw+0.5)%1'
    return d
def _rule(l):
    for p,d in R:
        if re.match(p,l): return {{'angle':'Mix','gain':'Send'}.get(k,k):f for k,f in d.items()}
    return {}
