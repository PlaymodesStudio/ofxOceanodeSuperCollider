# Read / rewrite the control values of the Reaktor state saved for track 11 (Prism, snapshot "Farewell")
import struct,collections,os
W=os.path.dirname(os.path.abspath(__file__))
BASE=W+'/presets/11_fx1.vstpreset'
def u(b,o): return struct.unpack_from('<I',b,o)[0]
def records(buf):
    """{snapshot id: (type code 1 int / 2 normalized float, value, file offset of the value)}"""
    b=buf
    for o in range(48,len(b)-48):
        if u(b,o+4)==1 and 0<u(b,o)<100000 and u(b,o+8)==32 and u(b,o+12)==2 and u(b,o+16)==2:
            recs=collections.OrderedDict(); c=o
            while c+12<=len(b) and u(b,c+4)==1 and 0<u(b,c)<100000 and 8<=u(b,c+8)<=1<<16 and c+12+u(b,c+8)<=len(b):
                size=u(b,c+8)
                if size==32 and u(b,c+12)==2 and u(b,c+16)==2:
                    tc=u(b,c+20); recs[u(b,c)]=(tc,struct.unpack_from('<f' if tc==2 else '<i',b,c+36)[0],c+36)
                c+=12+size
            if len(recs)>50: return recs
def write(out,changes,base=BASE):
    buf=bytearray(open(base,'rb').read()); r=records(buf)
    for i,v in changes.items():
        tc,_,off=r[i]; struct.pack_into('<f' if tc==2 else '<i',buf,off,v)
    open(out,'wb').write(buf); return out
if __name__=='__main__':
    r=records(open(BASE,'rb').read()); print(len(r)); print({k:(v[0],round(v[1],4)) for k,v in r.items() if not (v[0]==1 and v[1]>150)})
