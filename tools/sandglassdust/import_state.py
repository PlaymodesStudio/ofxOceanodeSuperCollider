#!/usr/bin/env python3.14
# Feeds the instrument state saved in a REAPER project's Reaktor chunk through tools/polycomb/import_ensemble.py:
# the ensemble's own file gives the control descriptors, one of its snapshots is the carrier whose values are replaced.
import sys,os,json,struct,subprocess,pathlib,copy
ROOT=pathlib.Path(os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider'))
sys.path.insert(0,str(ROOT/'tools/polycomb')); sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import pcstate
def run(ens,state,name,profile,out):
    ens=pathlib.Path(ens); out=pathlib.Path(out); out.mkdir(parents=True,exist_ok=True)
    extractor=ROOT/'tools/ReaktorPatchExtractor/dist/Reaktor Patch Extractor.app/Contents/MacOS/ReaktorPatchExtractor'
    report=json.loads(subprocess.check_output([str(extractor),str(ens)],text=True)); raw=bytearray(ens.read_bytes())
    _,recs,_=pcstate.state_records(state)
    snap=copy.deepcopy(report['snapshots'][0])
    cursor=int(snap['offset'],16)+4+len(snap['name'].encode())+108+snap['metadata_extension_bytes']
    log=dict(replaced=0,type_mismatch=[],missing_in_state=[],compound_in_carrier=[],compound_in_state=[k for k,v in recs.items() if isinstance(v[1],bytes)])
    seen=set()
    for r in snap['parameters']:
        sid=struct.unpack_from('<I',raw,cursor-4)[0]; size=struct.unpack_from('<I',raw,cursor)[0]; seen.add(sid)
        if sid in recs and not isinstance(recs[sid][1],bytes):
            # (a control the carrier snapshot leaves empty is "isolated" there: the live state still holds its value)
            tc,val,rawv=recs[sid]
            if size==40:
                if tc!=r['value_type_code']: log['type_mismatch'].append((sid,r['value_type_code'],tc))
                struct.pack_into('<I',raw,cursor+12,tc); struct.pack_into('<I',raw,cursor+36,rawv)
            else: log.setdefault('filled_isolated',[]).append(sid)
            r['value_type_code']=tc; r['value_type']='integer' if tc==1 else 'normalized_float'; r['value']=val; r['raw_value_u32']=rawv; log['replaced']+=1
        elif sid not in recs: log['missing_in_state'].append(sid)
        else: log['compound_in_carrier'].append((sid,size))
        cursor+=size+8
    log['only_in_state']=sorted(set(recs)-seen)
    for k in ('name','container_name'):
        if k in snap: snap[k]=snap[k] if k=='name' else name
    snap['container_name']=name
    report['snapshots']=[snap]
    patched=out/('carrier_'+ens.name); patched.write_bytes(raw)
    # the importer's own profile, with the control count of this build of the ensemble (PolyComb 10 has 422 of the 2018 profile's 472)
    import importlib.util,types
    src=(ROOT/'tools/polycomb/import_ensemble.py').read_text().replace("'2018':472","'2018':%d"%len(snap['parameters']))
    import_ensemble=types.ModuleType('import_ensemble'); import_ensemble.__file__=str(ROOT/'tools/polycomb/import_ensemble.py')
    exec(compile(src,str(ROOT/'tools/polycomb/import_ensemble.py'),'exec'),import_ensemble.__dict__)
    real=subprocess.check_output
    def fake(cmd,*a,**k):       # only the extractor's call is answered here (the importer also runs its migration tool)
        return json.dumps(report) if 'ReaktorPatchExtractor' in str(cmd[0]) else real(cmd,*a,**k)
    subprocess.check_output=fake
    sys.argv=['import_ensemble.py',str(patched),'--profile',profile,'--output',str(out)]
    try: import_ensemble.main()
    finally: subprocess.check_output=real
    json.dump(log,open(out/'state-injection.json','w'),indent=1)
    return log
if __name__=='__main__':
    log=run(*sys.argv[1:6]); print({k:(v if not isinstance(v,list) or len(v)<12 else '%d items: %s...'%(len(v),v[:8])) for k,v in log.items()})
