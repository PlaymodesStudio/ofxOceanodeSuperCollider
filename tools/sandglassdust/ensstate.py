#!/usr/bin/env python3.14
# The values a REAPER-saved Reaktor state holds for each panel control of the ensemble, by module path:
#   ensstate.py <extractor json> <ensemble .ens> <state .vstpreset> <out json>
import sys,json,struct,pcstate
report=json.load(open(sys.argv[1])); raw=open(sys.argv[2],'rb').read(); _,recs,_=pcstate.state_records(sys.argv[3])
snap=report['snapshots'][0]; cursor=int(snap['offset'],16)+4+len(snap['name'].encode())+108+snap['metadata_extension_bytes']; out={}
for r in snap['parameters']:
    sid=struct.unpack_from('<I',raw,cursor-4)[0]; size=struct.unpack_from('<I',raw,cursor)[0]
    v=recs.get(sid); out[r.get('hierarchy_path') or 'unresolved_%d'%sid]={'snapshot_id':sid,'type':r.get('module_type_name'),'value':(None if v is None else (v[1] if not isinstance(v[1],bytes) else 'compound %d bytes'%len(v[1]))),'value_type':(None if v is None else {1:'integer',2:'normalized_float'}.get(v[0],v[0]))}
    cursor+=size+8
json.dump(out,open(sys.argv[4],'w'),indent=1); print(len(out),'controls',sum(1 for v in out.values() if v['value'] is None),'without a value')
