#!/usr/bin/env python3.14
# Generates Presets/GENERATIVE_MUSIC/204--SANDGLASSDUST from the REAPER project model.
import json, os, copy, base64, struct, shutil, glob, sys
import numpy as np
import model, pins
from wavio import read
HERE=os.path.dirname(os.path.abspath(__file__))
DATA=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')
ADDON=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider')
NATIVE=bool(os.environ.get('SGD_NATIVE'))    # SGD_NATIVE=1: preset 206, the Reaktor ensembles as SynthDef graphs (quad_fx ...) and PolyComb A / B on the Box node
BOXNODE=NATIVE or bool(os.environ.get('SGD_BOX'))      # SGD_BOX=1: preset 205, PolyComb A / B on the Box node (its window, snapshots, modulation)
RKFX=not NATIVE                              # quad_fx stays the Reaktor ensemble
BANK='GENERATIVE_MUSIC'; NAME=os.environ.get('SGD_NAME') or ('206--SANDGLASSDUST_ALLNATIVE' if NATIVE else '205--SANDGLASSDUST_BOX' if BOXNODE else '204--SANDGLASSDUST')
OUT=os.path.join(DATA,'Presets',BANK,NAME)
# where the audio tracks' clips come from when REAPER's dry renders (HERE/dry) are not there: a preset this generator wrote before
SAMPLES_FROM=os.environ.get('SGD_SAMPLES') or os.path.join(DATA,'Presets',BANK,'204--SANDGLASSDUST_NATIVE','samples')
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
# ---------- quad_fx.ens as regular SynthDefs (tools/sandglassdust/quadfx notes in README) ----------
# The ensemble: per channel a Core compressor with saturation (unlinked) -> delay with a low pass in its loop and on its output,
# equal power dry / wet x 1.414 -> Micro Space per stereo pair. Compressor and delay null against Reaktor (-53 dB or better);
# MicroSpace is the same cell: equal level and decay, one early reflection of the left side a sample apart at Size 71.
QSTEP={3:1,4:1,11:1,12:1,5:.02,6:.02,7:.02,8:.5,13:1,14:.01,15:.25,16:.25,17:.01,18:.01,23:1,24:1,25:1,26:.01,27:.5,28:.25,29:1}
def quadfx_params(presetfile):
    """the state's controls -> the SynthDefs' parameters. Reaktor's older faders floor the position's value to the fader's step (measured: Size 71.65 plays as 71)."""
    sys.path.insert(0,os.path.join(ADDON,'tools','sandglassdust')); import pcstate
    st={k:v[1] for k,v in pcstate.state_records(presetfile)[1].items() if not isinstance(v[1],(bytes,bytearray))}
    def f(i,lo,hi):
        v=lo+(hi-lo)*st[i]; q=QSTEP[i]; return float(lo+np.sign(hi-lo)*np.floor(abs(v-lo)/q+1e-4)*q)
    p={'comp_on':st.get(34,1)==1,'delay_on':st.get(2,0)>0}
    m=f(7,0,1); dry=1.414*np.sqrt(1-m); wet=1.414*np.sqrt(m)
    t=240000.0*round(f(3,1,16))/(BPM*16); dec=10**(f(8,46,100)/20)       # 16th notes -> ms; RT60 in ms
    p['comp']={"Threshold":f(24,-60,0),"Ratio":f(26,0,1),"Knee":f(29,1,48),"Attack":10**(f(23,-20,80)/20),"Release":10**(f(25,0,100)/20),"Drive":f(28,24,-6),
               "Makeup":f(27,-24,24)+(20*np.log10(dry) if p['delay_on'] else 0.0),"Mix":1.0}     # the delay's dry gain rides on the makeup
    p['svf']={"Cutp":f(5,0,127),"Res":f(6,0,0.9),"Type":2}
    p['delay']={"Time":t,"Feedback":10**(-3*t/dec),"Cutp":f(5,0,127),"Res":f(6,0,0.9),"Type":2,"Mix":1.0}
    p['wetdry']=float(wet/dry); p['dry']=float(dry)
    p['rev']={"Size":f(13,0,100),"Mod":f(14,0,1),"Lo":f(15,-12,12),"Hi":f(16,-12,12),"Position":f(17,0,1),"Mix":f(18,0,1)}
    return p
def quadfx_graph(mc,src,p,x0,y0,nums):
    """4-channel quad_fx after the node `src` (its Out). nums: first free instance number per node type. Returns the last node's key."""
    DX,DY=460.0,430.0; P=lambda c,r: (x0+DX*c,y0+DY*r); col=0
    n=lambda t: nums.setdefault(t,1)
    def add(typ,params,xy):
        k=mc.add(typ,n(typ),dict(params,expanded=True),xy); nums[typ]+=1; return k
    if p['comp_on']:
        # the ensemble compresses each channel on its own: one channel per compressor (the others silent), summed back
        mg=add('SC AudioMerge*',{"N_Chan":"4","On":"1","nInputs":"4"},P(2,0))
        for c in range(4):
            cm=add('SC ChannelMapper*',{"N_Chan":"4","Mapping":[c+1 if i==c else 0 for i in range(4)],"Gaincomp":[0,0,0,0]},P(0,c))
            sc_=add('SC SaturatingCompressor*',dict(p['comp'],N_Chan="4"),P(1,c))
            mc.cable(src,'Out',cm,'In'); mc.cable(cm,'Out',sc_,'In'); mc.cable(sc_,'Out',mg,'In%d'%(c+1))
        src=mg; col=3
    if p['delay_on']:
        # wet branch: the echo's low pass (before the delay: the same as after it), the delay with the low pass in its feedback, the wet / dry ratio
        sv=add('SC CompensatedSVF*',dict(p['svf'],N_Chan="4"),P(col,1)); dl=add('SC FilteredFeedbackDelay*',dict(p['delay'],N_Chan="4"),P(col+1,1))
        lg=add('SC LinearGain*',{"N_Chan":"4","Gain":p['wetdry']},P(col+2,1)); mg=add('SC AudioMerge*',{"N_Chan":"4","On":"1","nInputs":"2"},P(col+3,0))
        mc.cable(src,'Out',sv,'In'); mc.cable(sv,'Out',dl,'In'); mc.cable(dl,'Out',lg,'In'); mc.cable(src,'Out',mg,'In1'); mc.cable(lg,'Out',mg,'In2')
        src=mg; col+=4
    rv=add('SC MicroSpace*',dict(p['rev'],N_Chan="4",On="1"),P(col,0)); mc.cable(src,'Out',rv,'In')
    return rv,col+1
# ---------- NOISE, sinus A, sinus B: one Piano Roll lane per track (tools/sandglassdust/onelane/REPORT.md) ----------
# Replaces in gen.py the block from "SINUS = {" down to the end of noise_track (SINUS, SINUS_GHOSTS, SINUS_GHOST_BEATS,
# SINUS_PITCH_LEAD, sinus_graph, NOISE_*, noise_cutoffs, noise_peak, noise_track). The calls in the track loop stay as they are:
#     elif NATIVE and idx==3:      ttl,lanes=noise_track(mc,X,canvas,tr)
#     elif NATIVE and idx in (4,5): ttl,lanes=sinus_graph(idx,tr,mc,canvas,X); strip(idx,tr['vol']*SQ2)
# gen.py names used: track, binding, lane, beat, uid, router_out, strip, STRIPNAMES, T0, T1, SPB, VF, SQ2.
#
# Each track is played by ONE ordinary note lane (pitch, gate, velocity per note, notes as long as they were played), bound to
# three parameters of the track's own canvas. The graph does what the extra lanes did before:
#   Gate In  (Sample and Hold, Gate held at 1: follows its Input)  <- the lane's gate, as an audio signal
#   Note On  (LogicOps OR, threshold 0.99)                          1 from the LAST sample of the control block in which the gate
#            rose to the first sample of the block in which it fell. By then everything the lane wrote with the gate (pitch,
#            velocity) has arrived, also when it was written on the very same instant (Render Audio): it starts the
#            envelope(s) and resets the oscillator phase.
#   Pitch In (Sample and Hold, Gate held at 1)                      <- the lane's pitch, as an audio signal (no smoothing: Sig would
#                                                                      glide 1/30 s). The lane holds a voice's pitch until that voice's
#                                                                      next note, so the release keeps its pitch.
#   the envelope's Peak                                             <- the lane's velocity (EventADSR takes Peak when it starts)
# The envelope's Gate takes Gate In itself, so a note sounds as long as it was written (on average; each end moves to the next
# control-block boundary, at most 64 samples).

SINUS = {
    # times in ms = 10 ** (fader dB / 20), the fader value snapped DOWN to its step (measured, tools/sandglassdust/sinus/REPORT.md).
    # The level is the note's velocity (velocity / 127 = Reaktor's gate level x Level 1).
    4: dict(amp=dict(Attack=1.122018, Decay=7.943282, Sustain=1.0, Release=56.234133),      # A 1.73 -> 1 dB, D 18 dB, S 1, R 35.43 -> 35 dB
            phase=-0.033205),                                                            # Reaktor's mean phase; 0.000786 = zero phase at the onset
    5: dict(amp=dict(Attack=0.630957, Decay=100000.0, Sustain=0.0, Release=865.964323),     # A -3.94 -> -4 dB, D 100 dB, S 0, R 59.84 -> 58.75 dB
            phase=-0.034875,
            penv=dict(Attack=0.1, Decay=100000.0, Sustain=1.0, Release=3651.741273),        # pitch envelope: A -20 dB, D 100 dB, S 1, R 71.65 -> 71.25 dB
            bend=3.0),                                                                   # after note-off the pitch falls towards -3 semitones
}
SINUS_VOICES = 2                  # a note's release rings on under the next one, as Reaktor's voices do (the timeline gives the
                                  # notes the voice free the longest: they alternate)
# sinus B: REAPER plays a 1.4-sample note where each item wraps its loop, 2.909 s after the item's note; Reaktor gives it one
# sample of attack: a quiet note 2.3 semitones under it, in the main note's tail (29 dB under the notes, 2 dB of the tail's level
# over the next 2 s). They are kept as ordinary notes of the lane, visible and deletable: 2 semitones down, velocity 4.6, 1/32 beat.
# (Measured against an exact render: within 0.03 dB over those 2 s; dropping them takes 2.1 dB off there.)
SINUS_KEEP_GHOSTS = True
SINUS_GHOSTS = [m + 2.90859375 for m in (60, 72, 78, 84, 90, 120, 126, 132, 138, 144, 156)]   # project seconds (the items that start on a whole sample)
SINUS_GHOST_PITCH = -2            # semitones from the item's note (Reaktor: -2.32 at its start, falling to -3)
SINUS_GHOST_VELOCITY = 0.035939   # 0..1 = 1000 / (0.630957 ms x 44100): one sample of the attack
SINUS_GHOST_BEATS = 1.0 / 32      # 23 ms: longer than an app frame, so Render Audio sees it too

# The three tracks' latency offset (timeline track menu, shown on the track): Note On starts a note 0..63 samples after the
# block boundary its gate lands on; -0.726 ms (half a block at 44.1 kHz) centres that on the written note. Measured against
# Reaktor's exact timing: per note -33 instead of -26 dB (NOISE), -25 instead of -17 dB (sinus A / B). Read in the source:
# the live scheduler applies it, Render Audio (frame-stepped) does not. 0.0 to leave it out.
ONE_LANE_LATENCY_MS = -0.726

NOISE_RES = 0.73                    # Res fader 0.748031 x 0.98 = 0.7331, snapped by the fader's 0.01 step: the filters get 0.7300 (measured)
NOISE_ATT = 10 ** (7.0 / 20)        # A fader 0.0875 x 80 = 7  -> 2.2387 ms, linear
NOISE_REL = 10 ** (0.0 / 20)        # R fader 0             -> 1 ms time constant, exponential


def one_lane_front(mc, xy, nch, pitch0, row2):
    """Gate In -> Note On, and Pitch In. Returns (gate_in, note_on, pitch_in) node keys.
    xy(i): position of column i of the first row; row2(i): of the second row."""
    n = str(nch)
    gin = mc.add('SC SampleAndHold*', 1, {"N_Chan": n, "Input": [0.0] * nch, "Gate": [1] * nch, "Edge": "0", "expanded": True}, xy(0))
    non = mc.add('SC LogicOps*', 1, {"N_Chan": n, "Operation": 5, "Threshold": [0.99] * nch, "expanded": True}, xy(1))   # OR: In1 > 0.99
    pit = mc.add('SC SampleAndHold*', 2, {"N_Chan": n, "Input": [float(pitch0)] * nch, "Gate": [1] * nch, "Edge": "0", "expanded": True}, row2(0))
    mc.cable(gin, 'Output', non, 'In1')            # In2 stays unconnected (silence)
    return gin, non, pit


def one_lane(ttl, canvas, name, notes, gate_node, pitch_node, vel_node, voices):
    """One ordinary Piano Roll lane: notes = [(start s, end s, pitch, velocity 0..1)] in project seconds.
    Pitch -> pitch_node/Input, Gate -> gate_node/Input, Velocity -> vel_node/Peak; `voices` voices allocated by the timeline."""
    bp = binding('%s::%s/Input' % (canvas, pitch_node), VF, '%d' % int(notes[0][2]))
    bg = binding('%s::%s/Input' % (canvas, gate_node), VF, '0')
    bv = binding('%s::%s/Peak' % (canvas, vel_node), VF, '%.6f' % notes[0][3])
    bp['clampToRange'] = False         # Sample and Hold's Input is -1..1 on its slider; the timeline widens a pitch target to the roll's
                                       # keys anyway (read in the source), this keeps a pitch from ever being clamped to 1
    ttl['bindings'] += [bp, bg, bv]
    ttl['noteGroups'].append({"id": uid('notes'), "name": name, "pitch": bp['id'], "gate": bg['id'], "velocity": bv['id'], "duration": "",
                              "durationDecided": False, "filter": "", "filterDecided": False, "stutter": "", "stutterDecided": False,
                              "expanded": False, "rowHeight": 48.0, "voices": voices})
    pn = [{"durationBeats": (b - a) / SPB, "expression": {}, "mutation": 0.0, "mutationGroup": 0, "pitch": int(p), "probability": 1.0,
           "slide": False, "startBeat": beat(a), "velocity": float(v)} for a, b, p, v in notes]
    lo = min(n['pitch'] for n in pn); hi = max(n['pitch'] for n in pn)
    return lane('PianoRoll', name, bindingIds=[bp['id'], bg['id'], bv['id']], pianoPitchBindingId=bp['id'], pianoGateBindingId=bg['id'],
                pianoVelocityBindingId=bv['id'], pianoNotes=pn, pianoLowPitch=max(0, lo - 6), pianoHighPitch=min(127, hi + 6), pianoSnapToGrid=False)


def song_notes(tr):
    """the track's notes inside the passage, velocity as 0..1 (velocity / 127 exactly)"""
    return sorted((max(a, T0), min(b, T1), int(p), v / 127.0) for a, b, p, v in tr['notes'] if b > T0 and a < T1 and b - a > 1e-3)


# ---------- harmonic_sinus_4_BEND.ens (sinus A / B) as regular SynthDefs ----------
# A sine restarted at phase 0 on every note -> Reaktor's ADSR -> parabolic saturator, L = R; track 5 adds the ensemble's pitch
# envelope (the pitch falls 3 st after note-off). One note lane, two voices.
def sinus_graph(idx, tr, mc, canvas, X):
    S = SINUS[idx]; NV = "2"; two = lambda v: [float(v), float(v)]
    Y = lambda i: (X(i)[0], X(i)[1] + 430.0)
    notes = song_notes(tr)
    if idx == 5 and SINUS_KEEP_GHOSTS:
        main = {round(a, 3): p for a, b, p, v in notes}
        notes += [(g, g + SINUS_GHOST_BEATS * SPB, main[round(g - 2.90859375, 3)] + SINUS_GHOST_PITCH, SINUS_GHOST_VELOCITY)
                  for g in SINUS_GHOSTS if T0 <= g < T1 and round(g - 2.90859375, 3) in main]
        notes.sort()
    gin, non, pit = one_lane_front(mc, X, 2, notes[0][2], Y)
    env = mc.add('SC EventADSR*', 1, {"N_Chan": NV, "Trigger": [0, 0], "Gate": [0, 0], "Attack": two(S['amp']['Attack']),
                                      "Decay": two(S['amp']['Decay']), "Sustain": two(S['amp']['Sustain']),
                                      "Release": two(S['amp']['Release']), "Peak": two(notes[0][3]), "expanded": True}, X(2))
    osc = mc.add('SC SinReset*', 1, {"N_Chan": NV, "Pitch": two(notes[0][2]), "Phase": two(S['phase']), "Fm_in": [0.0, 0.0],
                                     "Reset": [0, 0], "Levels": [0.0, 0.0], "expanded": True}, X(3))
    sat = mc.add('SC ParabolicSaturator*', 1, {"N_Chan": NV, "expanded": True}, X(4))
    mono = mc.add('SC ChannelMapper*', 1, {"N_Chan": NV, "Mapping": [1, 1], "Gaincomp": [0, 0], "expanded": True}, X(5))   # voice 1 + voice 2 on channel 1
    dup = mc.add('SC ChannelDuplicator*', 1, {"N_Chan": NV, "Idx": [0, 0], "expanded": True}, X(6))                        # the sum on L and R
    mc.add('Router ScBus', 1, router_out(), X(7))
    mc.cable(non, 'Out', env, 'Trigger'); mc.cable(gin, 'Output', env, 'Gate')     # starts on Note On, releases where the note ends
    mc.cable(non, 'Out', osc, 'Reset')                                              # phase 0 on the envelope's first sample
    mc.cable(env, 'Out', osc, 'Levels')
    mc.cable(osc, 'Out', sat, 'In'); mc.cable(sat, 'Out', mono, 'In'); mc.cable(mono, 'Out', dup, 'In')
    mc.cable(dup, 'Out', 'Router_ScBus_1', 'Value')
    notes_txt = 'Pitch In = the lane\'s pitch as audio (held through the release until the voice\'s next note).'
    if 'bend' in S:
        penv = mc.add('SC EventADSR*', 2, {"N_Chan": NV, "Trigger": [0, 0], "Gate": [0, 0], "Attack": two(S['penv']['Attack']),
                                           "Decay": two(S['penv']['Decay']), "Sustain": two(S['penv']['Sustain']),
                                           "Release": two(S['penv']['Release']), "Peak": [1.0, 1.0], "expanded": True}, Y(1))
        fall = mc.add('SC Mapper*', 1, {"N_Chan": NV, "Mininput": two(0), "Maxinput": two(1), "Minoutput": two(-S['bend']),
                                        "Maxoutput": two(0), "Iquantize": [0, 0], "expanded": True}, Y(2))               # envelope 0..1 -> -3..0 semitones
        add = mc.add('SC Arithmetic*', 1, {"N_Chan": NV, "Operation": 0, "expanded": True}, Y(3))                           # Addition
        mc.cable(non, 'Out', penv, 'Trigger'); mc.cable(gin, 'Output', penv, 'Gate')
        mc.cable(penv, 'Out', fall, 'In'); mc.cable(pit, 'Output', add, 'In1'); mc.cable(fall, 'Out', add, 'In2')
        mc.cable(add, 'Out', osc, 'Pitch')        # audio cable: pitch = note + 3 (pitch envelope - 1)
        notes_txt = ('Pitch = Pitch In (the lane\'s pitch as audio) plus the pitch envelope: 0 while the note is held, falling towards '
                     '-3 semitones after it ends.')
    else:
        mc.cable(pit, 'Output', osc, 'Pitch')
    mc.comments = [(('One note lane plays this track (pitch, gate, velocity). Gate In = the lane\'s gate as audio. Note On = 1 from the last '
                     'sample of the control block where the gate rose: starts the envelope and restarts the sine at phase 0, when pitch '
                     'and velocity have surely arrived. The envelope releases where the note ends (Gate In). Velocity = envelope Peak. '
                     + notes_txt), X(0)[0], X(0)[1] + 860.0, 1800.0, 150.0)]
    ttl = track(STRIPNAMES[idx], idx, channelSource=osc, channelCanvas=canvas)
    if ONE_LANE_LATENCY_MS: ttl['latencyOffsetMs'] = ONE_LANE_LATENCY_MS
    return ttl, [one_lane(ttl, canvas, tr['name'], notes, gin, pit, env, SINUS_VOICES)]


# ---------- wnoise_cascade.ens (NOISE) as regular SynthDefs ----------
# One mono voice: binary noise x ADSR -> Core 2 pole SVF high pass -> the same as low pass, L = R. The note's pitch sets the two
# cutoffs and the level by the ensemble's own law (below), its velocity the envelope's peak. The noise is Reaktor's register at
# the song position (RegisterNoise): with REAPER's exact note timing the chain is the extras' exact model (-128.6 dB).
#   pitch <= 64: HP 0,                    LP pitch x 127/64, level 0.5 x velocity
#   pitch  > 64: HP (pitch - 64) x 127/64, LP 120,           level 0.25 x velocity
def noise_track(mc, X, canvas, tr, idx=3):
    one = {"N_Chan": "1", "expanded": True}
    Y = lambda i: (X(i)[0], X(i)[1] + 430.0)
    notes = song_notes(tr)
    gin, non, pit = one_lane_front(mc, X, 1, notes[0][2], Y)
    lev = mc.add('SC Mapper*', 1, dict(one, Mininput=[64.0], Maxinput=[64.001], Minoutput=[0.5], Maxoutput=[0.25], Iquantize=[0]), Y(1))    # 0.5, halved above note 64
    mhp = mc.add('SC Mapper*', 2, dict(one, Mininput=[64.0], Maxinput=[128.0], Minoutput=[0.0], Maxoutput=[127.0], Iquantize=[0]), Y(2))   # HP: 0 up to 64, then (p-64) x 127/64
    mlp = mc.add('SC Mapper*', 3, dict(one, Mininput=[0.0], Maxinput=[64.0], Minoutput=[0.0], Maxoutput=[127.0], Iquantize=[0]), Y(3))     # LP: p x 127/64 (127 from 64 up)
    top = mc.add('SC Mapper*', 4, dict(one, Mininput=[64.0], Maxinput=[64.001], Minoutput=[127.0], Maxoutput=[120.0], Iquantize=[0]), Y(4)) # ... at most 120 above note 64
    lpc = mc.add('SC Arithmetic*', 1, dict(one, Operation=6), Y(5))                                                                         # Min
    env = mc.add('SC EventADSR*', 1, dict(one, Trigger=[0], Gate=[0], Attack=[NOISE_ATT], Decay=[100.0], Sustain=[1.0], Release=[NOISE_REL],
                                          Peak=[notes[0][3]]), X(2))
    amp = mc.add('SC Arithmetic*', 2, dict(one, Operation=2), X(3))                                                                         # Multiply
    # Reaktor's noise register at the song position (tools/sandglassdust/extras): REAPER's bursts, the same on every playback.
    # Sync To Transport is the inspector switch that makes it follow the timeline (play, seek, loop). +-1, Levels from the cable.
    noi = mc.add('SC RegisterNoise*', 1, dict(one, Levels=[0.0], Position=0.0, Sync_To_Transport="1"), X(4))
    hp = mc.add('SC CompensatedSVF*', 1, dict(one, Cutp=[0.0], Res=[NOISE_RES], Type=[0]), X(5))        # Type 0 = HP; Cutp from the cable
    lp = mc.add('SC CompensatedSVF*', 2, dict(one, Cutp=[61.5156], Res=[NOISE_RES], Type=[2]), X(6))    # Type 2 = LP; Cutp from the cable
    dup = mc.add('SC ChannelDuplicator*', 1, {"N_Chan": "2", "Idx": [0, 0], "expanded": True}, X(7))    # the ensemble is mono: L = R exactly
    mc.add('Router ScBus', 1, router_out(), X(8))
    for m in (lev, mhp, mlp, top): mc.cable(pit, 'Output', m, 'In')
    mc.cable(mlp, 'Out', lpc, 'In1'); mc.cable(top, 'Out', lpc, 'In2')
    mc.cable(non, 'Out', env, 'Trigger'); mc.cable(gin, 'Output', env, 'Gate')
    mc.cable(env, 'Out', amp, 'In1'); mc.cable(lev, 'Out', amp, 'In2'); mc.cable(amp, 'Out', noi, 'Levels')
    mc.cable(mhp, 'Out', hp, 'Cutp'); mc.cable(lpc, 'Out', lp, 'Cutp')
    mc.cable(noi, 'Out', hp, 'In'); mc.cable(hp, 'Out', lp, 'In'); mc.cable(lp, 'Out', dup, 'In'); mc.cable(dup, 'Out', 'Router_ScBus_1', 'Value')
    mc.comments = [('One note lane plays this track (pitch, gate, velocity). Gate In = the lane\'s gate as audio; Note On = 1 from the last '
                    'sample of the control block where the gate rose: the envelope starts there, when pitch and velocity have surely '
                    'arrived, and releases where the note ends. Velocity = envelope Peak. Pitch In (the lane\'s pitch as audio) sets, by the '
                    'ensemble\'s law: level 0.5 (0.25 above note 64), HP cutoff 0 up to note 64 then (pitch-64) x 127/64, '
                    'LP cutoff pitch x 127/64 but at most 120 above note 64.', X(0)[0], X(0)[1] + 860.0, 1800.0, 150.0)]
    ttl = track(STRIPNAMES[idx], idx, channelSource=env, channelCanvas=canvas)
    if ONE_LANE_LATENCY_MS: ttl['latencyOffsetMs'] = ONE_LANE_LATENCY_MS
    lanes = [one_lane(ttl, canvas, tr['name'], notes, gin, pit, env, 1)]
    strip(idx, tr['vol'] * SQ2)        # as the VST version: the graph's output is the plugin's output level, 1:1
    return ttl, lanes

# ---------- Prism (track 11) as regular SynthDefs: tools/sandglassdust/prism/REPORT.md ----------
# A noise burst per strike into a modal bank (18 resonators per pitch, measured on Prism), Prism's reverb (MetaVerb, same cell)
# and its output soft clip. Prism is random by construction: compared on the mean and spread of many renders, within the
# comparison's own noise (partial frequencies 0.00 cents, decays 0.36 %, run levels within 0.2 dB).
PRISM = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'prism', 'prism_voices.json')
                       if os.path.isdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'prism'))
                       else os.path.join(os.path.dirname(os.path.abspath(__file__)), 'prism_voices.json')))


def prism_plan(notes, P=PRISM, blk=64.0 / 44100):
    """notes: [(start s, end s, pitch)] -> [(start, end, voice index, end of 'alive')].
    One voice of the graph per pitch (the track has 14 pitches), plus pitch 73 a second time (role 's').
    Prism itself has 6 voices and takes the oldest: a note is cut when the 6th note after it starts, and the note that takes a
    voice still ringing comes out louder (the voice's resonators are not cleared). So: 'alive' ends where that later note starts
    (else after alive_max_s), and the taking note plays on the 's' voice of its pitch when there is one; the voices of pitches
    74, 75, 76 are only ever played as taking notes on this track and carry the boost themselves."""
    names = [(v['pitch'], v['role']) for v in P['voices']]
    notes = sorted(notes); out = []
    for i, (a, b, p) in enumerate(notes):
        takes = i >= P['prism_voices'] and a - notes[i - P['prism_voices']][0] < P['ringing_s']
        v = names.index((p, 's')) if takes and (p, 's') in names else names.index((p, ''))
        end = a + P['alive_max_s']
        if i + P['prism_voices'] < len(notes) and notes[i + P['prism_voices']][0] < end: end = notes[i + P['prism_voices']][0]
        out.append([a, b, v, end])
    for k, n in enumerate(out):                      # a voice played again while still 'alive': close it two blocks before
        nxt = [m[0] for m in out[k + 1:] if m[2] == n[2]]
        if nxt and nxt[0] - 2 * blk < n[3]: n[3] = nxt[0] - 2 * blk
        if nxt and nxt[0] - 2 * blk < n[1]: n[1] = nxt[0] - 2 * blk
    return out


def prism_graph(mc, canvas, tr, x0, y0, nums, idx=11, P=PRISM):
    """Adds the graph to the track's macro canvas `mc`. nums: first free instance number per node type (as quadfx_graph).
    Returns (last node key, columns used, timeline track, lanes). The caller cables `last`'s Out onwards and sets the strip."""
    DX, DY = 460.0, 430.0; pos = lambda c, r: (x0 + DX * c, y0 + DY * r)
    def add(typ, params, xy):
        n = nums.setdefault(typ, 1); nums[typ] = n + 1; return mc.add(typ, n, dict(params, expanded=True), xy)
    V = len(P['voices']); NP = P['partials']; vec = lambda x: [float(x)] * V; NV = str(V)
    e = P['exciter']; al = P['alive_env']
    # --- exciter: an envelope per voice (a burst: 25 ms time constant, cut by its gate after 28..38 ms) x (white noise + a constant)
    env = add('SC EventADSR*', {"N_Chan": NV, "Trigger": [0] * V, "Gate": [0] * V, "Attack": vec(e['attack']), "Decay": vec(e['decay']),
                                "Sustain": vec(e['sustain']), "Release": vec(e['release']), "Peak": vec(e['peak'])}, pos(0, 0))
    noi = add('SC Noise*', {"N_Chan": NV, "Type": 0, "Density": vec(0.5), "Levels": vec(0)}, pos(1, 0))          # Type 0 = White; Levels comes from the cable
    imp = add('SC LinearGain*', {"N_Chan": NV, "Gain": vec(P['impulse_gain'])}, pos(1, 1))                         # the envelope itself: the "impulse" part
    mrg = add('SC AudioMerge*', {"N_Chan": NV, "On": "1", "nInputs": "2"}, pos(2, 0))
    hp = add('SC HPF*', {"N_Chan": NV, "Freq": [float(x) for x in P['exciter_hp_hz']], "Drywet": vec(1)}, pos(3, 0))  # 0.8 x the voice's fundamental
    lp = add('SC LPF*', {"N_Chan": NV, "Freq": [float(x) for x in P['exciter_lp_hz']], "Drywet": vec(1)}, pos(4, 0))  # 6 x the voice's fundamental
    # --- the modal bank: 18 resonators per voice, [voice 1's 18, voice 2's 18, ...]
    flat = lambda k: [float(x) for v in P['voices'] for x in v[k]]
    res = add('SC CustomResonatorFreqs*', {"N_Chan": NV, "Partials": str(NP), "Freqarray": flat('freq'), "Decayarray": flat('t60'),
                                           "Amparray": flat('amp'), "Levels": vec(1), "Mix": vec(1), "Send": vec(1)}, pos(5, 0))
    # --- a voice Prism takes away is cut: a gain per voice, held open by the 'alive' envelope
    alv = add('SC EventADSR*', {"N_Chan": NV, "Trigger": [0] * V, "Gate": [0] * V, "Attack": vec(al['attack']), "Decay": vec(al['decay']),
                                "Sustain": vec(al['sustain']), "Release": vec(al['release']), "Peak": vec(al['peak'])}, pos(5, 1))
    vca = add('SC LinearGain*', {"N_Chan": NV, "Gain": vec(0)}, pos(6, 0))                                           # Gain comes from the cable
    mono = add('SC ChannelMapper*', {"N_Chan": NV, "Mapping": [1] * V, "Gaincomp": [0] * V}, pos(7, 0))             # every voice on channel 1
    dup = add('SC ChannelDuplicator*', {"N_Chan": "2", "Idx": [0, 0]}, pos(8, 0))                                    # Prism's voices are mono: L = R into the reverb
    r = P['reverb']
    rev = add('SC MetaVerb*', {"N_Chan": "2", "On": "1", "Size": r['size'], "Locut": r['locut'], "Hicut": r['hicut'], "Mix": r['mix'],
                                "Lforate": 1.046}, pos(9, 0))      # Prism's reverb LFO runs 1.046 x MetaVerb's (measured; extras/README.md)
    # --- Prism's output soft clip: y = x - 4/27 x^3 on x limited to +-1.5
    c = P['soft_clip']
    clp = add('SC ClipMinMax*', {"N_Chan": "2", "Min": [-c['limit']] * 2, "Max": [c['limit']] * 2}, pos(10, 0))
    cub = add('SC UnaryOps*', {"N_Chan": "2", "Operation": 4}, pos(10, 1))                                           # Cube
    c3 = add('SC LinearGain*', {"N_Chan": "2", "Gain": [c['cubic']] * 2}, pos(11, 1))
    sub = add('SC Arithmetic*', {"N_Chan": "2", "Operation": 1}, pos(11, 0))                                         # Subtract: In1 - In2
    for a, ap, b, bp in ((env, 'Out', noi, 'Levels'), (env, 'Out', imp, 'In'), (noi, 'Out', mrg, 'In1'), (imp, 'Out', mrg, 'In2'),
                         (mrg, 'Out', hp, 'In'), (hp, 'Out', lp, 'In'), (lp, 'Out', res, 'In'), (res, 'Out', vca, 'In'), (alv, 'Out', vca, 'Gain'),
                         (vca, 'Out', mono, 'In'), (mono, 'Out', dup, 'In'), (dup, 'Out', rev, 'In'), (rev, 'Out', clp, 'In'),
                         (clp, 'Out', sub, 'In1'), (clp, 'Out', cub, 'In'), (cub, 'Out', c3, 'In'), (c3, 'Out', sub, 'In2')):
        mc.cable(a, ap, b, bp)

    # --- the timeline: two gate lanes of V rows (row = voice). Gate and Trigger of an envelope are bound to the same lane, so both
    # change in the same control block (the kernel needs the trigger's edge while the gate is up).
    ttl = track(STRIPNAMES[idx], idx, channelSource=env, channelCanvas=canvas)
    bn = [binding('%s::%s/%s' % (canvas, env, par), VI, '0') for par in ('Gate', 'Trigger')]
    ba = [binding('%s::%s/%s' % (canvas, alv, par), VI, '0') for par in ('Gate', 'Trigger')]
    ttl['bindings'] += bn + ba
    BLK = 64.0 / SR
    notes = [(max(a, T0), min(b, T1), p) for a, b, p, v in tr['notes'] if b - a > 1e-3 and b > T0 and a < T1]
    assert all(abs((b - a) - P['note_length_s']) < 2e-3 for a, b, p in notes), "the fit is for 93.75 ms notes (every note of the track)"
    assert all(v == 127 for a, b, p, v in tr['notes'] if b > T0 and a < T1), "the fit is for velocity 127 (every note of the track)"
    rows_n = [[] for _ in range(V)]; rows_a = [[] for _ in range(V)]
    for a, b, v, end in prism_plan(notes, P, BLK):
        # The exciter's gate is the voice's burst length (28..38 ms, Prism's exciter envelope), not the note's length. It ends one
        # control block early: a control-rate gate's release starts a block after it falls (noise/REPORT.md)
        rows_n[v].append({"startBeat": beat(a), "durationBeats": max(P['voices'][v]['exciter_gate_s'] - BLK, BLK) / SPB, "velocity": 1.0})
        rows_a[v].append({"startBeat": beat(a), "durationBeats": (min(end, T1) - a) / SPB, "velocity": 1.0})
    lanes = [lane('MultiGate', 'notes', bindingIds=[x['id'] for x in bn], multiGateRows=rows_n, multiRowCount=V),
             lane('MultiGate', 'alive', bindingIds=[x['id'] for x in ba], multiGateRows=rows_a, multiRowCount=V)]
    return sub, 12, ttl, lanes


# Prism on ONE note lane: a local copy of the PRISM library macro's design (macros/prism_design.py)
sys.path.insert(0,os.path.join(HERE,'macros')); import prism_design as PD
def prism_track_onelane(mc, canvas, tr, x0, y0, nums, idx=11):
    """Prism as 6 voices driven by one ordinary note lane (Pitch, Gate, Velocity of each voice; the note track allocates the
    voices as Prism does: a free voice, else the oldest, which goes on ringing at the new pitch). Nodes as in the PRISM library
    macro (prism_design.build), without its Pitch / Gate / Velocity routers: the lane is bound to the Formula's pitch / gate / vel.
    Returns (last node key, columns used, timeline track, lanes) as prism_graph does; the caller cables `last`'s Out onwards."""
    K = PD.build(mc, x0, y0, routers=False, nums=nums)
    fm = K['formula']
    ttl = track(STRIPNAMES[idx], idx, channelSource=fm, channelCanvas=canvas)
    bp = binding('%s::%s/pitch' % (canvas, fm), VF, '60')
    bg = binding('%s::%s/gate' % (canvas, fm), VF, '0')
    bv = binding('%s::%s/vel' % (canvas, fm), VF, '1')
    ttl['bindings'] += [bp, bg, bv]
    ttl['noteGroups'].append({"id": uid('notes'), "name": tr['name'], "pitch": bp['id'], "gate": bg['id'], "velocity": bv['id'],
                              "duration": "", "durationDecided": False, "filter": "", "filterDecided": False, "stutter": "",
                              "stutterDecided": False, "expanded": False, "rowHeight": 48.0, "voices": PD.V})
    lanes = [note_lane(tr, bp['id'], bg['id'], bv['id'])]       # the notes as played: pitch, length, velocity
    return K['out'], 14, ttl, lanes

# ---------- OhmBoyz (track 11) as regular SynthDefs: tools/sandglassdust/ohmboyz/REPORT.md ----------
# One mono echo of 0.75 beat, feedback 0.5, a resonant low pass in the loop swept by a 32-beat triangle, a pan LFO and the
# plugin's limiter inside the loop. Against the plugin on Prism's output: -33.4 dB (echo alone), -39.6 dB (whole output).
OHM_BPM = 80.0
OHM_BEAT0 = 80.0          # REAPER's beat at the timeline's beat 0 (T0 = 60 s at 80 BPM): the plugin's LFOs follow the host position
OHM = dict(
    delay_ms=562.5,       # Delay 1 Tempo 0.75 beat at 80 BPM (measured 24806.25 samples at 44.1 kHz, first echo and every repeat)
    feedback=0.499,       # Delay 1 Fdbk 0.5 (measured -6.02 dB per repeat in the pass band; 0.499 after the fit of the whole loop)
    wet=0.446,            # Delay 1 Volume: echo of L + R, shared between the outputs by the pan
    pan=0.5041,           # Mod 2 (sine, 12 beats) on D1 Stereo Pan: gains (1 -/+ pan sin) / 2, measured
    pan_beats=12.0,
    lfo_beats=32.02856688318077,       # Mod 1 Period (triangle) on D1 Filt Freq
    cut_lo=69.98575, cut_span=43.597,  # the filter's cutoff as MIDI pitch: lo + span * triangle (467 Hz .. 5.80 kHz), fitted
    q=2.18325,            # 2-pole low pass, Q (resonance peak +6.8 dB), fitted (2.22 from single echoes)
    lfo_phase=-0.0001416, # cycles; the fit's small timing offset of the cutoff LFO (-3.4 ms)
    limit=1.067,          # the plugin's limiter on the delay's output, inside the loop: a sine's peak held at +0.56 dB
)


def _svf_targets(u, lo, span, q, sr):
    """CompensatedSVF settings (Cutp, Res) that give exactly the biquad of a bilinear 2-pole low pass at pitch lo + span (1 - u), Q constant."""
    fc = 440 * 2 ** ((lo + span * (1 - u) - 69) / 12); w0 = 2 * np.pi * fc / sr; al = np.sin(w0) / (2 * q)
    w = 2 * np.sin(w0 / 2) / np.sqrt(1 + al); wd = 2 * al / (1 + al) / w
    d = 2 * wd * (2 - w) / (4 - w * w - 2 * w * wd)
    return 69 + 12 * np.log2(w * sr / (2 * np.pi) / 440), 1 - d / 2


def ohmboyz_params(loop=True, limiter=True, sr=44100.0, block=64, o=OHM):
    """loop=True: the feedback loop is made of nodes (Delay -> CompensatedSVF -> CompressorPro -> FeedbackNode), with the plugin's
    limiter inside it, as in the plugin. The loop is the Delay's time plus ONE SERVER BLOCK: `block` and `sr` must be the server's
    (Block Size 64 and 44.1 kHz by default); a wrong value moves every repeat by the difference.
    loop=False: FilteredFeedbackDelay keeps the loop inside one UGen (no dependency on the block size); the limiter can then only sit
    after it. Sound for sound the same while the echo stays under 0 dBFS; 5 dB worse on this track's loudest phrases (REPORT.md)."""
    u = np.linspace(0, 1, 2001); c, r = _svf_targets(u, o['cut_lo'], o['cut_span'], o['q'], sr); s = (1 - u) ** 2
    kc = np.linalg.lstsq(np.stack([np.ones_like(u), u, s], 1), c, rcond=None)[0]     # Cutp = a + b u + c (1 - u)^2   (max error 0.10 semitone)
    kr = np.linalg.lstsq(np.stack([np.ones_like(u), s], 1), r, rcond=None)[0]        # Res  = e + f (1 - u)^2         (max error 0.002)
    smp = 1000.0 / sr; k = o['limit'] if limiter else 1.0; g2 = o['wet'] / 2 * k
    extra = block * smp if loop else smp              # what the loop adds to the delay time: a block (FeedbackNode) or a sample (the UGen)
    p = dict(loop=loop, limiter=limiter, feedback=float(o['feedback']), pregain=1.0 / k, predelay=extra, time=o['delay_ms'] - extra)
    p['phasor'] = {"Beats": o['lfo_beats'], "Bpm": OHM_BPM, "Min": -1.0, "Max": 1.0, "Reset": 0, "Fixednum": 0, "Loop": 1,
                   "Phoff": float(2 * ((OHM_BEAT0 / o['lfo_beats'] + o['lfo_phase']) % 1.0)),           # ramp = 2 frac(REAPER beat / period) - 1
                   "Sync_To_Transport": "1", "Time_Source": "auto"}
    p['cut'] = {"Mininput": 0.0, "Maxinput": 1.0, "Minoutput": float(kc[0]), "Maxoutput": float(kc[0] + kc[1]), "Iquantize": 0}
    p['cutcorr'] = {"Mininput": 0.0, "Maxinput": 1.0, "Minoutput": 0.0, "Maxoutput": float(kc[2]), "Iquantize": 0}
    p['res'] = {"Mininput": 0.0, "Maxinput": 1.0, "Minoutput": float(kr[0]), "Maxoutput": float(kr[0] + kr[1]), "Iquantize": 0}
    p['res0'] = float(kr[0])
    b2 = o['pan_beats']
    p['pan'] = {"Hz": OHM_BPM / 60.0 / b2, "Roundness": 0.5, "Pow": 0.0, "Bipow": 0.0, "Skew": 0.0, "Pw": 0.5, "Quant": 0, "Invert": 0.0, "Reset": 0,
                "Externalph": 0, "Extphinput": 0.0,
                "Offset": [float((OHM_BEAT0 / b2 - 0.25) % 1.0), float((OHM_BEAT0 / b2 + 0.25) % 1.0)],   # L = (1 - sin) / 2, R = (1 + sin) / 2 of the REAPER beat
                "Min": float(g2 * (1 - o['pan'])), "Max": float(g2 * (1 + o['pan'])),                     # wet gain x pan law (x the limiter's scale)
                "Sync_To_Transport": "1", "Time_Source": "auto"}
    # the limiter: RMS of 10 ms (one pole), threshold 0 dB on a signal divided by 1.067, ratio 100 = limiting, fastest ballistics
    p['comp'] = {"Threshold": 0.0, "Ratio": 100.0, "Knee": 0.0, "Attack": 0.1, "Release": 5.0, "Range": 40.0, "Makeup": 0.0, "Automakeup": 0, "Link": 1.0,
                 "Rms": 1.0, "Schpf": 20.0, "Keysource": 0, "Rmswindow": 0.0, "Sclpf": 20000.0, "Lookahead": 0, "Mix": 1.0}
    return p


def ohmboyz_graph(mc, src, p, x0, y0, nums):
    """OhmBoyz after the node `src` (its stereo Out). nums: first free instance number per node type. Returns (last node's key, columns used).
    Audio (row 0), all nodes 2 channels, the echo runs on channel 1:
        src -> ChannelMapper (L + R) -> LinearGain 1/1.067 -> Delay (one block) -> AudioMerge <- FeedbackNode (x Feedback) <-+
                                                                                  |                                          |
                                                                                  +-> Delay -> CompensatedSVF -> CompressorPro (limiter) -+-> ChannelDuplicator -> LinearGain (pan LFO) -+
        src ------------------------------------------------------------------------------------------------------------------------------------------- dry, unity -> AudioMerge -> out
    Modulation (row 2): Phasor (32.03 beats, synced) -> |x| -> Mapper = Cutp ; 1 - |x| -> squared -> Mapper = Res, Mapper = Cutp correction (added)."""
    DX, DY = 460.0, 430.0
    P = lambda c, r: (x0 + DX * c, y0 + DY * r)
    two = lambda v: [float(v), float(v)]

    def add(typ, params, xy):
        n = nums.setdefault(typ, 1); k = mc.add(typ, n, dict(params, N_Chan="2", expanded=True), xy); nums[typ] = n + 1; return k

    # ---- modulation: the cutoff's triangle, shaped into the CompensatedSVF's Cutp and Res
    ramp = add('SC Phasor*', p['phasor'], P(0, 2))                                   # 2 frac(beat / 32.03) - 1
    u = add('SC UnaryOps*', {"Operation": 0}, P(1, 2))                               # Abs: u = 1 at the lowest cutoff, 0 at the highest
    cut = add('SC Mapper*', p['cut'], P(2, 2))                                       # a + b u
    v = add('SC UnaryOps*', {"Operation": 2}, P(3, 2))                               # Invert: 1 - u
    s = add('SC UnaryOps*', {"Operation": 3}, P(4, 2))                               # Square: (1 - u)^2
    res = add('SC Mapper*', p['res'], P(5, 2))                                       # e + f (1 - u)^2
    corr = add('SC Mapper*', p['cutcorr'], P(6, 2))                                  # c (1 - u)^2
    cutsum = add('SC Arithmetic*', {"Operation": 0}, P(7, 2))                        # Addition
    mc.cable(ramp, 'Out', u, 'In'); mc.cable(u, 'Out', cut, 'In'); mc.cable(u, 'Out', v, 'In'); mc.cable(v, 'Out', s, 'In')
    mc.cable(s, 'Out', res, 'In'); mc.cable(s, 'Out', corr, 'In'); mc.cable(cut, 'Out', cutsum, 'In1'); mc.cable(corr, 'Out', cutsum, 'In2')

    # ---- audio
    mono = add('SC ChannelMapper*', {"Mapping": [1, 1], "Gaincomp": [0, 0]}, P(0, 0))           # L + R on channel 1 (no gain compensation)
    last = mono; col = 1
    mc.cable(src, 'Out', mono, 'In')
    if p['limiter']:
        pre = add('SC LinearGain*', {"Gain": two(p['pregain'])}, P(col, 0)); mc.cable(last, 'Out', pre, 'In'); last = pre; col += 1
    one = add('SC Delay*', {"Delayms": two(p['predelay']), "Mix": two(1.0)}, P(col, 0)); mc.cable(last, 'Out', one, 'In'); last = one; col += 1
    filt = []
    if p['loop']:
        merge = add('SC AudioMerge*', {"On": "1", "nInputs": "2"}, P(col, 0))
        fbn = add('SC FeedbackNode*', {"Gain": two(p['feedback']), "On": "1"}, P(col, 1))        # reads the loop's end one server block later
        dly = add('SC Delay*', {"Delayms": two(p['time']), "Mix": two(1.0)}, P(col + 1, 0))
        svf = add('SC CompensatedSVF*', {"Cutp": two(100.0), "Res": two(p['res0']), "Type": 2}, P(col + 2, 0))
        mc.cable(last, 'Out', merge, 'In1'); mc.cable(fbn, 'Out', merge, 'In2'); mc.cable(merge, 'Out', dly, 'In'); mc.cable(dly, 'Out', svf, 'In')
        last = svf; col += 3; filt = [svf]
        if p['limiter']:
            comp = add('SC CompressorPro*', p['comp'], P(col, 0)); mc.cable(last, 'Out', comp, 'In'); last = comp; col += 1
        mc.cable(last, 'Out', fbn, 'In')                                                         # the loop closes after the limiter
    else:
        ffd = add('SC FilteredFeedbackDelay*', {"Time": two(p['time']), "Feedback": two(p['feedback']), "Cutp": two(100.0), "Res": two(p['res0']),
                                                "Type": 2, "Mix": two(1.0)}, P(col, 0))
        svf = add('SC CompensatedSVF*', {"Cutp": two(100.0), "Res": two(p['res0']), "Type": 2}, P(col + 1, 0))   # the UGen's output is taken before its filter
        mc.cable(last, 'Out', ffd, 'In'); mc.cable(ffd, 'Out', svf, 'In'); last = svf; col += 2; filt = [ffd, svf]
        if p['limiter']:
            comp = add('SC CompressorPro*', p['comp'], P(col, 0)); mc.cable(last, 'Out', comp, 'In'); last = comp; col += 1
    for f in filt:                                                                               # audio cables: the parameters follow sample by sample
        mc.cable(cutsum, 'Out', f, 'Cutp'); mc.cable(res, 'Out', f, 'Res')
    dup = add('SC ChannelDuplicator*', {"Idx": [0, 0]}, P(col, 0)); mc.cable(last, 'Out', dup, 'In')        # the echo on both channels
    wet = add('SC LinearGain*', {"Gain": two(0.0)}, P(col + 1, 0)); mc.cable(dup, 'Out', wet, 'In')
    pan = add('SC OceanodeLFO*', p['pan'], P(col + 1, 1)); mc.cable(pan, 'Out', wet, 'Gain')                # per channel: wet gain x pan
    out = add('SC AudioMerge*', {"On": "1", "nInputs": "2"}, P(col + 2, 0))
    mc.cable(src, 'Out', out, 'In1'); mc.cable(wet, 'Out', out, 'In2')                                      # dry at unity + echo
    return out, max(col + 3, 8)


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
    found=glob.glob(os.path.join(HERE,'dry','sgd_%02d_*.wav'%tr['idx']))
    dry=read(found[0])[0] if found else None      # None: the clips are copied from SAMPLES_FROM (an earlier preset of this generator)
    os.makedirs(os.path.join(OUT,'samples'),exist_ok=True); clips=[]
    items=sorted([a for a in tr['audio'] if a['pos']+a['len']>T0 and a['pos']<T1],key=lambda a:a['pos'])
    for k,it in enumerate(items):
        a=max(it['pos'],T0); b=min(it['pos']+it['len'],T1)
        # an item ends where the next one on the track starts
        if k+1<len(items): b=min(b,max(items[k+1]['pos'],a))
        i0=int(round((a-T0)*SR)); i1=int(round((b-T0)*SR))
        if k+1<len(items): i1=min(i1,int(round((max(items[k+1]['pos'],T0)-T0)*SR)))
        if i1<=i0: continue
        fn='t%02d_%02d_%s.wav'%(tr['idx'],k+1,os.path.splitext(os.path.basename(it['file']))[0].replace(' ','_')[:24])
        if dry is None:
            src=os.path.join(SAMPLES_FROM,fn)
            if not os.path.exists(src): raise SystemExit('no dry render for track %d and no %s: render the dry stems in REAPER (README)'%(tr['idx'],src))
            shutil.copyfile(src,os.path.join(OUT,'samples',fn))
        else:
            seg=dry[i0:i1]; x=np.stack([sum(seg[:,k] for k in c) if isinstance(c,tuple) else (seg[:,c] if c>=0 else np.zeros(len(seg))) for c in layout],1)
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
    elif NATIVE and idx==11:                      # Arpegi: Prism -> OhmBoyz as SynthDefs, in stereo (the user's choice: REAPER summed it to mono, left only)
        nums={}; last,ncol,ttl,lanes=prism_track_onelane(mc,canvas,tr,X(0)[0],X(0)[1],nums)   # one note lane, 6 voices (macros/README.md)
        x=X(0)[0]+460.0*ncol
        echo,ecol=ohmboyz_graph(mc,last,ohmboyz_params(),x,X(0)[1],nums)
        x+=460.0*ecol
        mc.add('Router ScBus',1,router_out(),(x,X(0)[1])); mc.cable(echo,'Out','Router_ScBus_1','Value')
        # the stereo comes from Prism's reverb and the echo's pan LFO. Same strip level: the centred part keeps its total power
        # (-3 dB on each side instead of 0 dB on one), the decorrelated reverb gains up to 3 dB overall
        strip(idx,tr['vol']*2.2268)
    elif NATIVE and idx==2:                       # KICK: KickBestia's Ensemble model = kick_bestia_espills.ens (tools/sandglassdust/kick/REPORT.md)
        import math
        OCT=12                                    # the node's Pitch runs 24..60 and the track has note 23: an octave up, Fine takes it back
        master=10**(-6.855577230453491/20)*96/127 # the ensemble's master fader x the notes' velocity (all 96; a linear gain in the ensemble)
        kn={"N_Chan":"1","Model":1,"Pitch":[25.0+OCT],"Gate":[0.0],"Fine":[0.2-OCT],"Hitune":[300.0],"Harmonics":[4.0],"Sweep":[27.54],"Hold":[149.71],
            "Release":[595.34],"Drive":[0.7],"Click":[0.4646],"Eq":[0.0],"Amp":[round(math.log(1+master*(math.exp(4)-1))/4,4)],"expanded":True}
        mc.add('SC KickBestia*',1,kn,X(0)); mc.add('SC ChannelDuplicator*',1,{"N_Chan":"2","Idx":[0,0],"expanded":True},X(1))   # one voice on L and R, as the ensemble
        mc.add('Router ScBus',1,router_out(),X(2)); mc.cable('SC_KickBestia*_1','Out','SC_ChannelDuplicator*_1','In'); mc.cable('SC_ChannelDuplicator*_1','Out','Router_ScBus_1','Value')
        ttl=track(STRIPNAMES[idx],idx,channelSource='SC_KickBestia*_1',channelCanvas=canvas)
        bp=binding('%s::SC_KickBestia*_1/Pitch'%canvas,VF,'37'); bg=binding('%s::SC_KickBestia*_1/Gate'%canvas,VF,'0'); ttl['bindings']+=[bp,bg]
        ttl['noteGroups'].append({"id":uid('notes'),"name":tr['name'],"pitch":bp['id'],"gate":bg['id'],"velocity":"","duration":"","durationDecided":False,
            "filter":"","filterDecided":False,"stutter":"","stutterDecided":False,"expanded":False,"rowHeight":48.0,"voices":1})
        assert all(v==96 for a,b,p,v in tr['notes'] if b>T0 and a<T1)
        nl=note_lane(tr,bp['id'],bg['id'],''); nl['bindingIds']=[bp['id'],bg['id']]
        for n_ in nl['pianoNotes']: n_['pitch']+=OCT; n_['velocity']=1.0      # the gate's level is a gain: full level, the velocity is in Amp
        nl['pianoLowPitch']+=OCT; nl['pianoHighPitch']+=OCT; lanes=[nl]
        strip(idx,tr['vol']*SQ2)
    elif NATIVE and idx==3:                       # NOISE: SynthDef graph
        ttl,lanes=noise_track(mc,X,canvas,tr)
    elif NATIVE and idx in (4,5):                 # sinus A / B: SynthDef graph
        ttl,lanes=sinus_graph(idx,tr,mc,canvas,X); strip(idx,tr['vol']*SQ2)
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
            sys.path.insert(0,os.path.join(ADDON,'tools','polycombbeta')); sys.path.insert(0,os.path.join(ADDON,'tools','polycombbeta','pitchdesign'))
            import bank as pbank, mapbanks
            KN={pbank.key_of(k.lower()):e for k,e in KN.items()}                                  # the Box's keys: Vib_A, Vib_F ...
            legacy={c['sc']:c for c in pbank.legacy_pitch_controls()}                             # the older pitch controls (no longer the SynthDef's), defaults = state A
            allv={sc:c['def'] for sc,c in legacy.items()}; allv.update(vals)                       # (vals already holds STATE_B for track 14)
            older={legacy[k]['key']:(int(v) if legacy[k]['mode']=='switch' else float(v)) for k,v in allv.items() if k in legacy}
            state={pbank.key_of(k):(int(v) if k in drops else float(v)) for k,v in allv.items() if k!='bpm' and k not in legacy}   # Tempo Sync (on): the patch's tempo
            state=mapbanks.migrate_slot(dict(state,**older))                                        # the pitch map's settings, Transpose (+ Global Pitch Knob), Pitch_Map_Version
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
        if RKFX:
            I,O,T=pins.pinmats(F[2],False); mc.add('SC VST',1,vst_node(1,F[2],4,(I,O,T)),X(1))
            mc.add('Router ScBus',1,router_out(),X(2)); mc.cable(PCK,'Out','SC_VST_1','In'); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value')
        else:                                     # quad_fx as SynthDefs (pins: identity)
            last,ncol=quadfx_graph(mc,PCK,quadfx_params(F[2]['preset']),X(1)[0],X(1)[1],{})
            mc.add('Router ScBus',1,router_out(),(X(1)[0]+460.0*ncol,X(1)[1])); mc.cable(last,'Out','Router_ScBus_1','Value')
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
    elif idx==9:                                  # rhythm: sampled TRK-01 bar -> blackholes (gate 14 ms late) -> LiveBuffer 'Filter Ramps' band-pass (always on) -> compressor -> MSMAX (rhythm/REPORT.md)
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
        # Reaktor's blackholes switches 14 ms after the grid in REAPER (every edge, 5 renders): delay the roll, not the audio
        cd='SC_ChannelDuplicator*_1'
        dl=mc.add('SC Delay*',1,{"N_Chan":"2","Delayms":[14.0],"Mix":[1.0],"expanded":True},(X(1)[0]+1380.0,X(1)[1]-860.0))
        mc.conn[cd]['Out'].pop(lg); mc.cable(cd,'Out',dl,'In'); mc.cable(dl,'Out',lg,'In1')
        # FILTER RAMPS cutoff: 1/8-note pulses -> Reaktor's random (LCG seed 0) -> -1..1 mapped to P 92.43..19.18 -> audio cable into Cutp
        sy=X(1)[1]-420.0
        pt=mc.add('SC TransportPulse*',2,{"Barbeats":4.0,"Beattransport":0.0,"Bpm":BPM,"Division":5,"N_Chan":"1","On":"1","Playing":0.0,"expanded":True},(X(1)[0],sy))
        for r_,port in zip(tp,('Beattransport','Bpm','Playing')): mc.cable(r_,'Value',pt,port)
        cr=mc.add('SC CongruentialRandom*',1,{"Mode":0,"N_Chan":"1","On":"1","Reset":0,"Seed":0.0,"Trigger":0,"expanded":True},(X(1)[0]+460.0,sy))
        c2=mc.add('SC ChannelDuplicator*',2,{"Idx":[0,0],"N_Chan":"2","On":"1","expanded":True},(X(1)[0]+920.0,sy))
        mp=mc.add('SC Mapper*',1,{"N_Chan":"2","Mininput":[-1.0],"Maxinput":[1.0],"Minoutput":[92.43],"Maxoutput":[19.18],"Iquantize":[0],"expanded":True},(X(1)[0]+1380.0,sy))
        mc.cable(pt,'Out',cr,'Trigger'); mc.cable(cr,'Out',c2,'In'); mc.cable(c2,'Out',mp,'In')
        sv=mc.add('SC CompensatedSVF*',1,{"N_Chan":"2","Cutp":[56.0],"Res":[0.75],"Type":[1],"expanded":True},X(2))
        ss=mc.add('SC SoftSaturator*',1,{"N_Chan":"2","Amount":[0.5621],"Mix":[1.0],"expanded":True},X(3))
        lp=mc.add('SC Filter4Pole*',1,{"N_Chan":"2","Cutp":[118.0],"Q":[2.0],"Type":[0],"Mix":[1.0],"Fm_in":[0.0],"expanded":True},X(4))
        mc.cable(mp,'Out',sv,'Cutp')
        mc.comments=[('BLACKHOLES GATE: a roll every 1/32 note, about half pass; Delay = the original gate switches 14 ms after the grid',X(1)[0]-40.0,-900.0,1880.0,330.0),
                     ('FILTER RAMPS (LiveBuffer, preset of note 82, always on): every 1/8 a new random cutoff (Reaktor\'s random, P 92.4..19.2) -> band-pass Cutp',X(1)[0]-40.0,-460.0,1880.0,330.0)]
        # LiveBuffer + ReaComp: CompressorPro fitted against REAPER's ReaComp with the filter engaged (Threshold -23.35 / Makeup 8.84 at Reaktor's level, minus/plus 4.72 dB)
        mc.add('SC CompressorPro*',1,{"N_Chan":"2","Threshold":-28.07,"Ratio":12.95,"Knee":6.21,"Attack":2.99,"Release":68.0,"Range":60.0,"Makeup":13.56,
            "Automakeup":0,"Link":1.0,"Rms":1.0,"Schpf":102.75,"Keysource":0,"Lookahead":0,"Mix":1.0,"Rmswindow":29.8,"Sclpf":505.0,"expanded":True},X(5))
        # MSMAX as the MSMax SynthDef: nulls against REAPER's MSMAX at -107 dB
        mc.add('SC MSMax*',1,{"N_Chan":"2","Amount":[6.0],"Max":1,"Release":[100.0],"Mix":[0.5],"Limit":1,"Limitrelease":[100.0],"expanded":True},X(6)); mc.add('Router ScBus',1,router_out(),X(7))
        mc.cable('SC_Timeline_Wave_Track_1','Out',lg,'In2'); mc.cable(lg,'Out',sv,'In'); mc.cable(sv,'Out',ss,'In'); mc.cable(ss,'Out',lp,'In')
        mc.cable(lp,'Out','SC_CompressorPro*_1','In'); mc.cable('SC_CompressorPro*_1','Out','SC_MSMax*_1','In'); mc.cable('SC_MSMax*_1','Out','Router_ScBus_1','Value')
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
            if RKFX:
                mc.add('SC VST',1,vst_node(1,F[1],4,pins.pinmats(F[1],True)),X(1)); mc.add('Router ScBus',1,router_out(),X(2))
                mc.cable('SC_Timeline_Wave_Track_1','Out','SC_VST_1','In'); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value'); strip(idx,tr['vol'],BLOCKS)
            else:
                # quad_fx as SynthDefs. REAPER's pins: the plugin's outputs 1 / 2 go to channels 1+2 / 3+4 (its outputs 3 / 4 nowhere), and the track's own audio passes too
                nums={}; last,ncol=quadfx_graph(mc,'SC_Timeline_Wave_Track_1',quadfx_params(F[1]['preset']),X(1)[0],X(1)[1],nums); x=X(1)[0]+460.0*ncol
                a=mc.add('SC ChannelMapper*',nums.get('SC ChannelMapper*',1),{"N_Chan":"4","Mapping":[1,3,0,0],"Gaincomp":[0,0,0,0],"expanded":True},(x,X(1)[1]))
                b=mc.add('SC ChannelMapper*',nums.get('SC ChannelMapper*',1)+1,{"N_Chan":"4","Mapping":[2,4,0,0],"Gaincomp":[0,0,0,0],"expanded":True},(x,X(1)[1]+430.0))
                mg=mc.add('SC AudioMerge*',nums.get('SC AudioMerge*',1),{"N_Chan":"4","On":"1","nInputs":"3","expanded":True},(x+460.0,X(1)[1]))
                mc.add('Router ScBus',1,router_out(),(x+920.0,X(1)[1]))
                mc.cable(last,'Out',a,'In'); mc.cable(last,'Out',b,'In'); mc.cable('SC_Timeline_Wave_Track_1','Out',mg,'In1'); mc.cable(a,'Out',mg,'In2'); mc.cable(b,'Out',mg,'In3')
                mc.cable(mg,'Out','Router_ScBus_1','Value'); strip(idx,tr['vol'],BLOCKS)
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
tracks.append(mute_track('rhythm mute',[(a,72.75 if abs(b-72.0)<0.01 else b) for a,b in env_mutes(9)],False,[TID[9]]))   # note 3 closes blackholes 72.0-72.75 s (rhythm/REPORT.md)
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
