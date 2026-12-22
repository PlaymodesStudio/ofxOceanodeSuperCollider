import struct,base64
from chunks import *
def split(e):
    # stream until a line that decodes shorter than 96... reaper: header+state stream, then tail block. Find tail = last line(s) after stream length reached
    lines=[base64.b64decode(l) for l in e.raw]
    data=b''.join(lines)
    o=8; nin=struct.unpack_from('<i',data,o)[0]; o+=4
    ins=struct.unpack_from('<%dQ'%nin,data,o); o+=8*nin
    nout=struct.unpack_from('<i',data,o)[0]; o+=4
    outs=struct.unpack_from('<%dQ'%nout,data,o); o+=8*nout
    size,one,flag=struct.unpack_from('<iii',data,o); o+=12
    state=data[o:o+size]; tail=data[o+size:]
    return dict(id=data[:4],magic=data[4:8].hex(),ins=ins,outs=outs,state=state,tail=tail,flag=flag,one=one)
def vst3parts(state):
    cs,one=struct.unpack_from('<ii',state,0); comp=state[8:8+cs]
    o=8+cs; ks,one2=struct.unpack_from('<ii',state,o); ctrl=state[o+8:o+8+ks]
    return comp,ctrl,len(state)-(o+8+ks)
def reaeq(st):
    ver,nb=struct.unpack_from('<ii',st,0); o=8; bands=[]
    for i in range(nb):
        typ,en,f,g,q=struct.unpack_from('<iiddd',st,o); o+=32; b=st[o]; o+=1
        bands.append((typ,en,round(f,2),round(20*__import__('math').log10(max(g,1e-9)),2),round(q,3),b))
    rest=st[o:]
    return ver,bands,rest.hex()
if __name__=='__main__':
    import math
    for tn,(e,byp) in allfx:
        if e.name!='VST': continue
        s=split(e)
        def m(x): return ','.join(hex(v)[2:] for v in x)
        print(tn,'|',e.args[0],'byp',byp,'magic',s['magic'],'IN',m(s['ins']),'OUT',m(s['outs']),'state',len(s['state']),'tail',s['tail'][:40])
        if 'ReaEQ' in e.args[0]: print('    ',reaeq(s['state']))
        if 'ReaComp' in e.args[0]: print('    ',[round(x,5) for x in struct.unpack_from('<21f',s['state'],8)], s['state'][:8].hex())
        if 'VST3' in e.args[0]:
            c,k,rem=vst3parts(s['state']); print('     comp',len(c),c[:24],'ctrl',len(k),k[:16],'rem',rem)
