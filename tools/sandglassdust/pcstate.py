import struct,collections
def u(b,o): return struct.unpack_from('<I',b,o)[0]
def state_records(path,count_hint=None):
    """Control records of the instrument state saved in a Reaktor VST3 state: {snapshot id: (type code, value | payload bytes)}"""
    b=open(path,'rb').read()[48:]
    best=None
    for o in range(0,len(b)-48,1):
        # a run of records: id, 1, size, payload
        if u(b,o+4)==1 and 0<u(b,o)<100000 and u(b,o+8) in (32,) and u(b,o+12)==2 and u(b,o+16)==2:
            recs=collections.OrderedDict(); c=o
            while c+12<=len(b) and u(b,c+4)==1 and 0<u(b,c)<100000 and 8<=u(b,c+8)<=1<<16 and c+12+u(b,c+8)<=len(b):
                i=u(b,c); size=u(b,c+8); p=b[c+12:c+12+size]
                if size==32 and u(p,0)==2 and u(p,4)==2:
                    tc=u(p,8); raw=u(p,24); recs[i]=(tc,struct.unpack('<f',struct.pack('<I',raw))[0] if tc==2 else struct.unpack('<i',struct.pack('<I',raw))[0],raw)
                else: recs[i]=(u(p,8) if size>=12 else -1,p,None)
                c+=12+size
            if best is None or len(recs)>len(best[1]): best=(o,recs,c)
            if len(recs)>50: break
    return best
if __name__=='__main__':
    import sys
    for f in sys.argv[1:]:
        o,recs,end=state_records(f)
        sizes=collections.Counter(len(v[1]) if isinstance(v[1],bytes) else 32 for v in recs.values())
        print(f,'start',o,'records',len(recs),'end',end,'payload sizes',dict(sizes),'types',dict(collections.Counter(v[0] for v in recs.values())))
