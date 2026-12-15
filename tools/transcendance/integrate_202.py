"""Add the WASP growl, WASP #4 and WASP FM bass to an existing OceanAudio preset.

    integrate_202.py <built '2--TRANSCENDANCE WITH WASP' folder> <target preset folder>

Additive: the target's own nodes, tracks and strips are kept. Refuses a target
that already has a WaspBox. Take a backup first.

What it builds, from the original FLP's settings:
- One WaspBox per part. The growl and #4 play one voice ("cut itself" on the FL
  channels: a new note kills the last one, and Wasp_Eng then keeps its two dual
  voices in phase). The bass keeps eight voices for its chords.
- FL insert 10 for the growl and #4, each on its own stereo path: MultibandDrive
  (for Predatohm), PhaserPro, RHPF, PeakFilter (Parametric EQ band 4).
- The master Peak Controller's LFO output on that band's frequency as nodes:
  Phasor -> Random Generator -> Ranger -> Cutp. Period and range are node values.
- The bass as its notes only: no insert effects and no automation curves.
The target's own pad, keys, samples and strips are not touched.
"""
import copy,json,sys
from pathlib import Path

def main(package,target):
    package,target=Path(package),Path(target)
    def src(name):return json.loads((package/(name+'.json')).read_text())
    def get(name):return json.loads((target/(name+'.json')).read_text())
    def put(name,data):(target/(name+'.json')).write_text(json.dumps(data,indent=4)+'\n')
    modules=get('modules');graph=get('connections');index=get('.oceanode-node-files')
    assert 'SC WaspBox*' not in modules,'target already has a WaspBox'
    def node(kind,slot,x,y,data):
        modules.setdefault(kind,{})
        number='%02d'%slot
        assert number not in modules[kind],(kind,slot)
        modules[kind][number]=[float(x),float(y)]
        name=kind.replace(' ','_')+'_'+str(slot)
        assert not (target/(name+'.json')).exists(),name
        put(name,data);index['nodes'].append(name+'.json')
        return name
    def wire(a,port,b,inlet):graph.setdefault(a,{}).setdefault(port,{}).setdefault(b,{})[inlet]=None
    def free(kind):return max([int(k) for k in modules.get(kind,{})]+[0])+1
    def fx(kind,x,y,old,chan,**over):
        data={**src(old),'N_Chan':str(chan),'expanded':False,**over}
        return node('SC '+kind+'*',free('SC '+kind+'*'),x,y,data)

    timeline=get('timeline');seq=timeline['timelines'][0]
    old={t['name']:t for t in src('timeline')['tracks']}
    track_model=copy.deepcopy(next(t for t in seq['tracks'] if not t['isWaveTrack'] and t['clips']))
    lane_model=copy.deepcopy(track_model['clips'][0]['lanes'][0]);lane_model['pianoNotes']=[]
    note_model=track_model['clips'][0]['lanes'][0]['pianoNotes'][0]
    def new_track(key,name,color):
        t=copy.deepcopy(track_model)
        t.update(id='wasp_track_'+key,name=name,bindings=[],noteGroups=[],color=dict(a=255,**color))
        clip=t['clips'][0];clip.update(id='wasp_clip_'+key,name=name,lanes=[],startBeat=0.,durationBeats=64.,contentDurationBeats=64.)
        seq['tracks'].append(t)
        return t,clip
    def binding(t,key,path,default):
        t['bindings'].append(dict(bypass=False,clampToRange=True,defaultValue=default,id=key,laneType='Curve',mode='Replace',
                                  parameterPath=path,rowHeight=28.,valueScale='',valueType='NSt3__16vectorIfNS_9allocatorIfEEEE'))
        return key

    # Mixer strips are cloned from the target's first strip, effects off.
    mixer=get('SC_Mixer_Pro_1');strips=mixer['mixerPro']['tracks']
    old_strips={s['name']:s for s in src('SC_Mixer_Pro_1')['mixerPro']['tracks']}
    def strip(name,like,**over):
        s=copy.deepcopy(strips[0])
        for k in ('echo','rvb','comp','sat','wide'):s[k]['on']=False
        s.update(name=name,balance=0.,mute=False,solo=False,eq=False,color=[105,185,170])
        for k,v in {**old_strips[like],**over}.items():
            if k=='name':continue
            if isinstance(v,dict) and isinstance(s.get(k),dict):s[k].update(v)
            else:s[k]=v
        strips.append(s)
        mixer['Gain_Vec'].append(s['level']);mixer['Balance_Vec'].append(0.)
        mixer['Num_Inputs']=str(len(strips));mixer['mixerPro']['numTracks']=len(strips)
        return name

    def part(key,title,old_track,old_node,voices,x,y,mono,per_note=True):
        data={**src(old_node),'N_Chan':str(voices),'Show':False,'Pins':False,'expanded':False}
        box=node('SC WaspBox*',free('SC WaspBox*'),x,y,data)
        o=old[old_track];olane=o['clips'][0]['lanes'][0]
        t,clip=new_track(key,title,dict(r=105,g=185,b=170))
        pitch=binding(t,'wasp_%s_pitch'%key,box+'/Pitch',','.join(['60']*voices))
        gate=binding(t,'wasp_%s_gate'%key,box+'/Gate',','.join(['0']*voices))
        handles=[]
        # per_note: the FLP's Mod X and Mod Y as cutoff and resonance handles
        for eid in olane.get('expressionIds',[]) if per_note else []:
            b=next(b for b in o['bindings'] if b['id']==eid)
            handles.append((eid,binding(t,'wasp_%s_%s'%(key,b['parameterPath'].split('/')[1].lower()),
                                        box+'/'+b['parameterPath'].split('/')[1],b['defaultValue'])))
        notes=sorted(olane['pianoNotes'],key=lambda n:(n['startBeat'],n['pitch']))
        starts=sorted({n['startBeat'] for n in notes})
        lane=copy.deepcopy(lane_model)
        for n in notes:
            # Cut itself: a note ends where the next later one starts.
            later=[s for s in starts if s>n['startBeat']]
            dur=min([n['durationBeats']]+[later[0]-n['startBeat']] if later else [n['durationBeats']])
            lane['pianoNotes'].append({**note_model,'pitch':n['pitch'],'startBeat':n['startBeat'],'durationBeats':dur,
                'velocity':n['velocity'],'probability':1.,'mutation':0.,'mutationGroup':0,
                **({'expression':{new:n['expression'][eid] for eid,new in handles}} if handles else {})})
        lane.update(id='wasp_lane_'+key,name=title,bindingIds=[pitch,gate]+[h for _,h in handles],pianoPitchBindingId=pitch,
                    pianoGateBindingId=gate,pianoVelocityBindingId='',expressionIds=[h for _,h in handles],
                    pianoMonophonic=mono,pianoLowPitch=24,pianoHighPitch=96)
        clip['lanes']=[lane]
        t['noteGroups']=[dict(track_model['noteGroups'][0],id='wasp_notes_'+key,name=title,pitch=pitch,gate=gate,velocity='',voices=voices)]
        return box

    X,Y=1200.,-700.
    # The master Peak Controller "mostruo": LFO output, random shape, base
    # 13824/65536, volume 192/256. The 0.42 s period (1.23 beats at 175 BPM)
    # comes from FL's general time curve and is an estimate: it is Phasor Div.
    def random(key,x,y,beats,lo,hi):
        ph=node('Phasor',free('Phasor'),x,y,{'Audio_Rate':'0','Div':beats,'Init_Ph':0.,'Loop':'1','Mult':1.,'Multi_Trigger':'0','Phase':0.,'expanded':False})
        rg=node('Random Generator',free('Random Generator'),x+260,y,{'BiPow':0.,'Dist':-1.,'Index':0.,'Length':1.,'Max':hi,'Min':lo,
                'Non_Repeating':'0','Output':lo,'Ph_Off':0.,'Phase':0.,'Pow':0.,'Quant':0,'Rnd_Add':0.,'Seed':0,'expanded':True})
        # FL's 0..1 frequency (20 Hz * 1000^x) as the MIDI pitch the SC filters take.
        ra=node('Ranger',free('Ranger'),x+520,y,{'Max_In':1.,'Max_Out':135.0789,'Min_In':0.,'Min_Out':15.4868,'expanded':True})
        wire(ph,'Phase',rg,'Phase');wire(rg,'Output',ra,'Input')
        return ra
    sweep=random('growl',X,Y-260,1.23,13824/65536,13824/65536+192/256)
    for n,(key,title,trk,oldnode) in enumerate([('growl','WASP growl','WASP 2 growl','SC_WaspBox*_1'),('4','WASP #4','WASP #4','SC_WaspBox*_4')]):
        y=Y+n*330
        box=part(key,title,trk,oldnode,1,X,y,True)
        # The engine is mono, as the original. The insert is stereo: the voice
        # goes to both channels and the phaser's Spread moves them apart, then
        # the strip's ping-pong echo.
        up=node('SC NtoM*',free('SC NtoM*'),X+300,y+170,{'N_Chan':'1','NumOut':'2','Level':1,'expanded':False})
        drive=fx('MultibandDrive',X+420,y,'SC_MultibandDrive*_1',2)
        # Mix by ear (the user's value): FL's slot was at 73 %, but PhaserPro at
        # that level colours the sound far more than Fruity Phaser did.
        phaser=fx('PhaserPro',X+740,y,'SC_PhaserPro*_1',2,Spread=.5,Mix=.25)
        hp=fx('RHPF',X+1060,y,'SC_RHPF*_1',2)
        wah=fx('PeakFilter',X+1380,y,'SC_PeakFilter*_3',2)
        name=strip('GROWL' if key=='growl' else 'WASP 4','Growl',sat={'on':False},
                   bands=[[45.,0.,1.],[250.,0.,1.],[1300.,0.,1.],[4000.,0.,1.],[12000.,-10.,1.]])
        for a,b in zip([box,up,drive,phaser,hp],[up,drive,phaser,hp,wah]):wire(a,'Out',b,'In')
        wire(wah,'Out','SC_Mixer_Pro_1',name);wire(sweep,'Output',wah,'Cutp')

    y=Y+760
    bass=part('bass','WASP FM bass','WASP FM bass','SC_WaspBox*_2',8,X,y,False,per_note=False)
    # Stereo: the eight voices are spread from left to right. FL insert 13's
    # effects were switched and swept by recorded automation only: neither they
    # nor those curves are added, the part is its notes.
    down=node('SC NtoM*',free('SC NtoM*'),X+420,y,{'N_Chan':'8','NumOut':'2','Level':1,'expanded':False})
    wire(bass,'Out',down,'In')
    wire(down,'Out','SC_Mixer_Pro_1',strip('WASP BASS','Bass'))
    # The target's pad is left exactly as it is: nothing is inserted after it.
    index['nodes']=sorted(set(index['nodes']))
    for name,ports in graph.items():
        for dests in ports.values():
            for other in dests:assert (target/(name+'.json')).exists() and (target/(other+'.json')).exists(),(name,other)
    put('modules',modules);put('connections',graph);put('.oceanode-node-files',index)
    put('timeline',timeline);put('SC_Mixer_Pro_1',mixer)
    print('added',len(index['nodes']),'nodes in all;',[t['name'] for t in seq['tracks']][-4:],[s['name'] for s in strips][-3:])
if __name__=='__main__':main(*sys.argv[1:3])
