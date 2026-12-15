"""Use WaspBox's own outputs in a preset's WASP macros: Channels 2, no NtoM.

    stereo_202.py <preset folder>

In place; take a backup first. WaspBox puts every voice's two dual voices on
its two outputs, so the NtoM that copied or mixed the voices goes.
"""
import json,sys
from pathlib import Path

def main(target):
    # The monophonic piano lanes of the root timeline, as (macro folder, node).
    timeline=json.loads((Path(target)/'timeline.json').read_text())['timelines'][0]
    mono_boxes=set()
    for t in timeline['tracks']:
        for b in t['bindings']:
            if '::' in b['parameterPath'] and t['clips'] and t['clips'][0]['lanes'][0].get('pianoMonophonic'):
                canvas,rest=b['parameterPath'].split('::');mono_boxes.add(('Macro_'+canvas.split()[-1],rest.split('/')[0]))
    for m in sorted(x for x in Path(target).glob('Macro_*') if x.is_dir()):
        box=next(iter(m.glob('SC_WaspBox*.json')),None)
        if box is None:continue
        d=json.loads(box.read_text());d['Channels']='2'
        mono=mono_boxes is not None and (m.name,box.stem) in mono_boxes
        if mono:d['N_Chan']='1'           # a part whose notes cut each other: one voice
        box.write_text(json.dumps(d,indent=4)+'\n')
        g=json.loads((m/'connections.json').read_text());mods=json.loads((m/'modules.json').read_text())
        # (also an NtoM left unconnected on the canvas)
        for name in sorted({f.stem for f in m.glob('SC_NtoM*.json')}|{n for n in g if n.startswith('SC_NtoM')}):
            after=g.pop(name,{}).get('Out',{})
            for ports in g.values():
                if name in ports.get('Out',{}):ports['Out'].pop(name);ports['Out'].update(after)
            mods.get('SC NtoM*',{}).pop('%02d'%int(name.rsplit('_',1)[1]),None)
            if 'SC NtoM*' in mods and not mods['SC NtoM*']:mods.pop('SC NtoM*')
            (m/(name+'.json')).unlink(missing_ok=True)
            index=m/'.oceanode-node-files.json'
            if index.exists():
                i=json.loads(index.read_text());i['nodes']=[n for n in i['nodes'] if n!=name+'.json'];index.write_text(json.dumps(i,indent=4)+'\n')
        (m/'connections.json').write_text(json.dumps(g,indent=4)+'\n');(m/'modules.json').write_text(json.dumps(mods,indent=4)+'\n')
        n=box.stem;chain=[n]
        while not n.startswith('Router'):
            n=next(iter(g[n]['Out']));chain.append(n)
            assert (m/(n+'.json')).exists(),n
        print(m.name,' > '.join(chain),'| voices',d['N_Chan'],'outputs',d['Channels'])
if __name__=='__main__':main(sys.argv[1])
