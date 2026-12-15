"""Add WASP #3 to a preset macros_202.py has been run on, and centre the bass.

    add_wasp3_202.py <preset folder> <built '2--TRANSCENDANCE WITH WASP' folder>

In place; take a backup first. WASP #3 shares the growl's sound and FL insert,
so its macro, piano track and mixer strip are copies of WASP #4's. The bass's eight voices are summed to one centred
channel: spread from left to right, each note came from another place.
"""
import copy,json,shutil,sys
from pathlib import Path

def main(target,package):
    target,package=Path(target),Path(package)
    def get(name,folder=target):return json.loads((folder/(name+'.json')).read_text())
    def put(name,data,folder=target):(folder/(name+'.json')).write_text(json.dumps(data,indent=4)+'\n')
    modules=get('modules');graph=get('connections');index=get('.oceanode-node-files')
    timeline=get('timeline');seq=timeline['timelines'][0];mixer=get('SC_Mixer_Pro_1')
    tracks={t['name']:t for t in seq['tracks']}
    macro_of=lambda t:int(t['bindings'][0]['parameterPath'].split('::')[0].split()[1])

    bass=target/('Macro_%d'%macro_of(tracks['WASP FM bass']))
    for f in bass.glob('SC_NtoM*.json'):
        d=json.loads(f.read_text());d['NumOut']='1';f.write_text(json.dumps(d,indent=4)+'\n')

    assert 'WASP #3' not in tracks
    growl=macro_of(tracks['WASP growl']);four=macro_of(tracks['WASP #4'])
    number=max(int(k) for k in modules['Macro'])+1
    shutil.copytree(target/('Macro_%d'%four),target/('Macro_%d'%number))   # same nodes as the track copied below
    put('Macro_%d'%number,{**get('Macro_%d'%four),'Local_Name':'WASP 3'})
    x,y=modules['Macro']['%02d'%four];gx,gy=modules['Macro']['%02d'%growl]
    modules['Macro']['%02d'%number]=[x+(x-gx),y+(y-gy)]
    index['nodes']=sorted(set(index['nodes']+['Macro_%d.json'%number]));index['localMacros']=sorted(set(index['localMacros']+['Macro_%d'%number]))

    strips=mixer['mixerPro']['tracks']
    like=next(iter(graph['Macro_%d'%four]['ScBus']['SC_Mixer_Pro_1']))
    strip=copy.deepcopy(next(s for s in strips if s['name']==like));strip.update(name='GROWL3',mute=False,solo=False)
    strips.append(strip);mixer['Gain_Vec'].append(mixer['Gain_Vec'][[s['name'] for s in strips].index(like)]);mixer['Balance_Vec'].append(0.)
    mixer['Num_Inputs']=str(len(strips));mixer['mixerPro']['numTracks']=len(strips)
    graph['Macro_%d'%number]={'ScBus':{'SC_Mixer_Pro_1':{'GROWL3':None}}}

    old=next(t for t in json.loads((package/'timeline.json').read_text())['tracks'] if t['name']=='WASP #3')
    olane=old['clips'][0]['lanes'][0]
    t=copy.deepcopy(tracks['WASP #4']);lane=t['clips'][0]['lanes'][0]
    rename={}
    def swap(value):
        if isinstance(value,str):
            for a,b in rename.items():value=value.replace(a,b)
            return value
        if isinstance(value,list):return [swap(v) for v in value]
        if isinstance(value,dict):return {swap(k):swap(v) for k,v in value.items()}
        return value
    for b in t['bindings']:rename[b['id']]=b['id'].replace('wasp_4_','wasp_3_')
    rename.update({'wasp_track_4':'wasp_track_3','wasp_clip_4':'wasp_clip_3','wasp_lane_4':'wasp_lane_3','wasp_notes_4':'wasp_notes_3',
                   'Macro %d::'%four:'Macro %d::'%number,'WASP #4':'WASP #3'})
    note=copy.deepcopy(lane['pianoNotes'][0]);lane['pianoNotes']=[]
    t=swap(t);lane=t['clips'][0]['lanes'][0]
    assert t['id']!=tracks['WASP #4']['id'] and all('wasp_3_' in b['id'] for b in t['bindings'])
    notes=sorted(olane['pianoNotes'],key=lambda n:(n['startBeat'],n['pitch']));starts=sorted({n['startBeat'] for n in notes})
    for n in notes:
        later=[s for s in starts if s>n['startBeat']]          # cut itself
        dur=min(n['durationBeats'],later[0]-n['startBeat']) if later else n['durationBeats']
        lane['pianoNotes'].append({**note,'pitch':n['pitch'],'startBeat':n['startBeat'],'durationBeats':dur,'velocity':n['velocity'],
            'expression':{new:n['expression'][o] for o,new in zip(olane['expressionIds'],lane['expressionIds'])}})
    seq['tracks'].insert(seq['tracks'].index(tracks['WASP #4'])+1,t)

    for name,ports in graph.items():
        for dests in ports.values():
            for other in dests:assert (target/(name+'.json')).exists() and (target/(other+'.json')).exists(),(name,other)
    put('modules',modules);put('connections',graph);put('.oceanode-node-files',index);put('timeline',timeline);put('SC_Mixer_Pro_1',mixer)
    print('WASP #3 in Macro_%d,'%number,len(lane['pianoNotes']),'notes,',[b['parameterPath'] for b in t['bindings']])
if __name__=='__main__':main(*sys.argv[1:3])
