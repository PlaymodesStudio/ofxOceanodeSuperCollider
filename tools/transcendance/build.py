#!/usr/bin/env python3
"""Build TRANSCENDANCE as an editable OceanAudio preset, MIDI and original samples.
Source FLP settings are saved separately from the approximation parameters.
"""
import argparse, json, pathlib, shutil, struct, sys, math
HERE=pathlib.Path(__file__).resolve().parent; ROOT=HERE.parents[1]
sys.path.insert(0,str(ROOT/'tools/organism_microdel'))
from patch import Patch as BasePatch

class Patch(BasePatch):
 # Connections use literal port names. Only module IDs escape spaces.
 def connect(self,src,out,dst,param):
  self.conns.setdefault(src,{}).setdefault(out,{}).setdefault(dst,{})[param]=None
from flp_events import events
from waves import waves

def write(path,value):path.parent.mkdir(parents=True,exist_ok=True);path.write_text(json.dumps(value,indent=2)+'\n')
def vlq(n):
 a=[n&127];n>>=7
 while n:a.insert(0,(n&127)|128);n>>=7
 return bytes(a)
def midi(path,notes,end=6144):
 ev=[(0,0,b'\xff\x51\x03'+round(60000000/175).to_bytes(3,'big'))]
 for n in notes:
  start=round(n['position']);length=max(1,round(n['length']));key=n['key'];vel=min(127,max(1,round(n['velocity']*127/128)))
  ev.extend([(start,2,bytes([0x90,key,vel])),(min(end,start+length),1,bytes([0x80,key,0]))])
 ev.sort(key=lambda e:(e[0],e[1]));data=b'';prev=0
 for t,_,msg in ev:data+=vlq(t-prev)+msg;prev=t
 data+=vlq(max(end,prev)-prev)+b'\xff\x2f\0';path.parent.mkdir(parents=True,exist_ok=True);path.write_bytes(b'MThd'+struct.pack('>IHHH',6,0,1,96)+b'MTrk'+struct.pack('>I',len(data))+data)

def legacy_notes(path):
 pats={};pat=0
 for eid,b in events(path):
  if eid==65:pat=int.from_bytes(b,'little')
  if eid==224:
   assert len(b)%20==0
   ns=[]
   for off in range(0,len(b),20):
    p,flags,ch,dur,key,fine,release,midi_,pan,vel,x,y=struct.unpack_from('<IHHI8B',b,off)
    ns.append(dict(position=p,length=dur,key=key,channel=ch,velocity=vel,pan=pan,mod_x=x,mod_y=y,flags=flags))
   pats[pat]=ns
 return pats

def arrange(patterns,clips,channel):
 ns=[]
 for clip in clips:
  if clip['flags']&8192:continue
  off=max(0,clip['start_offset']);limit=clip['length']
  for n in patterns.get(clip['pattern'],[]):
   if n['channel']!=channel or n['flags']&8:continue
   local=n['position']-off
   if local<0 or local>=limit:continue
   ns.append({**n,'position':clip['position']+local,'length':min(n['length'],limit-local) if n['length'] else 24})
 return ns

def analog_sound(pad):
 # Triangle oscillator controls are checked against the live 3xOsc window.
 c={'Oscillators':2 if pad else 1,'Drift':0,'Detune':[0.0],'Noise':[0.0],'Ring':[0.0], 'Transpose':[-12.0 if pad else 12.0], 'Vel_Sens':1.0,'Extra_Voices':pad,'Drone':False,
 'Placement':2,'Pan':[.5 if pad else .75],'Spread':0.0,'Key_Track':0.0,'HPF':10.0,'Filter_Mode':0,'Filter_Type':0,'Filter_On':True,'Filter_Drive':0,'Filter_Saturation':0,'Filter_Feedback':0,'Filter_Level':1,
 'Cutoff':[74.0 if pad else 36.0],'Resonance':[0.6 if pad else 0.0],
 'Env1_Attack':0.658735 if pad else 0.001,'Env1_Hold':.400647 if pad else .387122,'Env1_Decay':1.156896,'Env1_Sustain':0.390625,'Env1_Release':4.152604 if pad else .387122,
 'Env1_Attack_Curve':0,'Env1_Decay_Curve':0,'Env1_Release_Curve':-8,
 'Env2_Attack':.01172,'Env2_Hold':.387122,'Env2_Decay':1.156896,'Env2_Sustain':.390625,'Env2_Release':.387122,'Env2_Attack_Curve':8,'Env2_Decay_Curve':0,'Env2_Release_Curve':0,
 'Echo_On':False,'Echo_Sync':True,'Echo_Beats':2.0 if pad else 3.0,'Echo_Feed':.5,'Echo_Ping-pong':1.0,'Echo_Mix':.09859 if pad else .44105,'Echo_Cutoff':120,'Echo_Resonance':0,'Echo_Filter':0,
 'Reverb_On':False,'Reverb_Decay':3.0 if pad else 2.0,'Reverb_Size':40,'Reverb_Predelay':0,'Reverb_Lowpass':2800 if pad else 4000,'Reverb_Mix':.425 if pad else .438,
 'Chorus_On':False,'Chorus_Rate':.3,'Chorus_Depth':4,'Chorus_Delay':8,'Chorus_Mix':.25,'Chorus_Spread':1,
 'EQ_On':False,'EQ_Low':-18,'EQ_Low_Freq':46 if pad else 87,'EQ_Low_Slope':1,'EQ_High':0,'Saturation_On':False}
 # FL's two mix fields are indices 7 and 14: 64/128 and zero.
 # The third oscillator is silent, despite its saved -24-semitone setting.
 levels=[.5,.5,0] if pad else [1,0,0]
 for i in range(1,4):
  c.update({f'Osc{i}_Octave':-2 if i==3 else 0,f'Osc{i}_Semi':0,f'Osc{i}_Fine':[17,-19,0][i-1] if pad else 0,
  f'Osc{i}_Channel_Detune':[-11,15,0][i-1] if pad else 0,
  f'Osc{i}_Ratio':1,f'Osc{i}_Level':[levels[i-1]],f'Osc{i}_Skew':0,f'Osc{i}_Round':0 if pad and i<3 else .5,f'Osc{i}_Width':.5,f'Osc{i}_Centered':True,f'Osc{i}_Sync':False,f'Osc{i}_FM':[0.0],f'Osc{i}_Noise':0})
 matrix=[0.0]*(23*19);matrix[8*19+11]=1
 if pad:
  matrix[0*19+12]=25/128*.5;matrix[1*19+7]=9/128*48/140
  for li,hz in [(1,.5),(2,2.0)]:c.update({f'LFO{li}_Hz':[hz],f'LFO{li}_Sync':False,f'LFO{li}_Round':[.5],f'LFO{li}_Skew':[0.0],f'LFO{li}_Width':[.5],f'LFO{li}_Spread':0.0,f'LFO{li}_Trigger':1})
 else:matrix[9*19+7]=83/128*96/140
 return {'Show':False,'Voices':'6' if pad else '3','Channels':'2','Gate':[0.0],'Pitch':[60.0],'Master':'.3' if pad else '.45962','analogBox':c,'analogBoxModMatrix':matrix,'analogBoxModLfos':2 if pad else 0,'analogBoxModEnvs':1 if pad else 2,'analogBoxModExts':0,'analogBoxModParams':[{'key':'@span'}],'analogBoxPublished':['Cutoff','Resonance','Env1_Attack','Env1_Release','Echo_Mix','Reverb_Mix'],'analogBoxTimeline':[]}

def piano_track(index,name,target,notes,arp,voices):
 # Preserve FL note boundaries. Rndm chooses once per note, including held chords.
 piano=[{'pitch':n['key'],'startBeat':n['position']/96,'durationBeats':n['length']/96,
         'velocity':min(1,n['velocity']/128),'probability':1} for n in notes]
 ids=[f'timeline_binding_{index*2-1}',f'timeline_binding_{index*2}']
 bindings=[{'id':id_,'parameterPath':target+'/'+param,'valueType':'NSt3__16vectorIfNS_9allocatorIfEEEE','defaultValue':','.join([value]*voices),'mode':'Replace','laneType':'Curve','bypass':False,'clampToRange':True,'rowHeight':28,'valueScale':''} for id_,param,value in zip(ids,['Pitch','Gate'],['60','0'])]
 lane={'id':f'timeline_lane_{index}','name':name,'laneType':'PianoRoll','bindingIds':ids,'pianoPitchBindingId':ids[0],'pianoGateBindingId':ids[1],'pianoVelocityBindingId':'','pianoLowPitch':24,'pianoHighPitch':96,'pianoMonophonic':False,'pianoSnapToGrid':True,'pianoEditSound':True,'pianoDefaultVelocity':.8,'beatsPerStep':.25,'stepCount':256,'valueMin':0,'valueMax':1,'probabilityEnabled':True,'probabilitySeed':77297,'behavior':'Probability','pianoNotes':piano,'step':{'steps':[]},'randomDeviation':{'octave':2/3 if arp else 0,'octaveRange':2,'octaveDirection':1,'pitch':0,'pitchRange':2,'pitchDirection':0},'mutationStrength':1,'mutationDrift':0}
 return {'id':f'timeline_track_{index}','name':name,'collapsed':False,'color':{'r':100,'g':190,'b':170,'a':255},'isWaveTrack':False,'bindings':bindings,'noteGroups':[{'id':f'timeline_notes_{index}','name':name,'pitch':ids[0],'gate':ids[1],'velocity':'','expanded':False,'rowHeight':48,'voices':voices}],'clips':[{'id':f'timeline_clip_{index}','name':name,'startBeat':0,'durationBeats':64,'contentDurationBeats':64,'contentStretch':1,'repeatContent':False,'muted':False,'isLfo':False,'isStateCapture':False,'lanes':[lane]}]}

def main():
 ap=argparse.ArgumentParser();ap.add_argument('recovered',type=pathlib.Path);ap.add_argument('original_flp',type=pathlib.Path);ap.add_argument('output',type=pathlib.Path);ap.add_argument('--refs',type=pathlib.Path);args=ap.parse_args()
 rec=json.loads((args.recovered/'recovered.json').read_text());out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
 patterns={p['index']:p['notes'] for p in rec['patterns']};old=legacy_notes(args.original_flp)
 tracks=[arrange(patterns,rec['playlist'],i) for i in range(8)]
 # Two identical processed GOLEM hits in the isolated FL insert export.
 tracks[1]=[dict(position=t,length=24,key=60,velocity=128) for t in (2976,6000)]
 tracks.extend(arrange(old,rec['playlist'],ch) for ch in (15,18,16,17))
 names=[c['name'] for c in rec['channels']]+['WASP 2 growl','WASP FM bass','WASP #3','WASP #4'];write(out/'source/recovered.json',rec);shutil.copy2(HERE/'wasp-recovered.json',out/'source/wasp-recovered.json')
 # Write independently editable per-channel MIDI, and a pattern library for future live arrangement.
 for i,(name,ns) in enumerate(zip(names,tracks)):
  midi(out/'midi'/str(i+1)/'arrangement.mid',ns)
 for index,ns in patterns.items():
  for ch in sorted({n['channel'] for n in ns}):midi(out/'patterns'/str(ch+1)/f'{index:02d}.mid',[n for n in ns if n['channel']==ch],max(384,math.ceil(max(n['position']+max(n['length'],24) for n in ns)/384)*384))
 (out/'samples').mkdir(exist_ok=True)
 for f in args.recovered.glob('*.wav'):shutil.copy2(f,out/'samples'/f.name)
 audio=waves(out,args.refs,tracks[4])
 for count in (8,12):build_preset(out,names[:count],tracks[:count],audio)
 from wasp_automation import upgrade
 upgrade(out/"Presets/TRANSCENDANCE/2--TRANSCENDANCE WITH WASP",args.original_flp,tracks[8:])
 # Snapshots are kept separate from machine-local slots.
 for label,pad in [('TRANSCENDANCE Keys',False),('TRANSCENDANCE Pad',True)]:
  snd=analog_sound(pad);write(out/'nodeSnapshots/AnalogBox/Presets'/f'{label}.json',{'controls':snd['analogBox'],'matrix':snd['analogBoxModMatrix'],'lfos':snd['analogBoxModLfos'],'envs':snd['analogBoxModEnvs'],'exts':0,'params':snd['analogBoxModParams']})

def build_preset(out,names,tracks,audio):
 p=Patch()
 keys=[];timeline_tracks=[]
 manifest=[dict(name=t['name'],clips=len(t['clips'])) for t in audio]
 for i,name in enumerate(names[6:],6):
  m=p; y=(i-6)*600; nv=6 if i==7 else 3 if i==6 else 4
  timeline_targets=[]
  if i in [6,7]:
   source=m.add('SC analogBox',analog_sound(i==7),0,y)
   timeline_targets.append(source)
  else:
   raw=json.loads((HERE/'wasp-recovered.json').read_text())[str((15,18,16,17)[i-8])]
   mapping={'1_shape':'Osc1shape','1_crs':'Osc1coarse','1_fine':'Osc1fine','2_shape':'Osc2shape','2_crs':'Osc2coarse','2_fine':'Osc2fine','3_shape':'Osc3shape','3_amt':'Osc3amount','12_fade':'Oscmix','pw':'Pulsewidth','fm':'Fm','ringmod':'Ringmod','amp_A':'Ampattack','amp_D':'Ampdecay','amp_S':'Ampsustain','amp_R':'Amprelease','fil_A':'Filterattack','fil_D':'Filterdecay','fil_S':'Filtersustain','fil_R':'Filterrelease','fil_kbtrack':'Keytrack','fil_qtype':'Filtertype','fil_cut':'Cutoff','fil_res':'Resonance','fil_env':'Filterenv','dist_on':'Distortion','dist_drv':'Drive','dist_tone':'Tone','dualvoice':'Dualvoice'}
   for li in [1,2]:
    for src,dst in [('shape','shape'),('target','target'),('amt','amount'),('spd','speed'),('sync','sync'),('reset','reset')]:mapping[f'lfo{li}_{src}']=f'Lfo{li}{dst}'
   snd=m.sc('Wasp',nv,{**{dst:raw[src] for src,dst in mapping.items()},'Circuit':str(i-6),'Gain':.27 if i==9 else .31},0,y);timeline_targets.append(snd)
   source=m.sc('NtoM',nv,{'NumOut':'2','Level':1},400,y);m.connect(snd,'Out',source,'In')
  # Only the two effects with no equivalent on a mixer strip need nodes.
  if i in (7,8):
   if i==7:
    effect=p.sc('ChorusPro',2,{'Voices':3,'Rate':.3,'Depth':4,'Delay':8,'Mix':.25,'Drift':0,'Drive':0},730,y)
   else:
    effect=p.sc('PhaserPro',2,{'Stages':6,'Rate':2.5,'Depth':3,'Center':76,'Feedback':.44,'Mix':9350/12800},730,y)
   p.connect(source,'Out',effect,'In');source=effect
  keys.append(source)
  manifest.append(dict(name=name,nodes=[t.replace('SC_Wasp*_','SC_WaspBox*_') for t in timeline_targets],notes=len(tracks[i])))
  for target in timeline_targets:
   timeline_tracks.append(piano_track(len(timeline_tracks)+1,name,target,tracks[i],i==7,nv))
 keys.insert(0,p.add('SC Timeline Wave Track',{'Wave_Track':'0','Volume':'1','Playback_Rate':'1'},0,-350))
 labels=['Waves','Keys','Pad','Growl','Bass','WASP #3','WASP #4'][:len(keys)]
 strips=[]
 for label in labels:
  strip=dict(name=label,level=1.,balance=0.,server=0,output=0,solo=False,mute=False,color=[246,183,70] if label=='Keys' else [105,185,170])
  # Both were disabled in the saved channel rack, but both are heard in
  # the MP3 (#4 is the growl around second 2), so both sound.
  if label in ('WASP #3','WASP #4'):label='Growl'
  if label in ('Keys','Pad','Growl'):
   send={'Keys':101/128,'Pad':14/128,'Growl':51/128*6500/12800}[label]
   strip['echo']=dict(on=True,beats=True,delayBeats=3 if label=='Keys' else 2,feed=.5,cutoff=120,resonance=0,pingpong=1.,mix=send**2/(1+send**2))
   strip['level']=.7*math.sqrt(1+send**2)
  if label in ('Keys','Pad'):
   dry,wet=(1,51126/65536) if label=='Keys' else (13824/65536,48464/65536)
   strip['rvb']=dict(on=True,decay=2.289 if label=='Keys' else .1,size=40 if label=='Keys' else 33,predelay=0,lowpass=4000 if label=='Keys' else 6000,mix=wet**2/(dry**2+wet**2))
   strip['level']*=math.hypot(dry,wet)
  if label in ('Growl','Bass'):
   strip['level']=.46 if label=='Growl' else .6
   strip['comp']=dict(on=True,threshold=-12,ratio=2,attack=16,release=54,makeup=1.6)
  if label=='Growl':
   strip['sat']=dict(on=True,drive=6,auto=False,mix=.7,tone=6000)
  bands={'Keys':[(353,-18),(500,0),(1000,0),(2000,0),(3000,-18)],
         'Pad':[(46,-18),(250,0),(1000,0),(4000,0),(12000,0)],
         'Growl':[(45,0),(250,0),(1300,6),(4000,0),(12000,-10)],
         'Bass':[(70,2),(250,0),(1000,0),(6500,-13),(18000,-18)]}
  if label in bands:strip.update(eq=True,bands=[[f,g,1.] for f,g in bands[label]])
  strips.append(strip)
 mixer=dict(numChannels=2,numTracks=len(keys),tracks=strips,inputNamesFollowTracks=True,faderNamesFollowTracks=True,numReturns=0,numBuses=0,returns=[],buses=[],master={'lim':{'on':True,'ceiling':-1.}})
 summ=p.add('SC Mixer Pro',{'Num_Inputs':str(len(keys)),'N_Chan':'2','Master_Level':.45,'Show':'1','Gain_Vec':[t['level'] for t in strips],'Balance_Vec':[0.]*len(keys),'mixerPro':mixer},1120,0)
 for key,label in zip(keys,labels):p.connect(key,'Out',summ,label)
 output=p.add('SC Output',{'Chan':'0','Server':'0','Delay_Ms':'0'},1500,0);p.connect(summ,'Out S1',output,'In')
 preset=out/'Presets/TRANSCENDANCE'/('1--TRANSCENDANCE' if len(names)==8 else '2--TRANSCENDANCE WITH WASP');p.write(preset);write(preset/'transport.json',{'bpm':175.0})
 write(preset/'timeline.json',{'version':11,'timebase':'Beats','timeSignature':{'numerator':4,'denominator':4},'loop':{'enabled':True,'startBeat':0,'endBeat':64},'playOnPresetLoad':False,'scheduling':{'enabled':True,'lookaheadMs':120},'tempo':{'enabled':False,'points':[]},'view':{'pixelsPerSecond':140,'scrollX':0},'tracks':timeline_tracks+audio,'markers':[],'clipGroups':[]})
 if len(names)==12:write(out/'tracks.json',manifest)
 print('Wrote',preset)
if __name__=='__main__':main()
