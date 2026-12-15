"""Map the legacy WASP notes and FL mixer events to editable OceanAudio automation."""
from pathlib import Path
import collections,json,math,struct
from flp_events import events

def upgrade(folder,flp,parts):
    folder=Path(folder)
    def get(name):
        return json.loads((folder/(name+'.json')).read_text())
    def put(name,data):
        (folder/(name+'.json')).write_text(json.dumps(data,indent=2)+'\n')
    modules=get('modules')
    if 'SC Wasp*' not in modules:return
    modules['SC WaspBox*']=modules.pop('SC Wasp*')
    def rename(data):
        return json.loads(json.dumps(data).replace('SC_Wasp*_','SC_WaspBox*_'))
    graph=rename(get('connections'))
    timeline=rename(get('timeline'))
    seq=timeline.get('timelines',[timeline])[0]
    tracks=seq['tracks']
    def bind(track,name,path,default):
        key='wasp_'+name
        track['bindings'].append(dict(id=key,parameterPath=path,valueType='NSt3__16vectorIfNS_9allocatorIfEEEE',
            defaultValue=str(default),mode='Replace',laneType='Curve',bypass=False,clampToRange=True,rowHeight=28,valueScale=''))
        return key
    for i,ns in enumerate(parts,1):
        old='SC_Wasp*_'+str(i)
        new='SC_WaspBox*_'+str(i)
        data=get(old)
        data.pop('Circuit',None)
        data.update(Show=False,Pins=False,Notecut=[0.0],Noteres=[0.0])
        if i==2:
            data['N_Chan']='8'
            down=get('SC_NtoM*_2')
            down['N_Chan']='8'
            put('SC_NtoM*_2',down)
        put(new,data)
        (folder/(old+'.json')).unlink()
        t=next(t for t in tracks if any(b['parameterPath']==new+'/Pitch' for b in t['bindings']))
        if i==2:
            t['noteGroups'][0]['voices']=8
            for b in t['bindings'][:2]:b['defaultValue']=','.join([b['defaultValue'].split(',')[0]]*8)
        lane=t['clips'][0]['lanes'][0]
        lane['expressionIds']=[]
        bykey={(n['position']/96,n['key']):n for n in ns}
        for target,field in [('Notecut','mod_x'),('Noteres','mod_y')]:
            key=bind(t,str(i)+'_'+field,new+'/'+target,0)
            lane['expressionIds'].append(key)
            lane['bindingIds'].append(key)
            for note in lane['pianoNotes']:
                src=bykey[(note['startBeat'],note['pitch'])]
                # FL hands a note's Mod X and Mod Y to the plugin as voice levels
                # in -1..1 with 0 neutral (the SDK's level params), so the FLP's
                # byte is (value-128)/128. Wasp_Eng adds 512 cutoff steps per
                # unit (measured on the DLL; WaspBox does the same), and the
                # handle spans -1..1: its 0..1 value is the byte over 256.
                note.setdefault('expression',{})[key]=src[field]/256.
    # Pattern event ID 223 holds triples of tick, destination, and raw value.
    # Decode the mixer group into insert and slot. Effects are separate from notes.
    automation=collections.defaultdict(list)
    for k,b in events(flp):
        if k==65:pattern=int.from_bytes(b,'little')
        if k==223:
            for tick,d,value in struct.iter_unpack('<IIi',b):
                group=d>>16
                if group>>6==128+13:
                    automation[group&15,d&65535].append((pattern,tick,value))
    assert {k:len(v) for k,v in automation.items() if k[1]!=0x1f00}=={(1,10):752,(0,0):762,(6,0):768}
    # These are the starts of the 8-beat patterns in the surviving playlist.
    def series(slot,param,convert):
        points=[]
        for pat,tick,val in automation[slot,param]:
            assert pat in (1,2)
            for base in (range(0,56,8) if pat==1 else [56]):
                points.append((base+tick/96,convert(val)))
        return sorted(points)
    def asfloat(x):return struct.unpack('<f',struct.pack('<i',x))[0]
    # FL's two non-linear frequency scales are approximated in MIDI pitch.
    def pitch(norm):return max(0,min(127,69+12*math.log2(20*1000**norm/440)))
    def effect(name,slot,x,y,**params):
        kind='SC '+name+'*'
        number='%02d'%slot
        assert number not in modules.setdefault(kind,{})
        modules[kind][number]=[x,y]
        node=kind.replace(' ','_')+'_'+str(slot)
        put(node,dict(N_Chan='2',expanded=False,**params))
        return node
    # Slot 4 on 10 was high pass with a linked controller and no recorded sweep.
    growl=effect('RHPF',1,730,1470,Cutp=20,Q=.15,Mix=1)
    graph[growl]=graph['SC_PhaserPro*_1']
    graph['SC_PhaserPro*_1']={'Out':{growl:{'In':None}}}
    # FL #3 and #4 share insert 10 with #2. Keep the same insert settings
    # on independent paths so each part can be unmuted from Mixer Pro.
    for i in range(3,len(parts)+1):
        y=i*600+600
        source='SC_NtoM*_'+str(i)
        for kind in ('PhaserPro','RHPF'):
            params=get('SC_'+kind+'*_1')
            params.pop('N_Chan')
            params.pop('expanded',None)
            node=effect(kind,i,730,y,**params)
            graph[node]=graph[source]
            graph[source]={'Out':{node:{'In':None}}}
            source=node
            y+=270
    hp=effect('RHPF',2,730,1800,Cutp=20,Q=.239,Mix=0)
    eq=effect('PeakFilter',1,1050,1800,Cutp=20,Db=7/60,Rq=.55,Mix=1,Levels=1)
    drive=effect('SoftSaturator',1,1370,1800,Amount=.33,Mix=0)
    phaser=effect('PhaserPro',2,1370,2090,Stages=6,Rate=.4,Depth=3,Center=76,Feedback=.35,Mix=0)
    low=effect('PeakFilter',2,1050,2090,Cutp=pitch(14865/65536),Db=3.8/60,Rq=.55,Mix=0,Levels=1)
    pan=effect('Balance',1,730,2090,NumSpeakers='2',Balance=0,Levels=1)
    chain=['SC_NtoM*_2',hp,eq,drive,phaser,low,pan]
    graph[pan]=graph[chain[0]]
    for a,b in zip(chain,chain[1:]):graph[a]={'Out':{b:{'In':None}}}
    clip=dict(id='wasp_fx_clip',name='Insert 13',startBeat=0,durationBeats=64,contentDurationBeats=64,
              contentStretch=1,repeatContent=False,muted=False,lanes=[])
    fx=dict(id='wasp_fx_track',name='WASP · Bass FX',collapsed=True,color=dict(r=120,g=170,b=215,a=255),
            isWaveTrack=False,bindings=[],clips=[clip])
    tracks.insert(4,fx)
    def curve(name,node,control,lo,hi,data,step=False):
        assert data and all(lo<=x<=hi for _,x in data)
        key=bind(fx,str(len(fx['bindings'])),node+'/'+control,data[0][1])
        points=[dict(beat=t,value=(v-lo)/(hi-lo)) for t,v in data]
        if points[0]['beat']>0:points.insert(0,dict(beat=0,value=points[0]['value']))
        points.append(dict(beat=64,value=points[-1]['value']))
        clip['lanes'].append(dict(id=key+'_lane',name=name,laneType='Curve',bindingIds=[key],valueMin=lo,
            valueMax=hi,curveInterpolation='Step' if step else 'Linear',curvePoints=points,curveClamp=True))
    curve('Filter cutoff',hp,'Cutp',0,127,[(0,20)]+series(0,0,lambda x:pitch(asfloat(x))))
    curve('EQ band 4 frequency',eq,'Cutp',20,135,[(0,20)]+series(1,10,lambda x:max(20,pitch(x/65536))))
    for slot,title,node,wet in [(0,'Filter',hp,1),(2,'Overdrive',drive,1),(4,'Phaser',phaser,.5),(5,'Low EQ',low,1)]:
        curve(title+' switch',node,'Mix',0,1,[(0,0)]+[(t,v) for t,v in series(slot,0x1f00,lambda x:x*wet) if t>=56],True)
    panstate=series(6,0x1f00,float)
    assert panstate[-1]==(56,1)
    curve('Balance',pan,'Balance',-1,1,[(0,0),(56-1/96,0)]+series(6,0,lambda x:asfloat(x)*2-1))
    # FL insert 10, shared by WASP #2, #3 and #4, as far as existing effects go.
    # Slot 1 was Predatohm ("Light distortion"): MultibandDrive stands in.
    # Slot 5 was a Parametric EQ at 59 % whose band 4 (+9.2 dB) frequency is
    # driven by the master Peak Controller "mostruo" (internal link, event
    # 227): peak follower plus a random LFO, base 13824/65536, depth 192/256,
    # speed 20643 (about 0.42 s by FL's time curve). The random LFO is drawn
    # here as steps; the part that follows the master level is not modelled.
    import random
    rng=random.Random(2007)
    period=.4217*175/60
    sweep=[(k*period,pitch(13824/65536+192/256*rng.random())) for k in range(int(64/period)+1)]
    clip=dict(id='wasp_growl_fx_clip',name='Insert 10',startBeat=0,durationBeats=64,contentDurationBeats=64,
              contentStretch=1,repeatContent=False,muted=False,lanes=[])
    fx=dict(id='wasp_growl_fx_track',name='WASP · Growl FX',collapsed=True,color=dict(r=120,g=200,b=160,a=255),
            isWaveTrack=False,bindings=[],clips=[clip])
    tracks.append(fx)
    def after(source,node):
        graph[node]=graph[source]
        graph[source]={'Out':{node:{'In':None}}}
    for n,i in enumerate([1]+list(range(3,len(parts)+1))):
        y=(i if i>1 else 2)*600+(870 if i>1 else 0)
        drive=effect('MultibandDrive',n+1,1050,y,Lowdrive=0,Middrive=9,Highdrive=6,Mix=1)
        after('SC_NtoM*_'+str(i),drive)
        wah=effect('PeakFilter',n+3,1050,y+270,Cutp=sweep[0][1],Db=9.2/60,Rq=.55,Mix=7600/12800,Levels=1)
        after('SC_RHPF*_'+str(i),wah)
        curve('EQ band 4 frequency '+('#2' if i==1 else '#%d'%i),wah,'Cutp',20,135,sweep,True)
    put('connections',graph);put('modules',modules);put('timeline',timeline)
    if (folder/'.oceanode-node-files.json').exists():
        index=get('.oceanode-node-files')
        index['nodes']=sorted(p.name for p in folder.glob('SC_*.json'))
        put('.oceanode-node-files',index)
