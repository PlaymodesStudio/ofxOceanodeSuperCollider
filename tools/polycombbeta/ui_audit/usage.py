import json,glob,os,collections
B=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/nodeSnapshots/PolycombBetaBox/banks')
snd={r['key']:r for r in json.load(open('sounddefaults.json'))}
mp=json.load(open('mapdefaults.json'))
slots=[]
for f in sorted(glob.glob(B+'/*.json')):
    for i,s in enumerate(json.load(open(f))['slots']):
        if isinstance(s,dict) and s: slots.append((os.path.basename(f)[:-5],i,s))
print('slots',len(slots))
def default(k):
    if k in snd: return snd[k]['def']
    if k in mp: return mp[k][0]
    return None
use=collections.Counter(); other=collections.Counter()
for b,i,s in slots:
    for k,v in s.items():
        d=default(k)
        if d is None: other[k]+=1; continue
        if isinstance(v,list): continue
        try:
            if abs(float(v)-float(d))>1e-6: use[k]+=1
        except: pass
out={'slots':len(slots),'use':{k:use.get(k,0) for k in list(snd)+list(mp)},'unknown':dict(other.most_common(60))}
json.dump(out,open('usage.json','w'),indent=1)
