#!/usr/bin/env python3.14
# Writes a snapshot of the PolyComb 10 ensemble into a Reaktor plugin state (.vstpreset), so Reaktor can render any of
# the ensemble's presets offline: the carrier is the state REAPER saved for track 13 (same ensemble); every control the
# snapshot stores is overwritten, and the ones it leaves out (Snap Isolate / added later) get the ensemble file's saved value,
# which is what Reaktor shows after recalling the snapshot in the ensemble as saved.
#   rkstate.py <snapshot index> <out.vstpreset>         rkstate.py list [bank]
import sys,os,struct,pickle,json
HERE='/private/tmp/claude-501/s/082639364471/scratchpad/sgd'
def u(b,o): return struct.unpack_from('<I',b,o)[0]
def records(buf):
    """offset of every scalar control record's payload in the state: {snapshot id: payload offset}"""
    b=buf; best=None
    for o in range(48,len(b)-48):
        if u(b,o+4)==1 and 0<u(b,o)<100000 and u(b,o+8)==32 and u(b,o+12)==2 and u(b,o+16)==2:
            recs={}; c=o
            while c+12<=len(b) and u(b,c+4)==1 and 0<u(b,c)<100000 and 8<=u(b,c+8)<=1<<16 and c+12+u(b,c+8)<=len(b):
                size=u(b,c+8)
                if size==32 and u(b,c+12)==2 and u(b,c+16)==2: recs[u(b,c)]=c+12
                c+=12+size
            if best is None or len(recs)>len(best): best=recs
            if len(recs)>50: break
    return best
# ENS=17 in the environment: the older ensemble PolyComb_1.7.ens (carrier state saved by the user from REAPER with 1.7 loaded;
# its snapshots in ens17/snaps17.pkl, control ids in ens17/state17.json). Default: PolyComb 10 (cristalls).
OLD=os.environ.get('ENS')=='17'
def snapshots(): return pickle.load(open(HERE+('/ens17/snaps17.pkl' if OLD else '/ens/snaps2.pkl'),'rb'))
_NP=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/polycombbeta/convert/neutral.json')
NEUTRAL=json.load(open(_NP)) if os.path.exists(_NP) and not os.environ.get('RK_FILE_VALUES') and os.environ.get('ENS')!='17' else {}
def write(index,out,carrier=None):
    carrier=carrier or HERE+('/presets/p17_fx1.vstpreset' if OLD else '/presets/13_fx1.vstpreset')
    S=snapshots(); s=S[index]; ids={p:v['snapshot_id'] for p,v in json.load(open(HERE+('/ens17/state17.json' if OLD else '/ens/stateA.json'))).items()}
    buf=bytearray(open(carrier,'rb').read()); rec=records(buf); eff={e['hierarchy_path']:e for e in (s['effective'] or [])}; n=m=0
    for path,(val,tc,raw,size) in s['params'].items():
        sid=ids.get(path); off=rec.get(sid)
        if off is None: continue
        if val is not None and raw is not None:
            struct.pack_into('<I',buf,off+8,tc); struct.pack_into('<I',buf,off+24,raw); n+=1
        elif path in NEUTRAL and path in eff:
            # the project's rule: a control the snapshot does not store is neutral (tools/polycombbeta/convert/neutral.json)
            e=eff[path]; ctc=u(buf,off+8); v=NEUTRAL[path]['value']; cp=e.get('control_properties') or {}; lo,hi=cp.get('range_endpoint_1'),cp.get('range_endpoint_2')
            if ctc==2 and e.get('module_type_name') in ('Fader','Knob') and lo is not None and hi not in (None,lo): struct.pack_into('<f',buf,off+24,float((v-lo)/(hi-lo))); m+=1
            elif ctc==2: struct.pack_into('<f',buf,off+24,float(v)); m+=1
            else: struct.pack_into('<i',buf,off+24,int(v)); m+=1
        elif path in eff and eff[path].get('source')=='module_saved_state':
            e=eff[path]; ctc=u(buf,off+8)
            if 'normalized_value' in e and ctc==2: struct.pack_into('<f',buf,off+24,float(e['normalized_value'])); m+=1
            elif 'normalized_value' not in e and ctc==1 and isinstance(e.get('value'),int): struct.pack_into('<i',buf,off+24,int(e['value'])); m+=1
    open(out,'wb').write(buf); return s['name'],s['bank'],n,m
if __name__=='__main__':
    if sys.argv[1]=='list':
        for i,s in enumerate(snapshots()):
            if len(sys.argv)<3 or s['bank']==sys.argv[2]: print(i,s['bank'],s['slot'],s['name'])
    else: print(write(int(sys.argv[1]),sys.argv[2]))
