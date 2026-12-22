#!/usr/bin/env python3.14
# Generates Presets/GENERATIVE_MUSIC/204--SANDGLASSDUST from the REAPER project model.
import json, os, copy, base64, struct, shutil, glob, sys
import numpy as np
import model, pins
from wavio import read
HERE=os.path.dirname(os.path.abspath(__file__))
DATA=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data')
BANK='GENERATIVE_MUSIC'; NAME='204--SANDGLASSDUST'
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
        W('modules.json',mods); W('connections.json',self.conn); W('comments.json',{"NumComments":0}); W('custom_guis.json',{"panels":[]})
        W('midi.json',{}); W('scope_config.json',{"parameters":[],"version":2})
        W('.oceanode-node-files.json',{"localMacros":sorted(self.macros),"nodes":sorted(k+'.json' for k in self.nodes),"protectedNodes":[],"version":1})
        for c in self.macros.values(): c.write(); json.dump({"Description":""},open(os.path.join(c.path,'description.json'),'w'))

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
        seg=dry[i0:i1]; x=np.stack([seg[:,c] if c>=0 else np.zeros(len(seg)) for c in layout],1)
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
                   "startBeat":beat(a),"velocity":(v+0.5)/127.0})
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
tracks=[]; strips={}; timeline_keys=[]; gainvec=[1.0]*18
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
    key='Level_%d'%idx; timeline_keys.append(key)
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

for tr in TS[:18]:
    idx=tr['idx']; mkey,mc=song.macro(idx,STRIPNAMES[idx],(-760.0,40.0+ROW*(idx-1)))
    canvas='%s / Macro %d'%(SONG,idx); F={f['slot']:f for f in tr['fx']}
    X=lambda i: (-320.0+460.0*i,40.0)
    lanes=[]; ttl=None
    if idx in (2,3,4,5,7,8):                      # plain stereo instrument: plugin L -> L, R -> R
        slot=[f['slot'] for f in tr['fx'] if 'VST3i' in f['name'] and not f['bypass']][0]
        mc.add('SC VST',1,vst_node(1,F[slot]),X(0)); mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas)
        lv=tr['vol']*SQ2
        if lv>4.0: gainvec[idx-1]=2.0; lv/=2.0
        strip(idx,lv)
    elif idx in (6,12):                           # quad instrument, four separate outputs
        mc.add('SC VST',1,vst_node(1,F[1],4,(I4,I4,Z4)),X(0)); mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas)
        if idx==6:
            l,l0=level_curve(ttl,idx,lambda t: envval(('6','Volume'),t),tr['vol']); lanes.append(l); strip(idx,l0,BLOCKS)
        else: strip(idx,tr['vol'],BLOCKS,hp=112.0)
    elif idx in (13,14):                          # quad instrument -> quad effect, six automated plugin parameters
        AUTO=[(338,'VibA','Global Pitch:VibA / Reaktor 6'),(81,'Cut','Comb_oscillator:POST-CUT:Cut / Reaktor 6'),(342,'Fine','Global Pitch:fine / Reaktor 6'),
              (339,'VibF','Global Pitch:VibF / Reaktor 6'),(429,'Bend','Global Pitch:bend / Reaktor 6'),(433,'Detune','Global Pitch:Detune / Reaktor 6')]
        pub=[(i,n,float(envval((str(idx),e),np.array([T0]))[0])) for i,n,e in AUTO]
        mc.add('SC VST',1,vst_node(1,F[1],4,(I4,I4,Z4),published=pub),X(0))
        I,O,T=pins.pinmats(F[2],False); mc.add('SC VST',2,vst_node(2,F[2],4,(I,O,T)),X(1))
        mc.add('Router ScBus',1,router_out(),X(2)); mc.cable('SC_VST_1','Out','SC_VST_2','In'); mc.cable('SC_VST_2','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas)
        for i,n,e in AUTO: lanes.append(param_curve(ttl,canvas,'SC_VST_1',n,(str(idx),e)))
        l,l0=level_curve(ttl,idx,lambda t,idx=idx: envval((str(idx),'Volume'),t),tr['vol']); lanes.append(l); strip(idx,l0,BLOCKS)
    elif idx==15:                                 # MASS: quad instrument, outputs 1-2 heard, ducked from the Song canvas
        pub=[(81,'Cut',float(envval(('15','Comb_oscillator:POST-CUT:Cut / Reaktor 6'),np.array([T0]))[0]))]
        mc.add('SC VST',1,vst_node(1,F[1],4,(I4,I4,Z4),published=pub),X(0)); mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas)
        lanes.append(param_curve(ttl,canvas,'SC_VST_1','Cut',('15','Comb_oscillator:POST-CUT:Cut / Reaktor 6')))
        l,l0=level_curve(ttl,idx,lambda t: envval(('15','Volume'),t),tr['vol']*SQ2); lanes.append(l); strip(idx,l0)
    elif idx==9:                                  # rhythm: TRK-01 -> blackholes -> LiveBuffer -> compressor -> MSMAX
        O1=np.zeros((4,4)); O1[0,0]=1; O1[1,1]=1  # the drum machine's stereo pair on bus channels 1-2
        mc.add('SC VST',1,vst_node(1,F[1],4,(I4,O1,Z4)),X(0))
        mc.add('SC VST',2,vst_node(2,F[2],4,pins.pinmats(F[2],False)),X(1))
        mc.add('SC VST',3,vst_node(3,F[3],4,pins.pinmats(F[3],False)),X(2))
        mc.add('SC CompressorPro*',1,{"N_Chan":"2","Threshold":-24.35,"Ratio":6.7,"Knee":4.71,"Attack":5.3,"Release":83.0,"Range":60.0,"Makeup":8.65,
            "Automakeup":0,"Link":1.0,"Rms":1.0,"Schpf":104.0,"Keysource":0,"Lookahead":0,"Mix":1.0,"Rmswindow":25.3,"Sclpf":490.0,"expanded":True},X(3))
        mc.add('SC VST',4,vst_node(4,F[6],2),X(4)); mc.add('Router ScBus',1,router_out(),X(5))
        mc.cable('SC_VST_1','Out','SC_VST_2','In'); mc.cable('SC_VST_2','Out','SC_VST_3','In'); mc.cable('SC_VST_3','Out','SC_CompressorPro*_1','In')
        mc.cable('SC_CompressorPro*_1','Out','SC_VST_4','In'); mc.cable('SC_VST_4','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas); strip(idx,tr['vol']*SQ2)
    elif idx==11:                                 # Arpegi: Prism -> OhmBoyz, summed to mono and heard on the left only (as the project's routing does)
        mc.add('SC VST',1,vst_node(1,F[1]),X(0)); mc.add('SC VST',2,vst_node(2,F[2]),X(1))
        mc.add('SC ChannelMapper*',1,{"N_Chan":"2","Mapping":[1,1],"Gaincomp":[1,1],"expanded":True},X(2)); mc.add('Router ScBus',1,router_out(),X(3))
        mc.cable('SC_VST_1','Out','SC_VST_2','In'); mc.cable('SC_VST_2','Out','SC_ChannelMapper*_1','In'); mc.cable('SC_ChannelMapper*_1','Out','Router_ScBus_1','Value')
        ttl,lanes=note_track(tr,idx,canvas); strip(idx,tr['vol']*2.2268,balance=-1.0)
    elif idx in (1,10,16,17,18):                  # audio tracks
        layout={1:[0,0,1,1],10:[0,1,2,3],16:[0,1],17:[0,1],18:[0,1,2,3]}[idx]
        ttl=track(STRIPNAMES[idx],idx,isWaveTrack=True,waveTrackHeight=48.0,channelSource='SC_Timeline_Wave_Track_1',channelCanvas=canvas)
        ttl['waveVolumePoints']=[]; ttl['clips']=wave_clips(tr,layout)
        mc.add('SC Timeline Wave Track',1,{"Mute_When_Stopped":"0","Playback_Rate":"1","Volume":"1","Wave_Track":"0","expanded":True,
               "Channel_Track":"root#tl_1|"+ttl['id']},X(0))
        if idx==1:
            pub=[(205,'Chance',float(envval(('1','chance / Reaktor 6 FX'),np.array([T0]))[0]))]
            mc.add('SC VST',1,vst_node(1,F[2],4,pins.pinmats(F[2],False),published=pub),X(1)); mc.add('Router ScBus',1,router_out(),X(2))
            mc.cable('SC_Timeline_Wave_Track_1','Out','SC_VST_1','In'); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value'); strip(idx,tr['vol'],BLOCKS)
        elif idx==10:
            mc.add('SC VST',1,vst_node(1,F[1],4,pins.pinmats(F[1],True)),X(1)); mc.add('Router ScBus',1,router_out(),X(2))
            mc.cable('SC_Timeline_Wave_Track_1','Out','SC_VST_1','In'); mc.cable('SC_VST_1','Out','Router_ScBus_1','Value'); strip(idx,tr['vol'],BLOCKS)
        else:
            mc.add('Router ScBus',1,router_out(),X(1)); mc.cable('SC_Timeline_Wave_Track_1','Out','Router_ScBus_1','Value')
            if idx==18: strip(idx,tr['vol'],BLOCKS)
            else: strip(idx,tr['vol']*SQ2,(0,2,0))
    if lanes: ttl['clips']=[clip(STRIPNAMES[idx],0.0,BEATS,lanes)]
    tracks.append(ttl)
    if idx==1:   # the effect's automated "chance" lives on its own automation track (a wave track holds no lanes)
        at=track('ritme chance',idx)
        at['clips']=[clip('chance',0.0,BEATS,[param_curve(at,canvas,'SC_VST_1','Chance',('1','chance / Reaktor 6 FX'))])]
        tracks.append(at)
    if idx!=15: song.cable(mkey,'Out','SC_Mixer_Pro_1',STRIPNAMES[idx])
TID={i+1:None for i in range(18)}
for t in tracks:
    for i,n in STRIPNAMES.items():
        if t['name']==n: TID[i]=t['id']

# ---------- Song canvas: MASS ducked by KICK + sinus A, mixer, output ----------
EX=-360.0; y15=40.0+ROW*14
song.add('SC ChannelMapper*',1,{"N_Chan":"4","Mapping":[0,0,1,2],"Gaincomp":[0,0,0,0],"expanded":True},(EX,y15-700.0))
song.add('SC LinearGain*',1,{"N_Chan":"2","Gain":float(TS[1]['vol']),"expanded":True},(EX,y15-480.0))
song.add('SC AudioMerge*',1,{"N_Chan":"2","On":"1","nInputs":"3","expanded":True},(EX,y15-310.0))
song.add('SC CompressorPro*',1,{"N_Chan":"2","Threshold":-11.79,"Ratio":100.0,"Knee":11.0,"Attack":0.16,"Release":25.0,"Range":60.0,"Makeup":0.0,
    "Automakeup":0,"Link":1.0,"Rms":1.0,"Schpf":20.0,"Keysource":1,"Lookahead":0,"Mix":1.0,"Rmswindow":157.6,"Sclpf":20000.0,"expanded":True},(EX,y15-40.0))
song.cable('Macro_15','Out','SC_CompressorPro*_1','In'); song.cable('Macro_15','Out','SC_ChannelMapper*_1','In')
song.cable('SC_ChannelMapper*_1','Out','SC_AudioMerge*_1','In1')
song.cable('Macro_2','Out','SC_LinearGain*_1','In'); song.cable('SC_LinearGain*_1','Out','SC_AudioMerge*_1','In2')
song.cable('Macro_4','Out','SC_AudioMerge*_1','In3')
song.cable('SC_AudioMerge*_1','Out','SC_CompressorPro*_1','Sidechain'); song.cable('SC_CompressorPro*_1','Out','SC_Mixer_Pro_1','MASS')
MASTER=0.3213
mixer={"Follow_Graph_Server":"0","Gain_Vec":gainvec,"Master_Level":MASTER,"Mute_Pauses_Sources":"0","Mute_When_Stopped":"0","N_Chan":"2","Num_Inputs":"18",
       "Pause_Delay":"2","Show":"1","Show_Faders":"0","VU_Attack":"10","VU_Release":"300","expanded":True,
       "mixerPro":{"buses":[],"faderNamesFollowTracks":True,"inputNamesFollowTracks":True,
           "master":{"eq":{"bands":[[80.0,0.0,1.0],[250.0,0.0,1.0],[1000.0,0.0,1.0],[4000.0,0.0,1.0],[12000.0,0.0,1.0]],"on":False},"hp":{"24dB":True,"freq":30.0,"on":False},
                     "lim":{"ceiling":-0.3,"on":False},"max":{"ceiling":-0.3,"character":4.0,"drive":3.0,"isp":True,"on":False}},
           "numBuses":0,"numChannels":2,"numReturns":0,"numTracks":18,"published":[],"returns":[],"showFaders":False,"timeline":timeline_keys,
           "tracks":[strips[i] for i in range(1,19)]}}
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
