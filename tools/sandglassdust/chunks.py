import base64,sys,re,struct
sys.path.insert(0,'.')
from rpp import *
r=parse(PATH)
def fxlist(node):
    out=[];byp=None
    for e in node.ch:
        if isinstance(e,list) and e[0]=='BYPASS': byp=e[1]
        if isinstance(e,N) and e.name in('VST','JS'):
            out.append((e,byp))
    return out
def blob(e):
    # raw lines: first b64 header (ends when a line decodes with '='?), reaper: 3 sections: header line(s), state, footer(preset name)
    data=[]
    for l in e.raw:
        try: data.append(base64.b64decode(l))
        except Exception as ex: data.append(b'')
    return data
allfx=[('MASTER',x) for x in fxlist(r.kid('MASTERFXLIST'))]
for ti,t in enumerate(r.kids('TRACK')):
    fx=t.kid('FXCHAIN')
    if fx: allfx+= [('%d %s'%(ti+1,t.val('NAME')[0]),x) for x in fxlist(fx)]
if __name__=='__main__':
  for tn,(e,byp) in allfx:
    if e.name!='VST': print(tn,'JS',e.args, e.ch[:3]); continue
    d=blob(e); full=b''.join(d)
    strs=set(re.findall(rb'[\x20-\x7e]{6,}',full))
    paths=[s.decode() for s in strs if b'/' in s or b'.ens' in s or b'.ism' in s or b'.wav' in s or b'.aif' in s]
    print('\n',tn,'|',e.args[0],'byp',byp,'lines',len(e.raw),'bytes',len(full),'firstline',len(d[0]),d[0][:64].hex())
    print('   paths:',paths[:12])
