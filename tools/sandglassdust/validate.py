import json,os,glob,re,sys
P=sys.argv[1]; DATA=P.split('/Presets/')[0]; bad=[]
def rj(p):
    try: return json.load(open(p))
    except Exception as e: bad.append(('parse',p,str(e))); return {}
for p in glob.glob(P+'/**/*.json',recursive=True)+glob.glob(P+'/**/.*.json',recursive=True): rj(p)
SKIP={'router_sort_order','custom_gui_snapshots','modules','connections','comments','custom_guis','midi','scope_config','description','layout','transport','transportSync','timeline'}
def check(c):
    mods=rj(c+'/modules.json'); names=set()
    for typ,inst in mods.items():
        for k in inst: names.add(typ.replace(' ','_')+'_'+str(int(k)))
    files={os.path.basename(f)[:-5] for f in glob.glob(c+'/*.json')}-SKIP
    for n in names-files: bad.append(('module w/o file',c,n))
    for n in files-names: bad.append(('file w/o module',c,n))
    nf=rj(c+'/.oceanode-node-files.json')
    if set(x[:-5] for x in nf.get('nodes',[]))!=files: bad.append(('node-files mismatch',c,sorted(set(x[:-5] for x in nf.get('nodes',[]))^files)))
    pins={}
    for n in names:
        if n.startswith('Macro_'):
            mj=rj(c+'/'+n+'.json')
            if mj.get('LocalPreset'):
                if not os.path.isdir(c+'/'+n): bad.append(('local macro dir missing',c,n)); continue
                if n not in nf.get('localMacros',[]): bad.append(('not in localMacros',c,n))
                pins[n]={rj(f).get('Name') for f in glob.glob(c+'/'+n+'/Router_*.json')}
                check(c+'/'+n)
    for s,outs in rj(c+'/connections.json').items():
        if s not in names: bad.append(('conn src missing',c,s))
        for port,d in outs.items():
            if s in pins and port not in pins[s]: bad.append(('no out pin',c,s,port))
            for dst,ps in d.items():
                if dst not in names: bad.append(('conn dst missing',c,dst))
                for dp in ps:
                    if dst in pins and dp not in pins[dst]: bad.append(('no in pin',c,dst,dp))
                    if dst.startswith('SC_Mixer_Pro'):
                        strips=[t['name'] for t in rj(c+'/'+dst+'.json')['mixerPro']['tracks']]
                        if dp not in strips: bad.append(('no strip',dp))
check(P)
tl=rj(P+'/timeline.json')['timelines'][0]
def nodefile(path):
    m=re.match(r'Macro 1( / Macro (\d+))?::([^/]+)/(.+)',path); _,sub,node,par=m.groups()
    return P+'/Macro_1'+('/Macro_'+sub if sub else '')+'/'+node+'.json', par
for t in tl['tracks']:
    for b in t['bindings']:
        f,par=nodefile(b['parameterPath'])
        if not os.path.exists(f): bad.append(('binding node',t['name'],b['parameterPath']))
        elif par not in rj(f) and par.replace('\u200b','') not in [t['name'].replace(' ','_') for t in rj(f).get('mixerPro',{}).get('tracks',[])] and not os.path.basename(f).startswith('Timeline_Piano_Roll'): bad.append(('binding param',t['name'],b['parameterPath']))
    if t.get('channelSource'):
        cc=t['channelCanvas']; m=re.match(r'Macro 1 / Macro (\d+)$',cc)
        f=P+'/Macro_1/Macro_%s/%s.json'%(m.group(1),t['channelSource']) if m else None
        if not f or not os.path.exists(f): bad.append(('channel source',t['name'],cc,t['channelSource']))
        if t.get('isWaveTrack'):
            w=rj(f); key='root#%s|%s'%(tl['id'],t['id'])
            if w.get('Channel_Track')!=key: bad.append(('wave key',t['name'],w.get('Channel_Track')))
            for c in t['clips']:
                wp=c.get('waveFilePath','')
                if wp and not os.path.exists(DATA+'/'+wp) and not os.path.exists(wp): bad.append(('sample',wp))
    elif t.get('isWaveTrack') or t.get('noteGroups'): bad.append(('not a channel',t['name']))
    for c in t['clips']:
        for l in c['lanes']:
            for k in ('pianoGateBindingId','pianoPitchBindingId'):
                if l.get(k) and l[k] not in [b['id'] for b in t['bindings']]: bad.append(('lane binding',t['name'],k))
            for e in l.get('expressionIds',[]):
                if e not in [b['id'] for b in t['bindings']]: bad.append(('expr binding',t['name'],e))
pass
print('PROBLEMS' if bad else 'OK',*bad,sep='\n')
