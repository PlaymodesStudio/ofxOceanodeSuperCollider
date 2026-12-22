# Live read of the app's scsynth servers without the control dump (big graphs overflow one UDP reply):
#   q2.py                      synth names per server
#   q2.py <name prefix> ctl..  those controls of every synth whose def name starts with the prefix (/s_get; arrays: ctl:n)
import socket,sys,collections
from q import msg,parse
def ask(port,*m,size=1<<20):
    so=socket.socket(socket.AF_INET,socket.SOCK_DGRAM); so.settimeout(2); so.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,1<<22); so.sendto(msg(*m),('127.0.0.1',port))
    try: return parse(so.recvfrom(size)[0])
    except Exception as e: return None
def synths(port):
    r=ask(port,'/g_queryTree',0,0)
    if r is None: return None
    o=r[1]; res=[]
    def node(i):
        nid=o[i]; nch=o[i+1]; i+=2
        if nch==-1: res.append((nid,o[i])); return i+1
        for _ in range(nch): i=node(i)
        return i
    node(1); return res
if __name__=='__main__':
    for port in (57110,57111,57112):
        r=synths(port)
        if r is None: print(port,'no reply'); continue
        if len(sys.argv)<2: print(port,len(r),dict(collections.Counter(n for _,n in r))); continue
        for nid,name in r:
            if name.startswith(sys.argv[1]):
                out={}
                for c in sys.argv[2:]:
                    if ':' in c:
                        k,n=c.split(':'); a=ask(port,'/s_getn',nid,k,int(n)); out[k]=a[1][3:] if a else None
                    else:
                        a=ask(port,'/s_get',nid,c); out[c]=a[1][2] if a else None
                print(port,nid,name,out)
