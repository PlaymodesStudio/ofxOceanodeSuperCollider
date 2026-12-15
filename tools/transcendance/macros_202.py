"""Wrap the WASP graphs of a merged preset in local macros, and add Toxic2.

    macros_202.py <preset folder> [<recovered.json> <original.flp>]

Works in place on a preset integrate_202.py has been run on (or that the app
has saved since). Take a backup first.

- Each WASP part (WaspBox, its effects, and for the growl parts the Phasor ->
  Random Generator -> Ranger that sweeps the EQ band) becomes a local macro
  with one audio output, ScBus. The root timeline keeps the notes and reaches
  the WaspBox inside as "Macro N::SC_WaspBox*_k/Pitch".
- The Phasors and Random Generators follow the transport, one value per beat.
  The growl and WASP #4 share a seed, so both get the same sweep, as the one
  Peak Controller of the FL project gave them.
- With the FLP given: FL channel 1 (Toxic2, "LongDelaySeq") as a piano track
  on a new SteamPipeBox with its own mixer strip. The sound is left at the
  node's defaults.
"""
import copy,json,sys
from pathlib import Path

SEED=2007
def kind_of(name):
    base,number=name.rsplit('_',1)
    return base.replace('_',' '),'%02d'%int(number)

def main(target,recovered=None,flp=None):
    target=Path(target)
    def get(name,folder=target):return json.loads((folder/(name+'.json')).read_text())
    def put(name,data,folder=target):(folder/(name+'.json')).write_text(json.dumps(data,indent=4)+'\n')
    modules=get('modules');graph=get('connections');index=get('.oceanode-node-files')
    timeline=get('timeline');seq=timeline['timelines'][0]
    mixer=get('SC_Mixer_Pro_1')
    macro_model={k:v for k,v in get('Macro_1').items() if k in ('Active','Reset_Ph_on_Active','RetriggerSnapshotOnActive',
                 'Retrigger_Snapshot_on_Active','Show_Names','Show_Snapshot?','Snapshot','Snapshot_Cols','Snapshot_Rows')}
    sweep=None
    for name,ports in graph.items():
        if name.startswith('Ranger_') and any(d.startswith('SC_PeakFilter') for d in ports.get('Output',{})):
            ranger=name
            generator=next(n for n,p in graph.items() if ranger in p.get('Output',{}))
            phasor=next(n for n,p in graph.items() if generator in p.get('Phase',{}))
            sweep=(phasor,generator,ranger)
    moved_paths={}
    def wrap(title,first,number):
        chain=[first]
        while True:
            nxt=next(iter(graph[chain[-1]]['Out']))
            if nxt=='SC_Mixer_Pro_1':break
            chain.append(nxt)
        strip=next(iter(graph[chain[-1]]['Out']['SC_Mixer_Pro_1']))
        folder=target/('Macro_%d'%number);folder.mkdir()
        inner_modules={};inner_graph={};inner_nodes=[]
        for name in chain:
            kind,num=kind_of(name)
            inner_modules.setdefault(kind,{})[num]=modules[kind].pop(num)
            if not modules[kind]:modules.pop(kind)
            (target/(name+'.json')).rename(folder/(name+'.json'));inner_nodes.append(name+'.json')
            index['nodes'].remove(name+'.json')
            inner_graph[name]=graph.pop(name)
        x,y=inner_modules[kind_of(chain[-1])[0]][kind_of(chain[-1])[1]]
        inner_modules['Router ScBus']={'01':[x+330,y]}
        put('Router_ScBus_1',{'Exclude_From_Snapshots':'0','Name':'ScBus','expanded':True},folder);inner_nodes.append('Router_ScBus_1.json')
        inner_graph[chain[-1]]={'Out':{'Router_ScBus_1':{'Value':None}}}
        wah=next((n for n in chain if sweep and n in graph.get(sweep[2],{}).get('Output',{})),None)
        if wah:
            wx,wy=inner_modules[kind_of(wah)[0]][kind_of(wah)[1]]
            for i,(old,new,dx) in enumerate(zip(sweep,('Phasor_1','Random_Generator_1','Ranger_1'),(-780,-520,-260))):
                data=get(old)
                if i==0:data.update(Div=1.,Mult=1.,Sync_To_Transport='1',Init_Ph=0.)   # one cycle a beat
                if i==1:data.update(Sync_To_Transport='1',Seed=SEED)
                put(new,data,folder);inner_nodes.append(new+'.json')
                inner_modules.setdefault(kind_of(new)[0],{})['01']=[wx+dx,wy+260]
            # On the transport a Random Generator draws from (Seed, Step, Phase):
            # without the Phasor's Cycle on its Step it repeats one value.
            inner_graph['Phasor_1']={'Phase':{'Random_Generator_1':{'Phase':None}},'Cycle':{'Random_Generator_1':{'Step':None}}}
            inner_graph['Random_Generator_1']={'Output':{'Ranger_1':{'Input':None}}}
            inner_graph['Ranger_1']={'Output':{wah:{'Cutp':None}}}
        put('modules',inner_modules,folder);put('connections',inner_graph,folder)
        put('.oceanode-node-files',{'localMacros':[],'nodes':sorted(inner_nodes),'protectedNodes':[],'version':1},folder)
        macro='Macro_%d'%number
        px,py=inner_modules[kind_of(first)[0]][kind_of(first)[1]]
        modules['Macro']['%02d'%number]=[px,py]
        put(macro,{**macro_model,'Color':'105, 185, 170, 255','Description':'','LocalPreset':True,'Local_Name':title,
                   'RouterSortOrder':['ScBus'],'expanded':True})
        index['nodes'].append(macro+'.json');index['localMacros'].append(macro)
        graph[macro]={'ScBus':{'SC_Mixer_Pro_1':{strip:None}}}
        moved_paths[first+'/']='Macro %d::%s/'%(number,first)
    number=max(int(k) for k in modules['Macro'])+1
    boxes=sorted(n for n in graph if n.startswith('SC_WaspBox'))
    titles={t['bindings'][0]['parameterPath'].split('/')[0]:t['name'] for t in seq['tracks'] if t['bindings'] and t['bindings'][0]['parameterPath'].startswith('SC_WaspBox')}
    for box in boxes:
        wrap(titles[box].upper().replace('#','').replace('  ',' '),box,number);number+=1
    if sweep:
        for name in sweep:
            graph.pop(name);kind,num=kind_of(name);modules[kind].pop(num)
            if not modules[kind]:modules.pop(kind)
            (target/(name+'.json')).unlink();index['nodes'].remove(name+'.json')
    for t in seq['tracks']:
        for b in t['bindings']:
            for old,new in moved_paths.items():
                if b['parameterPath'].startswith(old):b['parameterPath']=new+b['parameterPath'][len(old):]

    if flp:
        sys.path.insert(0,str(Path(__file__).parent))
        from build import legacy_notes,arrange
        rec=json.loads(Path(recovered).read_text())
        notes=arrange(legacy_notes(Path(flp)),rec['playlist'],1)      # FL channel 1: Toxic2
        assert len(notes)==12
        px,py=modules['SC analogBox']['01']
        modules.setdefault('SC steampipeBox',{})['01']=[px,py-420]
        put('SC_steampipeBox_1',{'Channels':'2','Voices':'4','Master':'1','Show':'0','expanded':True})
        index['nodes'].append('SC_steampipeBox_1.json')
        model=copy.deepcopy(next(t for t in seq['tracks'] if not t['isWaveTrack'] and t['clips'] and t['clips'][0]['lanes'][0]['pianoNotes']))
        lane=model['clips'][0]['lanes'][0];note=lane['pianoNotes'][0]
        def binding(key,param,default):
            return dict(model['bindings'][0],id=key,parameterPath='SC_steampipeBox_1/'+param,defaultValue=default)
        model.update(id='toxic_track',name='Toxic2',color=dict(a=255,r=215,g=150,b=90),
                     bindings=[binding('toxic_pitch','Pitch','60,60,60,60'),binding('toxic_gate','Gate','0,0,0,0')])
        model['clips'][0].update(id='toxic_clip',name='Toxic2')
        lane.update(id='toxic_lane',name='Toxic2',bindingIds=['toxic_pitch','toxic_gate'],pianoPitchBindingId='toxic_pitch',
                    pianoGateBindingId='toxic_gate',pianoVelocityBindingId='',expressionIds=[],pianoMonophonic=False,
                    pianoNotes=[{**{k:v for k,v in note.items() if k!='expression'},'pitch':n['key'],'startBeat':n['position']/96,
                                 'durationBeats':n['length']/96,'velocity':min(1.,n['velocity']/128),'probability':1.,'mutation':0.}
                                for n in notes])
        model['noteGroups']=[dict(model['noteGroups'][0],id='toxic_notes',name='Toxic2',pitch='toxic_pitch',gate='toxic_gate',velocity='',voices=4)]
        seq['tracks'].append(model)
        strips=mixer['mixerPro']['tracks'];strip=copy.deepcopy(strips[0])
        for k in ('echo','rvb','comp','sat','wide'):strip[k]['on']=False
        strip.update(name='TOXIC',level=1.,balance=0.,mute=False,solo=False,eq=False,color=[215,150,90])
        strips.append(strip);mixer['Gain_Vec'].append(1.);mixer['Balance_Vec'].append(0.)
        mixer['Num_Inputs']=str(len(strips));mixer['mixerPro']['numTracks']=len(strips)
        graph['SC_steampipeBox_1']={'Out':{'SC_Mixer_Pro_1':{'TOXIC':None}}}

    index['nodes']=sorted(set(index['nodes']));index['localMacros']=sorted(set(index['localMacros']))
    for name,ports in graph.items():
        for dests in ports.values():
            for other in dests:assert (target/(name+'.json')).exists() and (target/(other+'.json')).exists(),(name,other)
    put('modules',modules);put('connections',graph);put('.oceanode-node-files',index)
    put('timeline',timeline);put('SC_Mixer_Pro_1',mixer)
    print('macros',index['localMacros'],'| root',sorted(graph))
if __name__=='__main__':main(*sys.argv[1:4])
