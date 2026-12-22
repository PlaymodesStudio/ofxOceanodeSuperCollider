import socket,struct,sys,time
def pad(b): return b+b'\0'*((4-len(b)%4)%4)
def s(x): return pad(x.encode()+b'\0')
def msg(addr,*a):
    t=',';d=b''
    for v in a:
        if isinstance(v,int): t+='i';d+=struct.pack('>i',v)
        elif isinstance(v,float): t+='f';d+=struct.pack('>f',v)
        else: t+='s';d+=s(v)
    return s(addr)+s(t)+d
def parse(b):
    i=b.index(b'\0'); addr=b[:i].decode(); o=(i//4+1)*4; j=b.index(b'\0',o); tags=b[o+1:j].decode(); o=(j//4+1)*4; out=[]
    for c in tags:
        if c=='i': out.append(struct.unpack_from('>i',b,o)[0]); o+=4
        elif c=='f': out.append(round(struct.unpack_from('>f',b,o)[0],4)); o+=4
        elif c=='s': k=b.index(b'\0',o); out.append(b[o:k].decode()); o=(k//4+1)*4
    return addr,out
def tree(port):
    so=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); so.settimeout(2); so.sendto(msg('/g_queryTree',0,1),('127.0.0.1',port))
    try: b,_=so.recvfrom(1<<20)
    except Exception as e: return None
    a,o=parse(b); 
    # flatten: flag, nodeID, numChildren, then nodes
    i=0; flag=o[0]; res=[]
    def node(i):
        nid=o[i]; nch=o[i+1]; i+=2
        if nch==-1:
            name=o[i]; i+=1; nc=o[i]; i+=1; ctl={}
            for _ in range(nc): ctl[o[i]]=o[i+1]; i+=2
            res.append((nid,name,ctl))
        else:
            for _ in range(nch): i=node(i)
        return i
    node(1); return res
if __name__=='__main__':
    for port in (57110,57111,57112):
        r=tree(port)
        if r is None: print(port,'no reply'); continue
        import collections
        print(port,len(r),'synths',dict(collections.Counter(n for _,n,_ in r)))
        for nid,name,ctl in r:
            if name.startswith('mixerProTrack'): print('   ',nid,name,{k:ctl[k] for k in ('in','out','level','mute','mgate','mglide','masterLevel','balance') if k in ctl})
