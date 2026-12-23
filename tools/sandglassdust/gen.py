#!/usr/bin/env python3.14
# Generates Presets/GENERATIVE_MUSIC/204--SANDGLASSDUST from the REAPER project model.
import json, os, copy, base64, struct, shutil, glob, sys
import numpy as np
import model, pins
from wavio import read
HERE=os.path.dirname(os.path.abspath(__file__))
DATA=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')
ADDON=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider')
BOXNODE=bool(os.environ.get('SGD_BOX'))      # SGD_BOX=1: PolyComb A / B on the Box node (its window, snapshots, modulation), written as preset 205
BANK='GENERATIVE_MUSIC'; NAME='205--SANDGLASSDUST_BOX' if BOXNODE else '204--SANDGLASSDUST'
OUT=os.path.join(DATA,'Presets',BANK,NAME)
REL='Presets/%s/%s/'%(BANK,NAME)
REF203=os.path.join(DATA,'Presets',BANK,'203--TRANSCENDANCE_DAW')
T0,T1,BPM=60.0,216.0,80.0; SPB=60.0/BPM; BEATS=(T1-T0)/SPB
SR=44100
VF="NSt3__16vectorIfNS_9allocatorIfEEEE"; VI="NSt3__16vectorIiNS_9allocatorIiEEEE"
M,TS=model.build(os.path.join(HERE,'presets'))
ENVS=np.load(os.path.join(HERE,'envs.npy'),allow_pickle=True).item()
def beat(t): return (t-T0)/SPB
def envval(key,t):
    v=ENVS[key]; i=np.clip(np.round((np.asarray(t,float)-59.0)/0.005).astype(int),0,len(v)-1); return v[i]

# ---------- templates from a real preset ----------
tl203=json.load(open(os.path.join(REF203,'timeline.json')))
_t=tl203['timelines'][0]
LANE_T=copy.deepcopy([x for x in _t['tracks'] if not x['isWaveTrack'] and x.get('channelSource') and x['clips']][0]['clips'][0]['lanes'][0])
for k in ('pianoHarmony','pianoFollowAs'): LANE_T.pop(k,None)
LANE_T['randomDeviation'].update(octave=0.0,octaveDirection=0,offset=0.0,pitch=0.0,velocity=0.0,length=0.0)
LANE_T.update(pianoNotes=[],bindingIds=[],expressionIds=[],pianoGateBindingId='',pianoPitchBindingId='',pianoVelocityBindingId='',probabilitySeed=1,name='')
TEMPO_T=copy.deepcopy(tl203['tempo'])
MACRO_T=json.load(open(os.path.join(REF203,'Macro_1.json')))
_ids={'n':0}
def uid(p): _ids['n']+=1; return 'sgd_%s_%d'%(p,_ids['n'])
def lane(kind,name,**kw):
    l=copy.deepcopy(LANE_T); l['laneType']=kind; l['name']=name; l['id']=uid('lane'); l.update(kw); return l
def clip(name,start,dur,lanes,**kw):
    c={"chance":1.0,"contentDurationBeats":dur,"contentStretch":1.0,"durationBeats":dur,"id":uid('clip'),"isStateCapture":False,"lanes":lanes,
       "muted":False,"name":name,"repeatContent":False,"startBeat":start,"waveFileDurationBeats":0.0,"waveFilePath":"","waveGain":1.0,
       "wavePlaybackRate":1.0,"waveReverse":False,"waveSourceStartBeat":0.0}
    c.update(kw); return c
COLORS=[(245,223,65),(246,120,70),(160,160,170),(90,200,250),(70,160,230),(180,90,60),(240,240,240),(250,170,60),(230,80,120),(140,220,200),
        (170,130,250),(120,200,140),(250,200,120),(240,180,100),(200,60,60),(150,210,240),(130,190,230),(200,160,220)]
def track(name,idx,**kw):
    r,g,b=COLORS[(idx-1)%len(COLORS)]
    t={"bindings":[],"clips":[],"collapsed":False,"color":{"a":255,"b":b,"g":g,"r":r},"id":uid('track'),"isWaveTrack":False,"muted":False,
       "name":name,"noteGroups":[],"solo":False,"waveVolume":1.0,"waveVolumeAutomationEnabled":True,"waveVolumeInterpolation":"Sigmoid",
       "waveVolumePoints":[],"waveVolumeTensions":[]}
    t.update(kw); return t
def binding(path,vtype,default):
    return {"bypass":False,"clampToRange":True,"defaultValue":default,"id":uid('binding'),"laneType":"Curve","mode":"Replace",
            "parameterPath":path,"rowHeight":28.0,"valueScale":"","valueType":vtype}

# ---------- curves ----------
def curve_points(fn,vmin,vmax,step=0.25):
    """sample fn(t) on [T0,T1]; jumps become two points on one beat; collinear points dropped"""
    ts=np.arange(T0,T1+1e-9,0.005); v=np.asarray(fn(ts),float)
    pts=[]; 
    jump=np.flatnonzero(np.abs(np.diff(v))>0.02*(vmax-vmin)+1e-9)
    # keep only isolated jumps (a jump = big change in one 5 ms step while neighbours are small)
    jset=[]
    for j in jump:
        if (j-1 in jump) or (j+1 in jump): continue
        jset.append(j)
    grid=set(np.round(np.arange(0,BEATS+1e-9,step),6))
    keyb=sorted(grid)
    jb={round(beat(ts[j+1]),4):(v[j],v[j+1]) for j in jset}
    allb=sorted(set(keyb)|set(jb))
    for b in allb:
        if b in jb:
            a,c=jb[b]; pts.append((b,a)); pts.append((b,c))
        else:
            pts.append((b,float(np.interp(T0+b*SPB,ts,v))))
    # drop collinear
    out=[pts[0]]
    for i in range(1,len(pts)-1):
        (b0,v0),(b1,v1),(b2,v2)=out[-1],pts[i],pts[i+1]
        if b2>b0 and b1>b0 and b2>b1:
            lin=v0+(v2-v0)*(b1-b0)/(b2-b0)
            if abs(lin-v1)<2e-4*(vmax-vmin): continue
        out.append(pts[i])
    out.append(pts[-1])
    return [{"beat":float(b),"value":float(min(1,max(0,(x-vmin)/(vmax-vmin))))} for b,x in out]
def curve_lane(name,bid,pts,vmin,vmax):
    return lane('Curve',name,bindingIds=[bid],curvePoints=pts,curveInterpolation='Linear',curveClamp=True,curveScale='',
                curveTensions=[{"inflection":0.5,"steepness":1.0} for _ in range(max(0,len(pts)-1))],valueMin=vmin,valueMax=vmax)

# ---------- canvases ----------
def esc(name):
    for ch in ' <>{}[],()/\\.#': name=name.replace(ch,'_')
    return name
class Canvas:
    def __init__(self,path): self.path=path; self.nodes={}; self.pos={}; self.conn={}; self.macros={}
    def add(self,typ,num,params,xy):
        key=esc(typ)+'_%d'%num; self.nodes[key]=(typ,num,params); self.pos[key]=xy; return key
    def cable(self,src,sport,dst,dport): self.conn.setdefault(src,{}).setdefault(sport,{}).setdefault(dst,{})[dport]=None
    def macro(self,num,local_name,xy,color="105, 185, 170, 255"):
        p=copy.deepcopy(MACRO_T); p['Local_Name']=local_name; p['Color']=color
        key=self.add('Macro',num,p,xy); c=Canvas(os.path.join(self.path,key)); self.macros[key]=c; return key,c
    def write(self):
        os.makedirs(self.path,exist_ok=True); mods={}
        for key,(typ,num,params) in self.nodes.items():
            mods.setdefault(typ,{})['%02d'%num]=[float(self.pos[key][0]),float(self.pos[key][1])]
            json.dump(params,open(os.path.join(self.path,key+'.json'),'w'),indent=4)
        W=lambda n,o: json.dump(o,open(os.path.join(self.path,n),'w'),indent=4)
        W('modules.json',mods); W('connections.json',self.conn); W('comments.json',{"Comments":[{"Color":{"B":0.0,"G":0.0,"R":0.0},"Pos":{"X":float(x),"Y":float(y)},"Size":{"X":float(w),"Y":float(h)},"Text":t,"TextColor":{"B":1.0,"G":1.0,"R":1.0}} for (t,x,y,w,h) in self.comments],"NumComments":len(self.comments)} if getattr(self,'comments',None) else {"NumComments":0}); W('custom_guis.json',{"panels":[]})
        W('midi.json',{}); W('scope_config.json',{"parameters":[],"version":2})
        W('.oceanode-node-files.json',{"localMacros":sorted(self.macros),"nodes":sorted(k+'.json' for k in self.nodes),"protectedNodes":[],"version":1})
        for c in self.macros.values():
            if getattr(c,'copy_from',None):      # a local copy of a library macro, taken whole, then edited
                if os.path.exists(c.path): shutil.rmtree(c.path)
                shutil.copytree(c.copy_from,c.path)
                for rel,changes in getattr(c,'edits',{}).items():
                    p=os.path.join(c.path,rel); j=json.load(open(p))
                    if callable(changes): changes(j)
                    else: j.update(changes)
                    json.dump(j,open(p,'w'),indent=4)
                continue
            c.write(); json.dump({"Description":""},open(os.path.join(c.path,'description.json'),'w'))

# ---------- nodes ----------
def vst_node(num,fx,nchan=2,matrix=None,published=(),sync=True):
    """matrix = (I,O,T) numpy (P x N, N x P, N x N) or None; published = [(index,name,value)]"""
    blob=open(fx['preset'],'rb').read()
    key=fx['key']; path=key if key.startswith('/') else '/Library/Audio/Plug-Ins/VST3/Reaktor 6.vst3'
    vn={"currentPluginPath":path,"enableMultithreading":True,"monoInstancing":False,"transportPlay":False,"transportPosition":0.0,
        "tempo":BPM,"timeSignatureNum":4,"timeSignatureDenom":4,"pitchBend":0.5,"modWheel":0.0,
        "fxpData":base64.b64encode(blob).decode(),"fxpDataSize":len(blob),"vstDataType":"fxp_plus_gui_parameters" if published else "fxp_only"}
    if not key.startswith('/'): vn["currentPluginKey"]=key
    p={"N_Chan":str(nchan),"Mix":"1","On":"1","MIDI_Chan":"1","Pitch":[60.0],"Velocity":[0.8],"Gate":[0],"Use_Gate":"1","PitchBend":"0.5","ModWheel":"0",
       "Play":"0","Position":"0","BPM":str(int(BPM)),"Multithreading":"1","Single_Instance":"1","Mono_Instancing":"0","Keyboard_Piano":"0",
       "TimeSig_Num":"4","TimeSig_Denom":"4","Sync_To_Transport":"1" if sync else "0","Beat_Offset":str(T0/SPB),"expanded":True}
    if matrix is not None:
        I,O,T=matrix
        p.update({"Matrix_Mode":"1","Plugin_Channels":str(I.shape[0]),"Plugin_One_Bus":"0",
                  "In_Map":[float(x) for x in I.flatten()],"Out_Map":[float(x) for x in O.flatten()],"Thru_Map":[float(x) for x in T.flatten()]})
    else: p["Matrix_Mode"]="0"
    if published:
        vn["vstParameters"]={}
        for idx,name,val in published:
            vn["vstParameters"][str(idx)]={"index":idx,"isVector":True,"vectorValue":[float(val)],"value":float(val),"name":name,
                "originalName":"P%04d"%(idx+1),"registeredName":name,"isConnected":False,"isPersistent":True}
            p[esc(name)]=[float(val)]; p[esc(name)+'_Name']=name
    p["vstNodes"]={"SC VST %d"%num:vn}
    return p
def analogbox_monark():
    """MONARK's note on an AnalogBox, fitted offline to the REAPER stem (abfit.py: two pulses an octave apart, ladder low-pass with a
    decaying envelope, long release). Returns (node JSON, named preset JSON)."""
    fit=json.load(open(os.path.join(HERE,'abfit.json')))['v']
    o1,nz,cut,amt,d2,s2,r2,r1,res,drive,w1,w2=fit
    tpl=json.load(open(os.path.join(REF203,'Macro_1','Macro_1','SC_analogBox_1.json')))
    c=copy.deepcopy(tpl['analogBox'])
    for k in list(c):
        if k.endswith('_On') and k not in('Filter_On','F2_On','F3_On','F4_On'): c[k]=False
    c.update({'Oscillators':2,'Filters':1,'Drone':False,'Extra_Voices':False,'Glide':0.0,'Drift':0.0,'Detune':[0.0],'Transpose':[0.0],'Vib_Amount':0.0,
        'Osc1_Octave':0,'Osc1_Semi':0.0,'Osc1_Fine':0.0,'Osc1_Ratio':1.0,'Osc1_Round':1.0,'Osc1_Skew':0.0,'Osc1_Width':round(w1,3),'Osc1_Level':[round(o1,3)],'Osc1_FM':[0.0],'Osc1_FM_From':0,'Osc1_Sync':False,'Osc1_Noise':0.0,
        'Osc2_Octave':-1,'Osc2_Semi':0.0,'Osc2_Fine':6.0,'Osc2_Ratio':1.0,'Osc2_Round':1.0,'Osc2_Skew':0.0,'Osc2_Width':round(w2,3),'Osc2_Level':[0.5],'Osc2_FM':[0.0],'Osc2_FM_From':0,'Osc2_Sync':False,'Osc2_Noise':0.0,
        'Noise':[round(nz,3)],'Noise_Color':0.0,'Ring':[0.0],
        'Filter_On':True,'Filter_Mode':3,'Filter_Type':0,'Cutoff':[round(cut,2)],'Resonance':[round(res,3)],'Key_Track':1.0,'Filter_Drive':round(drive,2),'Filter_Saturation':0.0,
        'Filter_Feedback':0.0,'Filter_Level':1.0,'HPF':10.0,
        'Env1_Attack':0.001,'Env1_Decay':0.5,'Env1_Sustain':1.0,'Env1_Release':round(r1,3),'Env1_Hold':0.0,'Env1_Delay':0.0,'Env1_Attack_Curve':-4.0,'Env1_Decay_Curve':-4.0,'Env1_Release_Curve':-4.0,'Env1_Vel':0.0,
        'Env2_Attack':0.001,'Env2_Decay':round(d2,3),'Env2_Sustain':round(s2,3),'Env2_Release':round(r2,3),'Env2_Hold':0.0,'Env2_Delay':0.0,'Env2_Attack_Curve':-4.0,'Env2_Decay_Curve':-4.0,'Env2_Release_Curve':-4.0,'Env2_Vel':0.0,
        'Vel_Sens':1.0,'Pan':[0.5],'Spread':0.0,'Spread_Center':0.0,'Morph':0.0})
    matrix=[0.0]*len(tpl['analogBoxModMatrix'])
    matrix[8*19+11]=1.0                  # Env1 -> Amp (the VCA)
    matrix[9*19+7]=round(amt/140.0,4)    # Env2 -> Cutoff, a share of the 140-semitone span
    node={'Channels':'2','Voices':'1','Master':'0.8','Gate':[0.0],'Pitch':[37.0],'Mute_When_Stopped':'0','On':'1','Show':'0','expanded':True,
          'analogBox':c,'analogBoxModEnvs':2,'analogBoxModExts':0,'analogBoxModLfos':0,'analogBoxModMatrix':matrix,
          'analogBoxModParams':tpl.get('analogBoxModParams',[]),'analogBoxModRandomShared':False,'analogBoxPublished':[],'analogBoxTimeline':[]}
    for k in ('modulationCells','modulationLfoOutputs'):
        if k in tpl: node[k]=tpl[k]
    preset={'controls':c,'envs':2,'exts':0,'lfos':0,'matrix':matrix,'params':tpl.get('analogBoxModParams',[])}
    return node,preset
PCTPL=os.path.join(DATA,'Presets','TRANSCENDANCE','1--TRANSCENDANCE','SC_polycombBox_1.json')
MASSFIT={'Comb_Damp':0.86,'Comb_Feedback':[0.955],'Osc_Amp':[1.0],'Sub_Level':0.1,'Comp_On':False,        # fitted to Reaktor renders (massgrid.py, massloop.py)
         'Post_Filter_Model':1,'Pitch_External':True,'Comb_Map_On':False,'Comb_Map_Transpose':0.0,'Comb_Map_Fine_Tune':0.0,   # (the node adds the map's transpose to the interval)
         'Comb_Mode':0,'Comb_Pitch':[-38.91],'Drone':True}  # every voice on the played note: comb 39 st below it
def polycomb_node(slotfile,over,voices,pitch,published,channels=2):
    """A PolyCombBox carrying a converted Reaktor PolyComb state (tools/polycomb importer) with fitted overrides. Returns (node JSON, named preset JSON)."""
    slot=json.load(open(slotfile))['slots'][0]
    c=copy.deepcopy(slot['controls']); c.update(over)      # the slot's own keys only: the node fills what a bank slot leaves out with its defaults
    node={'Channels':str(channels),'Voices':str(voices),'Master':'0.8','Gate':[1.0],'Pitch':[float(pitch)],'Mute_When_Stopped':'1','On':'1','Show':'0','expanded':True,
          'polyComb':c,'polyCombEnvs':slot['envs'],'polyCombExts':slot['exts'],'polyCombLfos':slot['lfos'],'polyCombMatrix':slot['matrix'],
          'polyCombParams':slot.get('params',[]),'polyCombPublished':list(published),'polyCombTimeline':[]}
    for k in published: node[k]=c[k][0] if isinstance(c[k],list) else c[k]
    node['Comb_Pitch']=c['Comb_Pitch'][0]      # also a parameter of the node itself
    preset={'controls':c,'envs':slot['envs'],'exts':slot['exts'],'lfos':slot['lfos'],'matrix':slot['matrix'],'params':slot.get('params',[])}
    return node,preset
HIRA=[0.0,2.0,3.0,7.0,8.0]
# PolyComb A / B (pcab.py): Reaktor spreads the voices over the hirajoshi scale (measured on its renders and the stems); the converted
# pitch maps did not, so the node's own maps are set to that. A: saws 27 st under the note upwards, every comb 20 st under the note.
# B: saw and comb of each voice on the same degree, from 3 st under the note. Comb damping / feedback / levels fitted on band statistics.
# Interval 7 over a span of 16 degrees: the same 16 scale notes, shuffled over the voices, so each of the 4 speakers carries low and high ones (as Reaktor's outputs do)
ABFIT={13:dict(Osc_Map_Mode=1,Osc_Map_Table=HIRA,Osc_Map_Transpose=-27.0,Osc_Map_Interval=7.0,Osc_Map_Span=16.0,Osc_Map_First=1.0,Osc_Map_Version=2,
               Comb_Map_Mode=1,Comb_Map_Table=HIRA,Comb_Map_Transpose=-20.0,Comb_Map_Interval=0.0,Comb_Map_First=1.0,Comb_Map_On=True,
               Post_Filter_Model=1,Comb_Damp=0.45,Comb_Feedback=[0.6],Comb_Mix=[0.55],Osc_Amp=[0.13],LFO1_Beats=[4.0],   # fitted over the whole song against Reaktor with its automation (pcsong.py, pccmpsong.py, pcbal.py): level, bands, saw/comb balance, motion
               #    # damp as the ensemble's own Damp knob; LFO1 twice as fast: the voices' levels then move as in Reaktor (pcmove.py)
               Pitch_External=False,Drone=True,Vib_Rate_Random=0.2),
       14:dict(Osc_Map_Mode=1,Osc_Map_Table=HIRA,Osc_Map_Transpose=-3.0,Osc_Map_Interval=7.0,Osc_Map_Span=16.0,Osc_Map_First=1.0,Osc_Map_Version=2,
               Comb_Map_Mode=1,Comb_Map_Table=HIRA,Comb_Map_Transpose=-3.0,Comb_Map_Interval=7.0,Comb_Map_Span=16.0,Comb_Map_First=1.0,Comb_Map_On=True,
               Post_Filter_Model=1,Comb_Damp=0.86,Comb_Feedback=[0.955],Osc_Amp=[0.13],FM_On=False,LFO1_Spread=0.3,   # spread 0.3: the whole sound swells about 18 dB every 9 beats, as Reaktor's does over the song
               #    # wider phase spread: the voices swell independently, as in Reaktor
               Pitch_External=False,Drone=True,Vib_Rate_Random=0.2)}
ABCUT={13:(47.0,100.0),14:(39.9,80.0)}   # post cutoff = base + slope x Cut, fitted on Reaktor renders at Cut 0.17 (saved), 0.6 and 1.0 (pcab.py stat)
def fn_curve(tr_tl,canvas,node,pname,fn,vmin,vmax,vtype=None):
    b=binding('%s::%s/%s'%(canvas,node,esc(pname)),vtype or VF,'%.6f'%float(fn(np.array([T0]))[0]))
    tr_tl['bindings'].append(b)
    return curve_lane(pname,b['id'],curve_points(fn,vmin,vmax),vmin,vmax)
def note_steps(tr):
    """the pitch of the note sounding at t (held through gaps): for drones that only need the pitch"""
    ns=sorted((a,p) for a,b,p,v in tr['notes'] if b>T0 and a<T1); ts=np.array([a for a,p in ns]); ps=np.array([float(p) for a,p in ns])
    return lambda t: ps[np.clip(np.searchsorted(ts,np.asarray(t,float),side='right')-1,0,len(ps)-1)]
def pin(name,lo=0.0,hi=1.0,val=0.0): return {"Name":name,"expanded":True,"Min":lo,"Max":hi,"Value":val,"Exclude_From_Snapshots":"1"}
def transport_pins(mc,mkey,y):
    """Beat Transport / BPM / Playing pins on a track macro, fed from the Song's Beat Transport node. Returns the routers' keys."""
    keys=[]
    for k,(nm,hi,val) in enumerate((('Beat Transport',999999995904.0,0.0),('BPM',999.0,BPM),('Playing',1.0,0.0))):
        keys.append(mc.add('Router v_f',k+1,pin(nm,0.0,hi,val),(-800.0,y+110.0*k)))
        song.cable('Beat_Transport_1',nm,mkey,nm)
    return keys
def step_random(mc,num,pins_,division,lo,hi,nch,xy):
    """Transport-locked pulses -> one random value held per step -> the same value on every channel. Returns the last node's key.
    division: TransportPulse's list (1 = 1/32, 3 = 1/16, 5 = 1/8 of a whole note; a beat is 1/4)."""
    x,y=xy
    tp=mc.add('SC TransportPulse*',num,{"Barbeats":4.0,"Beattransport":0.0,"Bpm":BPM,"Division":division,"N_Chan":"1","On":"1","Playing":0.0,"expanded":True},(x,y))
    rv=mc.add('SC RandomValues*',num,{"Bias":0.5,"Duplicate":0,"Iquantize":0,"Max":hi,"Min":lo,"N_Chan":"1","On":"1","Reseed":0,"Seed":0,"Trigger":0,"expanded":True},(x+460.0,y))
    cd=mc.add('SC ChannelDuplicator*',num,{"Idx":[0]*nch,"N_Chan":str(nch),"On":"1","expanded":True},(x+920.0,y))
    for r,port in zip(pins_,('Beattransport','Bpm','Playing')): mc.cable(r,'Value',tp,port)
    mc.cable(tp,'Out',rv,'Trigger'); mc.cable(rv,'Out',cd,'In')
    return cd,rv
def blackholes(mc,pins_,division,chance,nch,xy,roll_dy=-420.0):
    """The project's "blackholes" ensemble from simple synths: on every step a random roll decides whether the audio passes
    (probability = chance), the same for every channel. The roll is chance-1 .. chance, and the gate passes In2 while it is above 0."""
    cd,rv=step_random(mc,1,pins_,division,chance-1.0,chance,nch,(xy[0],xy[1]+roll_dy))
    lg=mc.add('SC LogicOps*',1,{"N_Chan":str(nch),"On":"1","Operation":10,"Threshold":0.0,"expanded":True},xy)
    mc.cable(cd,'Out',lg,'In1')
    return lg,rv
def router_out(): return {"Name":"Out","expanded":True,"Exclude_From_Snapshots":"0"}
def fxof(tr,slot): return [f for f in tr['fx'] if f['slot']==slot][0]
I4=np.eye(4); Z4=np.zeros((4,4))

# ---------- audio for wave tracks ----------
def wavwrite(path,x):
    x=np.asarray(x,np.float32); n,ch=x.shape
    open(path,'wb').write(b'RIFF'+struct.pack('<I',36+x.nbytes)+b'WAVEfmt '+struct.pack('<IHHIIHH',16,3,ch,SR,SR*ch*4,ch*4,32)+b'data'+struct.pack('<I',x.nbytes)+x.tobytes())
def wave_clips(tr,layout):
    """one file + clip per REAPER item, cut from the dry (pre-effect) render. layout: channel indexes of the dry file per output channel, -1 = silence"""
    dry,_=read(glob.glob(os.path.join(HERE,'dry','sgd_%02d_*.wav'%tr['idx']))[0])
    os.makedirs(os.path.join(OUT,'samples'),exist_ok=True); clips=[]
    items=sorted([a for a in tr['audio'] if a['pos']+a['len']>T0 and a['pos']<T1],key=lambda a:a['pos'])
    for k,it in enumerate(items):
        a=max(it['pos'],T0); b=min(it['pos']+it['len'],T1)
        # an item ends where the next one on the track starts
        if k+1<len(items): b=min(b,max(items[k+1]['pos'],a))
        i0=int(round((a-T0)*SR)); i1=int(round((b-T0)*SR))
        if k+1<len(items): i1=min(i1,int(round((max(items[k+1]['pos'],T0)-T0)*SR)))
        if i1<=i0: continue
        seg=dry[i0:i1]; x=np.stack([sum(seg[:,k] for k in c) if isinstance(c,tuple) else (seg[:,c] if c>=0 else np.zeros(len(seg))) for c in layout],1)
        fn='t%02d_%02d_%s.wav'%(tr['idx'],k+1,os.path.splitext(os.path.basename(it['file']))[0].replace(' ','_')[:24])
        wavwrite(os.path.join(OUT,'samples',fn),x)
        d=(i1-i0)/SR/SPB
        clips.append(clip(os.path.basename(it['file']),i0/SR/SPB,d,[],waveFilePath=REL+'samples/'+fn,waveFileDurationBeats=d,waveGain=1.0,
            waveCrossfadeCurve="Equal power",waveFadeInTension={"inflection":0.5,"steepness":2.0},waveFadeOutTension={"inflection":0.5,"steepness":2.0},
            waveFadeInBeats=0.0,waveFadeOutBeats=0.0))
    return clips

# ---------- notes ----------
def note_lane(tr,bp,bg,bv):
    ns=[]
    for a,b,p,v in tr['notes']:
        if b<=T0 or a>=T1: continue
        a=max(a,T0); b=min(b,T1)
        ns.append({"durationBeats":(b-a)/SPB,"expression":{},"mutation":0.0,"mutationGroup":0,"pitch":int(p),"probability":1.0,"slide":False,
                   "startBeat":beat(a),"velocity":min(1.0,(v+0.5)/127.0)})
    lo=min(n['pitch'] for n in ns); hi=max(n['pitch'] for n in ns)
    return lane('PianoRoll',tr['name'],bindingIds=[bp,bg,bv],pianoPitchBindingId=bp,pianoGateBindingId=bg,pianoVelocityBindingId=bv,
                pianoNotes=ns,pianoLowPitch=max(0,lo-6),pianoHighPitch=min(127,hi+6),pianoSnapToGrid=False)

# =====================================================================
if os.path.exists(OUT):      # everything is rewritten except the reference renders kept beside the preset
    for entry in os.listdir(OUT):
        if entry=='reference': continue
        full=os.path.join(OUT,entry); shutil.rmtree(full) if os.path.isdir(full) else os.remove(full)
os.makedirs(OUT,exist_ok=True)
root=Canvas(OUT)
songkey,song=root.macro(1,'Song',(0.0,40.0),"0, 129, 255, 255")
SONG='Macro 1'
STRIPNAMES={1:'ritme_3_molt',2:'KICK',3:'NOISE',4:'sinus A',5:'sinus B',6:'TERREMOTo',7:'CLICKS',8:'MONARK',9:'rhythm',10:'QuadFX',
            11:'Arpegi HIRAJOSHI',12:'SpaceSystem HIRAJOSHI',13:'PolyComb A',14:'PolyComb B',15:'MASS',16:'Glass A',17:'Glass B',18:'ATONALS'}
# REAPER tracks kept (6 TERREMOTo dropped at the user's request, 19 is empty); a strip's place in the mixer is its position here
ACTIVE=[i for i in range(1,19) if i!=6]
POS={idx:k+1 for k,idx in enumerate(ACTIVE)}
tracks=[]; strips={}; timeline_keys=[]; gainvec=[1.0]*len(ACTIVE)
song.add('Beat Transport',1,json.load(open(os.path.join(DATA,'Presets','GENERATIVE_MUSIC','196--SPACESYSTEM_GEIGER','Beat_Transport_1.json'))),(-1400.0,40.0))
ROW=110.0
def strip(idx,level,adapt=(0,0,0),balance=0.0,hp=None):
    r,g,b=COLORS[(idx-1)%len(COLORS)]
    s={"name":STRIPNAMES[idx],"color":[r,g,b],"server":SERVER[idx],"level":float(level),"balance":float(balance),"mute":False,"solo":False,"eq":False,"dc":False,
       "sidechain":[0,1.0,10.0,200.0,-18.0,0],"adapt":list(adapt),
       "bands":[[80.0,0.0,1.0],[250.0,0.0,1.0],[1000.0,0.0,1.0],[4000.0,0.0,1.0],[12000.0,0.0,1.0]],"output":0,
       "comp":{"on":False,"threshold":-18.0,"ratio":3.0,"knee":6.0,"attack":10.0,"release":150.0,"makeup":0.0,"auto":False,"rms":0.0,"hpf":20.0,"mix":1.0},
       "rvb":{"on":False,"mix":0.25,"decay":2.5,"size":30.0,"predelay":20.0,"late":0.8,"spread":0.15,"lowpass":10000.0,"hidamp":6.0,"lodamp":0.0,"modrate":0.2,"spin":1.0,"wander":0.25},
       "hp":{"on":False,"freq":80.0,"24dB":False} if hp is None else {"on":True,"freq":float(hp),"24dB":False},
       "sat":{"on":False,"drive":6.0,"warmth":0.0,"tone":20000.0,"output":0.0,"auto":True,"mix":1.0},
       "echo":{"on":False,"delay":0.375,"beats":True,"delayBeats":0.75,"feed":0.45,"cutoff":96.0,"resonance":0.1,"filter":0,"pingpong":0.0,"pingpongMode":0,"mix":0.35},
       "wide":{"on":False,"width":1.0,"diffuse":0.0,"bassMono":False,"bassFreq":150.0},
       "sends":[[0.0,False],[0.0,False],[0.0,False],[0.0,False]]}
    strips[idx]=s; return s
SQ2=2**0.5
# three scsynth servers share the plugin load (a strip's whole chain runs on its strip's server).
# MASS stays with KICK and sinus A: it is ducked by them.
SERVER={1:1,2:0,3:0,4:0,5:0,6:0,7:0,8:0,9:1,10:1,11:1,12:1,13:2,14:2,15:0,16:1,17:1,18:1}
BLOCKS=(2,4,0)
def level_curve(tr_tl,idx,fn,scale):
    """strip level automation = REAPER volume envelope x track volume x scale"""
    key='Level_%d'%POS[idx]; timeline_keys.append(key)
    f=lambda t: fn(t)*scale
    # Mixer Pro names each fader after its strip plus a zero-width space (scMixerPro::syncFaderNames):
    # that, escaped, is the parameter the timeline finds. The key above only makes the hidden handle.
    b=binding('%s::SC_Mixer_Pro_1/%s'%(SONG,esc(STRIPNAMES[idx])+'\u200b'),'f','%.6f'%float(f(T0)))
    tr_tl['bindings'].append(b)
    return curve_lane('Level',b['id'],curve_points(f,0.0,4.0),0.0,4.0), float(f(np.array([T0]))[0])
def param_curve(tr_tl,canvas,node,pname,envkey):
    f=lambda t: envval(envkey,t)
    b=binding('%s::%s/%s'%(canvas,node,esc(pname)),VF,'%.6f'%float(f(np.array([T0]))[0]))
    tr_tl['bindings'].append(b)
    return curve_lane(pname,b['id'],curve_points(f,0.0,1.0),0.0,1.0)
def note_track(tr,idx,canvas,node='SC_VST_1'):
    t=track(tr['name'] if STRIPNAMES[idx]==tr['name'] else STRIPNAMES[idx],idx,channelSource=node,channelCanvas=canvas)
    bp=binding('%s::%s/Pitch'%(canvas,node),VF,'60'); bv=binding('%s::%s/Velocity'%(canvas,node),VF,'0.8'); bg=binding('%s::%s/Gate'%(canvas,node),VI,'0')
    t['bindings']+= [bp,bv,bg]
    t['noteGroups'].append({"id":uid('notes'),"name":tr['name'],"pitch":bp['id'],"gate":bg['id'],"velocity":bv['id'],"duration":"","durationDecided":False,
        "filter":"","filterDecided":False,"stutter":"","stutterDecided":False,"expanded":False,"rowHeight":48.0,"voices":0})
    return t,[note_lane(tr,bp['id'],bg['id'],bv['id'])]

for tr in [TS[i-1] for i in ACTIVE]:
    idx=tr['idx']; mkey,mc=song.macro(idx,STRIPNAMES[idx],(-760.0,40.0+ROW*(idx-1)))
    canvas='%s / Macro %d'%(SONG,idx); F={f['slot']:f for f in tr['fx']}
    X=lambda i: (-320.0+460.0*i,40.0)
    lanes=[]; ttl=None
    if idx==8:                                    # MONARK: an AnalogBox with the fitted sound, in place of the Reaktor ensemble
        node,preset=analogbox_monark()
        mc.add('SC analogBox',1,node,X(0)); mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_analogBox_1','Out','Router_ScBus_1','Value')
        pdir=os.path.join(DATA,'nodeSnapshots','AnalogBox','Presets')
        if os.path.isdir(pdir): json.dump(preset,open(os.path.join(pdir,'sandglassdust Monark.json'),'w'),indent=1)
        ttl=track(STRIPNAMES[idx],idx,channelSource='SC_analogBox_1',channelCanvas=canvas)
        bp=binding('%s::SC_analogBox_1/Pitch'%canvas,VF,'37'); bg=binding('%s::SC_analogBox_1/Gate'%canvas,VF,'0'); ttl['bindings']+=[bp,bg]
        ttl['noteGroups'].append({"id":uid('notes'),"name":tr['name'],"pitch":bp['id'],"gate":bg['id'],"velocity":"","duration":"","durationDecided":False,
            "filter":"","filterDecided":False,"stutter":"","stutterDecided":False,"expanded":False,"rowHeight":48.0,"voices":1})
        nl=note_lane(tr,bp['id'],bg['id'],''); nl['bindingIds']=[bp['id'],bg['id']]; lanes=[nl]
        # the fitted voice at Master 0.8 sat 7.4 dB under the stem (mono voice; the node's own spreading may move this a little)
        strip(idx,tr['vol']*SQ2*10**(json.load(open(os.path.join(HERE,'abfit.json')))['gain']/20))
    elif idx==7:                                  # CLICKS: the Click synth through a resonant 2-pole low-pass (fitted to the stem's click)
        cf=json.load(open(os.path.join(HERE,'clickfit.json')))
        mc.add('SC Click*',1,{"N_Chan":"2","Trigger":[0],"Levels":[round(cf['gain'],3),min(1.0,round(cf['gain']*1.041,3))],"expanded":True},X(0))
        mc.add('SC RLPF*',1,{"N_Chan":"2","Cutp":[round(cf['cutp'],2)],"Q":[round(cf['q'],3)],"Mix":[1.0],"expanded":True},X(1))
        mc.add('Router ScBus',1,router_out(),X(2)); mc.cable('SC_Click*_1','Out','SC_RLPF*_1','In'); mc.cable('SC_RLPF*_1','Out','Router_ScBus_1','Value')
        ttl=track(STRIPNAMES[idx],idx,channelSource='SC_Click*_1',channelCanvas=canvas)
        bt=binding('%s::SC_Click*_1/Trigger'%canvas,VI,'0'); ttl['bindings'].append(bt)
        blocks=[{"startBeat":beat(max(a,T0)),"durationBeats":(min(b,T1)-max(a,T0))/SPB,"velocity":1.0} for a,b,p,v in tr['notes'] if b>T0 and a<T1]
        lanes=[lane('MultiGate','clicks',bindingIds=[bt['id']],multiGateRows=[blocks],multiRowCount=1)]
        lv=tr['vol']*SQ2
        if lv>4.0: gainvec[POS[idx]-1]=2.0; lv/=2.0
        strip(idx,lv)
    elif idx==12:                                 # SpaceSystem: a local copy of the SPACE_SYSTEM_GUI macro (the Oceanode port), retuned to the stem's pitches
        lib=os.path.join(DATA,'Macros','AUDIO','SPACE_SYSTEM_GUI')
        mc.copy_from=lib
        # Resonator fundamentals read from the stem (peaks to the cent, harmonics sieved out): C# hirajoshi. One bank sits 19 cents flat
        # (36.79 48.79 51.85 55.82 60.78 63.82), the other about 8 sharp with each resonator a little off (57.10 61.12 68.96 73.01 75.20 76.07).
        A=[37.0,49.0,52.0,56.0,61.0,64.0]; B=[57.0,61.0,69.0,73.0,75.0,76.0]; TRS={'Macro_4':-0.19,'Macro_5':0.08}; DET={'Macro_4':0.03,'Macro_5':0.1}
        def snaps(j):       # the macro's own GUI snapshots are recalled on load: they must hold the same values
            for bank in j.get('banks',[]):
                for sn in bank.get('snapshots',[]):
                    pv=sn.get('parameterValues',{})
                    for m,notes in (('Macro_4',A),('Macro_5',B)):
                        if m+'/Notes' in pv: pv[m+'/Notes']['value']=notes
                        if m+'/Transpose' in pv: pv[m+'/Transpose']['value']=[TRS[m]]
                        if m+'/Detune' in pv: pv[m+'/Detune']['value']=[DET[m]]
                    for m in ('Macro_1','Macro_2','Macro_3'):     # the three sources fire on the 16th-note grid, as the project's "Periodic" ensemble does
                        if m+'/Quantize_to_Clock' in pv: pv[m+'/Quantize_to_Clock']['value']=[1.0]
                        if m+'/Clock_Division' in pv: pv[m+'/Clock_Division']['value']=3.0
        src={'Quantize_to_Clock':1.0,'Clock_Division':'3'}
        mc.edits={'Macro_4.json':{'Notes':A,'Transpose':TRS['Macro_4'],'Detune':DET['Macro_4']},'Macro_5.json':{'Notes':B,'Transpose':TRS['Macro_5'],'Detune':DET['Macro_5']},'Macro_1.json':src,'Macro_2.json':src,'Macro_3.json':src,
                  'custom_gui_snapshots.json':snaps}
        song.nodes[mkey][2].update({'Bar_Beats':4.0,'Master':0.5074999928474426,'Beat_Transport':0.0,'BPM':BPM,'Playing':0.0,'Dropdown':'0'})
        for pin_src,pin_ in (('BPM','BPM'),('Beat Transport','Beat_Transport'),('Playing','Playing')): song.cable('Beat_Transport_1',pin_src,mkey,pin_)
        ttl=track(STRIPNAMES[idx],idx,channelSource='SC_LinearGain*_2',channelCanvas=canvas)
        # In REAPER the ensemble only sounds while the track's notes are held (72-94.5 s and 120-132 s in the stem; the retrigger at 132 s
        # fell inside a mute and never sounded): a Level curve gates the strip, with the stem's decay after a note ends (-16 dB, then about 4.7 dB/s).
        held=[(72.0,94.5),(120.0,132.0)]
        def ssgate(t):
            t=np.asarray(t,float); g=np.zeros_like(t)
            for a,b in held:
                g=np.where((t>=a)&(t<b),1.0,g); rel=(t>=b)&(t<b+12.0); g=np.where(rel,np.maximum(g,10**((-16.0-4.67*(t-b))/20.0)),g)
            return g
        l,l0=level_curve(ttl,idx,ssgate,tr['vol']); lanes.append(l); strip(idx,l0,BLOCKS,hp=112.0)
    elif idx in (2,3,4,5):                        # plain stereo instrument: plugin L -> L, R -> R
        slot=[f['slot'] for f in tr['fx'] if 'VST3i' in f['name'] and not f['bypass']][0]
        mc.add('SC VST',1,vst_node(1,F[slot]),X(0)); mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas)
        lv=tr['vol']*SQ2
        if lv>4.0: gainvec[POS[idx]-1]=2.0; lv/=2.0
        strip(idx,lv)
    elif idx==6:                                  # quad instrument, four separate outputs
        mc.add('SC VST',1,vst_node(1,F[1],4,(I4,I4,Z4)),X(0)); mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas)
        if idx==6:
            l,l0=level_curve(ttl,idx,lambda t: envval(('6','Volume'),t),tr['vol']); lanes.append(l); strip(idx,l0,BLOCKS)
        else: strip(idx,tr['vol'],BLOCKS,hp=112.0)
    elif idx in (13,14):                          # PolyComb A / B: PolycombBetaBox (the ensemble's own voice chain, 4 outputs as the quad ensemble) -> the quad effect (still Reaktor)
        import re,beta
        src=open(os.path.join(ADDON,'synthdefs','Source','Special','polycombbetabox.scd')).read()
        vals={m.group(1):float(m.group(2)) for m in re.finditer(r"f\.\(\\(\w+), ([-0-9.]+),",src)}          # the SynthDef's defaults = the ensemble's state A
        vals.update({m.group(1):float(m.group(2)) for m in re.finditer(r"OceanodeParameterDropdown\.kr\(\\(\w+), ([0-9]+),",src)})
        drops=set(re.findall(r"OceanodeParameterDropdown\.kr\(\\(\w+),",src))
        if idx==14: vals.update(beta.STATE_B)                                                       # state B (tools/sandglassdust/beta.py)
        KN={'Cut':'Comb_oscillator:POST-CUT:Cut / Reaktor 6','Viba':'Global Pitch:VibA / Reaktor 6','Vibf':'Global Pitch:VibF / Reaktor 6',
            'Fine':'Global Pitch:fine / Reaktor 6','Bend':'Global Pitch:bend / Reaktor 6','Detune':'Global Pitch:Detune / Reaktor 6'}
        ev=lambda name: (lambda t,idx=idx,name=name: envval((str(idx),name),t)); t0=np.array([T0])
        pf=note_steps(tr)
        if BOXNODE:
            sys.path.insert(0,os.path.join(ADDON,'tools','polycombbeta')); import bank as pbank
            KN={pbank.key_of(k.lower()):e for k,e in KN.items()}                                  # the Box's keys: Vib_A, Vib_F ...
            state={pbank.key_of(k):(int(v) if k in drops else float(v)) for k,v in vals.items() if k!='bpm'}   # Tempo Sync (on): the patch's tempo
            for k,e in KN.items(): state[k]=float(ev(e)(t0)[0])
            node={"Show":"0","Channels":"4","Gate":[0.0],"Pitch":[float(pf(t0)[0])],"Master":1.0,"On":"1","expanded":True,
                  "polycombBetaBox":state,"polycombBetaBoxPublished":list(KN),"polycombBetaBoxTimeline":[]}
            for k in KN: node[k]=state[k]
            PCN='SC polycombBetaBox'
        else:
            node={"N_Chan":"4","expanded":True,"Pitch":[float(pf(t0)[0])],"Gate":[0.0]}
            for k,v in vals.items(): node[k.capitalize()]=int(v) if k in drops else float(v)
            node['Bpm']=float(BPM)
            for k,e in KN.items(): node[k]=float(ev(e)(t0)[0])
            PCN='SC PolycombBetaBox*'
        PCK=PCN.replace(' ','_')+'_1'
        mc.add(PCN,1,node,X(0))
        I,O,T=pins.pinmats(F[2],False); mc.add('SC VST',1,vst_node(1,F[2],4,(I,O,T)),X(1))
        mc.add('Router ScBus',1,router_out(),X(2)); mc.cable(PCK,'Out','SC_VST_1','In'); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value')
        ttl=track(STRIPNAMES[idx],idx,channelSource=PCK,channelCanvas=canvas)
        bp=binding('%s::%s/Pitch'%(canvas,PCK),VF,'57'); bg=binding('%s::%s/Gate'%(canvas,PCK),VF,'0'); ttl['bindings']+=[bp,bg]
        ttl['noteGroups'].append({"id":uid('notes'),"name":tr['name'],"pitch":bp['id'],"gate":bg['id'],"velocity":"","duration":"","durationDecided":False,
            "filter":"","filterDecided":False,"stutter":"","stutterDecided":False,"expanded":False,"rowHeight":48.0,"voices":1})
        nl=note_lane(tr,bp['id'],bg['id'],''); nl['bindingIds']=[bp['id'],bg['id']]; lanes=[nl]
        # the six automated knobs keep the ensemble's own 0..1 ranges: the curves are REAPER's envelopes as they are
        for k,e in KN.items(): lanes.append(fn_curve(ttl,canvas,PCK,k,ev(e),0.0,1.0,'f'))
        l,l0=level_curve(ttl,idx,lambda t,idx=idx: envval((str(idx),'Volume'),t),tr['vol']); lanes.append(l); strip(idx,l0,BLOCKS)
    elif idx==15:                                 # MASS: a PolyCombBox with the converted and fitted Reaktor state, ducked from the Song canvas
        cutenv=('15','Comb_oscillator:POST-CUT:Cut / Reaktor 6'); cutfn=lambda t: np.minimum(135.0,20.0+115.0*envval(cutenv,t))   # the ensemble's Cut knob 0..1 onto the post cutoff (fitted on band statistics, massstat.py)
        over=dict(MASSFIT); over['Post_Cutoff']=[float(cutfn(np.array([T0]))[0])]
        pf=note_steps(tr)
        node,preset=polycomb_node(os.path.join(HERE,'polycomb','mass_converted_v2.json'),over,16,pf(np.array([T0]))[0],['Post_Cutoff'])
        mc.add('SC polycombBox',1,node,X(0)); mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_polycombBox_1','Out','Router_ScBus_1','Value')
        pdir=os.path.join(DATA,'nodeSnapshots','PolyComb','Presets')
        if os.path.isdir(pdir): json.dump(preset,open(os.path.join(pdir,'sandglassdust MASS.json'),'w'),indent=1)
        ttl=track(STRIPNAMES[idx],idx,channelSource='SC_polycombBox_1',channelCanvas=canvas)
        lanes.append(fn_curve(ttl,canvas,'SC_polycombBox_1','Pitch',pf,48.0,84.0))
        lanes.append(fn_curve(ttl,canvas,'SC_polycombBox_1','Post_Cutoff',cutfn,0.0,135.0))
        l,l0=level_curve(ttl,idx,lambda t: envval(('15','Volume'),t),tr['vol']*SQ2); lanes.append(l); strip(idx,l0)
    elif idx==9:                                  # rhythm: one bar of TRK-01 sampled dry, looped -> blackholes -> band-pass (random steps) -> compressor -> MSMAX
        bar=np.load(os.path.join(HERE,'nrt','trk.npy') if os.path.exists(os.path.join(HERE,'nrt','trk.npy')) else os.path.join(HERE,'data','trk01_dry_9bars.npy'))[int(3.0*SR):int(6.0*SR)]      # the second bar of the dry Reaktor render (starts on a bar line)
        os.makedirs(os.path.join(OUT,'samples'),exist_ok=True)
        wavwrite(os.path.join(OUT,'samples','trk01_bar.wav'),np.stack([bar[:,0],bar[:,0]],1))   # REAPER's pins fed the chain TRK-01's left output on both channels
        ttl=track(STRIPNAMES[idx],idx,isWaveTrack=True,waveTrackHeight=48.0,channelSource='SC_Timeline_Wave_Track_1',channelCanvas=canvas)
        ttl['clips']=[clip('TRK-01 bar',0.0,BEATS,[],waveFilePath=REL+'samples/trk01_bar.wav',waveFileDurationBeats=4.0,contentDurationBeats=4.0,waveGain=1.0,waveLoop=True,
            contentOffsetBeats=0.0,waveCrossfadeCurve="Equal power",waveFadeInTension={"inflection":0.5,"steepness":2.0},waveFadeOutTension={"inflection":0.5,"steepness":2.0},
            waveFadeInBeats=0.0,waveFadeOutBeats=0.0)]
        mc.add('SC Timeline Wave Track',1,{"Mute_When_Stopped":"0","Playback_Rate":"1","Volume":"1","Wave_Track":"0","expanded":True,"Channel_Track":"root#tl_1|"+ttl['id']},X(0))
        tp=transport_pins(mc,mkey,-380.0)
        # blackholes as in this chain's saved state: a roll every 1/32 note, about half of them pass
        lg,rv=blackholes(mc,tp,1,0.5,2,X(1),roll_dy=-860.0)
        # In place of the project's third Reaktor (LiveBuffer): a band-pass, resonance 0.65, whose cutoff
        # jumps to a new random pitch between 20 and 120 on every 8th note (transport pulses -> a held random value, at audio rate).
        mc.add('SC BandpassFilter*',1,{"N_Chan":"2","Cutp":[70.0],"Q":[0.65],"Amp":[1.0],"Levels":[1.0],"expanded":True},X(2))
        cd2,rv2=step_random(mc,2,tp,5,20.0,120.0,2,(X(1)[0],-380.0))
        mc.cable(cd2,'Out','SC_BandpassFilter*_1','Cutp')
        mc.comments=[('BLACKHOLES GATE: a roll every 1/32 note, about half pass',X(1)[0]-40.0,-900.0,1400.0,330.0),
                     ('BAND-PASS CUTOFF: a new random pitch 20..120 every 8th note -> Cutp',X(1)[0]-40.0,-460.0,1400.0,330.0)]
        mc.add('SC CompressorPro*',1,{"N_Chan":"2","Threshold":-24.35,"Ratio":6.7,"Knee":4.71,"Attack":5.3,"Release":83.0,"Range":60.0,"Makeup":8.65,
            "Automakeup":0,"Link":1.0,"Rms":1.0,"Schpf":104.0,"Keysource":0,"Lookahead":0,"Mix":1.0,"Rmswindow":25.3,"Sclpf":490.0,"expanded":True},X(3))
        # MSMAX (the chain's last Reaktor) as the MSMax SynthDef, measured from the ensemble: +6 dB into a zero-latency limiter, half mixed with the dry signal, then a limiter
        mc.add('SC MSMax*',1,{"N_Chan":"2","Amount":[6.0],"Max":1,"Release":[100.0],"Mix":[0.5],"Limit":1,"Limitrelease":[100.0],"expanded":True},X(4)); mc.add('Router ScBus',1,router_out(),X(5))
        mc.cable('SC_Timeline_Wave_Track_1','Out',lg,'In2'); mc.cable(lg,'Out','SC_BandpassFilter*_1','In'); mc.cable('SC_BandpassFilter*_1','Out','SC_CompressorPro*_1','In')
        mc.cable('SC_CompressorPro*_1','Out','SC_MSMax*_1','In'); mc.cable('SC_MSMax*_1','Out','Router_ScBus_1','Value')
        strip(idx,tr['vol']*SQ2)
    elif idx==11:                                 # Arpegi: Prism -> OhmBoyz, summed to mono and heard on the left only (as the project's routing does)
        mc.add('SC VST',1,vst_node(1,F[1]),X(0)); mc.add('SC VST',2,vst_node(2,F[2]),X(1))
        mc.add('SC ChannelMapper*',1,{"N_Chan":"2","Mapping":[1,1],"Gaincomp":[1,1],"expanded":True},X(2)); mc.add('Router ScBus',1,router_out(),X(3))
        mc.cable('SC_VST_1','Out','SC_VST_2','In'); mc.cable('SC_VST_2','Out','SC_ChannelMapper*_1','In'); mc.cable('SC_ChannelMapper*_1','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas); strip(idx,tr['vol']*2.2268,balance=-1.0)
    elif idx==1:                                  # ritme: audio -> blackholes (built from simple synths), its chance automated
        ttl=track(STRIPNAMES[idx],idx,isWaveTrack=True,waveTrackHeight=48.0,channelSource='SC_Timeline_Wave_Track_1',channelCanvas=canvas)
        # REAPER's pins gave L on the front pair and L+R twice on the rear pair: as a stereo file that is [L, L+R]
        ttl['waveVolumePoints']=[]; ttl['clips']=wave_clips(tr,[0,(0,1)])
        mc.add('SC Timeline Wave Track',1,{"Mute_When_Stopped":"0","Playback_Rate":"1","Volume":"1","Wave_Track":"0","expanded":True,
               "Channel_Track":"root#tl_1|"+ttl['id']},X(0))
        tp=transport_pins(mc,mkey,-380.0)
        c0=float(envval(('1','chance / Reaktor 6 FX'),np.array([T0]))[0])
        lg,rv=blackholes(mc,tp,3,c0,2,X(1))
        mc.add('Router ScBus',1,router_out(),X(2)); mc.cable('SC_Timeline_Wave_Track_1','Out',lg,'In2'); mc.cable(lg,'Out','Router_ScBus_1','Value')
        strip(idx,tr['vol']*SQ2,(0,2,0))
    elif idx in (10,16,17,18):                    # audio tracks
        layout={10:[0,1,2,3],16:[0,1],17:[0,1],18:[0,1,2,3]}[idx]
        ttl=track(STRIPNAMES[idx],idx,isWaveTrack=True,waveTrackHeight=48.0,channelSource='SC_Timeline_Wave_Track_1',channelCanvas=canvas)
        ttl['waveVolumePoints']=[]; ttl['clips']=wave_clips(tr,layout)
        mc.add('SC Timeline Wave Track',1,{"Mute_When_Stopped":"0","Playback_Rate":"1","Volume":"1","Wave_Track":"0","expanded":True,
               "Channel_Track":"root#tl_1|"+ttl['id']},X(0))
        if False: pass
        elif idx==10:
            mc.add('SC VST',1,vst_node(1,F[1],4,pins.pinmats(F[1],True)),X(1)); mc.add('Router ScBus',1,router_out(),X(2))
            mc.cable('SC_Timeline_Wave_Track_1','Out','SC_VST_1','In'); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value'); strip(idx,tr['vol'],BLOCKS)
        else:
            mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_Timeline_Wave_Track_1','Out','Router_ScBus_1','Value')
            if idx==18: strip(idx,tr['vol'],BLOCKS)
            else: strip(idx,tr['vol']*SQ2,(0,2,0))
    if lanes: ttl['clips']=[clip(STRIPNAMES[idx],0.0,BEATS,lanes)]
    tracks.append(ttl)
    if idx==1:   # the gate's chance, automated as in the project (a wave track holds no lanes): the roll's Max = chance, Min = chance - 1
        at=track('ritme chance',idx); f=lambda t: envval(('1','chance / Reaktor 6 FX'),t); ls=[]
        for par,lo,hi in (('Max',0.0,1.0),('Min',-1.0,0.0)):
            b=binding('%s::SC_RandomValues*_1/%s'%(canvas,par),VF,'%.6f'%(float(f(np.array([T0]))[0])+lo)); at['bindings'].append(b)
            ls.append(curve_lane('chance ('+par+')',b['id'],curve_points(f,0.0,1.0),lo,hi))
        at['clips']=[clip('chance',0.0,BEATS,ls)]
        tracks.append(at)
    if idx!=15: song.cable(mkey,'Out','SC_Mixer_Pro_1',STRIPNAMES[idx])
TID={i:None for i in ACTIVE}
for t in tracks:
    for i,n in STRIPNAMES.items():
        if t['name']==n: TID[i]=t['id']

# ---------- Song canvas: MASS ducked by KICK + sinus A, mixer, output ----------
EX=-360.0; y15=40.0+ROW*14
song.add('SC LinearGain*',1,{"N_Chan":"2","Gain":float(TS[1]['vol']),"expanded":True},(EX,y15-480.0))
song.add('SC AudioMerge*',1,{"N_Chan":"2","On":"1","nInputs":"2","expanded":True},(EX,y15-310.0))
song.add('SC CompressorPro*',1,{"N_Chan":"2","Threshold":-11.79,"Ratio":100.0,"Knee":11.0,"Attack":0.16,"Release":25.0,"Range":60.0,"Makeup":0.0,
    "Automakeup":0,"Link":1.0,"Rms":1.0,"Schpf":20.0,"Keysource":1,"Lookahead":0,"Mix":1.0,"Rmswindow":157.6,"Sclpf":20000.0,"expanded":True},(EX,y15-40.0))
# the key in REAPER was channels 3-4: KICK and sinus A sends (the instrument's own outputs 3-4 were silent)
song.cable('Macro_15','Out','SC_CompressorPro*_1','In')
song.cable('Macro_2','Out','SC_LinearGain*_1','In'); song.cable('SC_LinearGain*_1','Out','SC_AudioMerge*_1','In1')
song.cable('Macro_4','Out','SC_AudioMerge*_1','In2')
song.cable('SC_AudioMerge*_1','Out','SC_CompressorPro*_1','Sidechain'); song.cable('SC_CompressorPro*_1','Out','SC_Mixer_Pro_1','MASS')
MASTER=0.3213
mixer={"Follow_Graph_Server":"0","Gain_Vec":gainvec,"Master_Level":MASTER,"Mute_Pauses_Sources":"0","Mute_When_Stopped":"0","N_Chan":"2","Num_Inputs":str(len(ACTIVE)),
       "Pause_Delay":"2","Show":"1","Show_Faders":"0","VU_Attack":"10","VU_Release":"300","expanded":True,
       "mixerPro":{"buses":[],"faderNamesFollowTracks":True,"inputNamesFollowTracks":True,
           "master":{"eq":{"bands":[[80.0,0.0,1.0],[250.0,0.0,1.0],[1000.0,0.0,1.0],[4000.0,0.0,1.0],[12000.0,0.0,1.0]],"on":False},"hp":{"24dB":True,"freq":30.0,"on":False},
                     "lim":{"ceiling":-0.3,"on":False},"max":{"ceiling":-0.3,"character":4.0,"drive":3.0,"isp":True,"on":False}},
           "numBuses":0,"numChannels":2,"numReturns":0,"numTracks":len(ACTIVE),"published":[],"returns":[],"showFaders":False,"timeline":timeline_keys,
           "tracks":[strips[i] for i in ACTIVE]}}
song.add('SC Mixer Pro',1,mixer,(0.0,40.0))
for sv in range(3):
    song.add('SC Output',sv+1,{"Chan":"0","Delay_Ms":"0","Mute_When_Stopped":"0","Server":str(sv),"expanded":True},(2400.0,40.0+190.0*sv))
    song.cable('SC_Mixer_Pro_1','Out S%d'%(sv+1),'SC_Output_%d'%(sv+1),'In')

# ---------- mute tracks ----------
def gate_blocks(intervals):
    return [{"startBeat":beat(a),"durationBeats":(b-a)/SPB,"velocity":1.0} for a,b in intervals if b>a]
def mute_track(name,intervals,all_,targets):
    l=lane('MultiGate',name,multiGateRows=[gate_blocks(intervals)],multiRowCount=1,pianoMonophonic=True)
    return track(name,1,isMuteTrack=True,muteAll=all_,muteTracks=targets,muteGlideMs=1.0,color={"a":255,"b":160,"g":150,"r":150},
                 clips=[clip(name,0.0,BEATS,[l])])
MASTER_MUTES=[(74.625,74.8125),(75.28125,75.375),(77.34375,77.4375),(80.25,80.4375),(83.625,83.8125),(86.34375,86.4375),(89.25,89.4375),
              (90.65625,90.75),(92.8125,93.0),(93.375,93.46875),(94.875,95.0625)]
def env_mutes(trk):
    r=model.r; t=r.kids('TRACK')[trk-1]; e=t.kid('MUTEENV'); pts=[(float(p[1]),float(p[2])) for p in e.vals('PT')]
    out=[]; 
    for (ta,va),(tb,vb) in zip(pts,pts[1:]+[(1e9,pts[-1][1])]):
        if va<0.5: out.append((max(ta,T0),min(tb,T1)))
    # merge
    m=[]
    for a,b in out:
        if b<=a: continue
        if m and abs(m[-1][1]-a)<1e-6: m[-1]=(m[-1][0],b)
        else: m.append((a,b))
    return m
tracks.append(mute_track('Master mute',MASTER_MUTES,True,[]))
tracks.append(mute_track('rhythm mute',env_mutes(9),False,[TID[9]]))
tracks.append(mute_track('SpaceSystem mute',env_mutes(12),False,[TID[12]]))

# ---------- timeline ----------
tl=copy.deepcopy(tl203); tl['timelines']=[]; tl['markers']=[]
tl['tempo']=copy.deepcopy(TEMPO_T)
one={"clipGroups":[],"id":"tl_1","loop":{"enabled":False,"endBeat":BEATS,"startBeat":0.0},
     "play":{"bpm":BPM,"followClockTempo":False,"loop":{"enabled":False,"endBeat":BEATS,"startBeat":0.0},"name":"","quantize":2,"tempo":copy.deepcopy(TEMPO_T),
             "tempoRatio":1.0,"timeSignature":{"denominator":4,"numerator":4}},
     "tempo":copy.deepcopy(TEMPO_T),"timeSignature":{"denominator":4,"numerator":4},"version":17,"tracks":tracks}
tl['timelines']=[one]
root.write()
W=lambda n,o: json.dump(o,open(os.path.join(OUT,n),'w'),indent=1)
W('timeline.json',tl); W('transport.json',{"bpm":BPM})
if os.path.exists(os.path.join(REF203,'layout.json')): shutil.copy(os.path.join(REF203,'layout.json'),os.path.join(OUT,'layout.json'))
print('written',OUT); print('tracks',[(t['name'],len(t['clips']),sum(len(l.get('pianoNotes',[]))+len(l.get('curvePoints',[])) for c in t['clips'] for l in c['lanes'])) for t in tracks])
print('levels',{i:round(strips[i]['level'],3) for i in strips},'gainvec',gainvec)
