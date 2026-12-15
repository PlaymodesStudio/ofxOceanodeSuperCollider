"""Add the FLP's slide notes to a preset's WASP piano rolls.

    slides_202.py <preset folder> <recovered.json> <original.flp>

In place; take a backup first. build.py's arrange() leaves slide notes out
(FL note flag 8). Here they come back as slide notes of the timeline piano
roll, with the note handle values FL's Mod X and Mod Y give them.
"""
import json,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).parent))
from build import legacy_notes

TRACKS={'WASP growl':15,'WASP #3':16,'WASP #4':17,'WASP FM bass':18}
def slides_of(patterns,clips,channel):
    out=[]
    for clip in clips:
        if clip['flags']&8192:continue
        off=max(0,clip['start_offset']);limit=clip['length']
        for n in patterns.get(clip['pattern'],[]):
            if n['channel']!=channel or not n['flags']&8:continue
            local=n['position']-off
            if 0<=local<limit:out.append({**n,'position':clip['position']+local})
    return out

def main(target,recovered,flp):
    target=Path(target)
    rec=json.loads(Path(recovered).read_text());patterns=legacy_notes(Path(flp))
    f=target/'timeline.json';timeline=json.loads(f.read_text())
    for track in timeline['timelines'][0]['tracks']:
        channel=TRACKS.get(track['name'])
        if channel is None or not track['clips']:continue
        lane=track['clips'][0]['lanes'][0]
        lane['pianoNotes']=[n for n in lane['pianoNotes'] if not n.get('slide')]
        if not lane['pianoNotes']:continue
        model=lane['pianoNotes'][0]
        found=slides_of(patterns,rec['playlist'],channel)
        handles=lane.get('expressionIds',[])
        for n in found:
            note={**model,'pitch':n['key'],'startBeat':n['position']/96,'durationBeats':n['length']/96,
                  'velocity':min(1.,n['velocity']/128),'probability':1.,'mutation':0.,'slide':True}
            # the handles, in the order every WASP lane has them: cutoff (Mod X), resonance (Mod Y)
            note['expression']={h:n[k]/256. for h,k in zip(handles,('mod_x','mod_y'))}
            lane['pianoNotes'].append(note)
        lane['pianoNotes'].sort(key=lambda n:(n['startBeat'],n.get('slide',False),n['pitch']))
        print(track['name'],len(found),'slides',[(round(n['position']/96,2),n['key'],round(n['length']/96,2),n['mod_x']) for n in found])
    f.write_text(json.dumps(timeline,indent=4)+'\n')
if __name__=='__main__':main(*sys.argv[1:4])
