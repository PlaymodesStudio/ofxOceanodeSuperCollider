# Does the offline renderer drive the PolyComb SynthDefs as the running node does? Compares every control the renderer sets
# with the live synths of one PolyCombBox (read from the app's server), and lists live controls the renderer never sets.
#   pcverify.py <A|B> <port> <first node id> <last node id> '<overrides json>'   (cwd: scratchpad sgd)
import sys,json,io,contextlib,numpy as np,pcrender,pcab,q
which,port,lo,hi=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]); over=json.loads(sys.argv[5]) if len(sys.argv)>5 else {}
s,o,k=pcab.slot(which,over,note=float(over.pop('_note',57)))
ns=pcrender.load(); ns['PITCH']=57.0; ns['BPM']=80.0
import subprocess
real=subprocess.run
def fake(*a,**kw): raise SystemExit('collected')
ns['subprocess'].run=fake
try:
    with contextlib.redirect_stdout(io.StringIO()): ns['render']([s],n=16,duration=5,output='pc/verify')
except SystemExit: pass
finally: ns['subprocess'].run=real
rec=ns['REC']; live=[(i,n,c) for i,n,c in (q.tree(port) or []) if lo<=i<=hi]
print(len(rec),'renderer synths;',len(live),'live synths')
used=set()
for name,params in rec:
    cands=[(i,n,c) for i,n,c in live if n==name and i not in used]
    if not cands: print('NOT LIVE:',name); continue
    # same def several times (routes, LFOs, filters): pair by the closest numeric match
    def dist(c):
        d=0
        for kk,v in params.items():
            if kk in c and not isinstance(v,list) and kk not in('in','out','note','gate','vel','vis','env','src','mpitch','mcut','mres','mamt','mratio','mcpitch','mcfb','mcmix','mrmix','mamp','mpan','mpw','fm','velbus','aout','grBus'): d+=abs(float(v)-float(c[kk]))
        return d
    i,n,c=min(cands,key=lambda x:dist(x[2])); used.add(i); diffs=[]
    for kk,v in params.items():
        if kk in('in','out','note','gate','vel','vis','env','src','mpitch','mcut','mres','mamt','mratio','mcpitch','mcfb','mcmix','mrmix','mamp','mpan','mpw','fm','velbus','aout','grBus'): continue
        if kk not in c: diffs.append('%s: not a live control'%kk); continue
        v0=float(v[0]) if isinstance(v,list) else float(v)
        if abs(v0-float(c[kk]))>1e-3*max(1,abs(v0)): diffs.append('%s: renderer %.4g live %.4g'%(kk,v0,c[kk]))
    extra={kk:vv for kk,vv in c.items() if kk not in params and isinstance(vv,(int,float)) and abs(vv)>1e-9 and not kk.startswith(('m','in','out')) }
    print('%-16s %d'%(name,i),'| DIFF',diffs,'| live only',{a:b for a,b in list(extra.items())[:14]})
print('live synths the renderer has no counterpart for:',sorted(set(n for i,n,c in live if i not in used)))
