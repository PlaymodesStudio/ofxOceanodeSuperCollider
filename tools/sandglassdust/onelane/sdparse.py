import struct,sys
def parse(path):
    b=open(path,'rb').read(); p=[0]
    def r(fmt):
        v=struct.unpack_from('>'+fmt,b,p[0]); p[0]+=struct.calcsize('>'+fmt); return v if len(v)>1 else v[0]
    def pstr():
        n=b[p[0]]; s=b[p[0]+1:p[0]+1+n].decode(); p[0]+=1+n; return s
    assert b[:4]==b'SCgf'; ver=struct.unpack_from('>i',b,4)[0]; p[0]=8; nd=r('h'); out=[]
    for _ in range(nd):
        name=pstr(); nk=r('i'); consts=[r('f') for _ in range(nk)]
        npar=r('i'); init=[r('f') for _ in range(npar)]
        nn=r('i'); names=[(pstr(),r('i')) for _ in range(nn)]
        nu=r('i'); ugens=[]
        for _ in range(nu):
            cl=pstr(); rate=b[p[0]]; p[0]+=1; ni=r('i'); no=r('i'); sp=r('h')
            ins=[r('ii') for _ in range(ni)]; outs=[b[p[0]+k] for k in range(no)]; p[0]+=no
            ugens.append((cl,rate,ins,outs,sp))
        nv=r('h')
        for _ in range(nv): pstr(); nvp=r('i'); [r('f') for _ in range(nvp)]
        out.append(dict(name=name,consts=consts,init=init,names=sorted(names,key=lambda x:x[1]),ugens=ugens))
    return out
if __name__=='__main__':
    for d in parse(sys.argv[1]):
        print(d['name'],'ugens',len(d['ugens']))
        print(' controls',[(n,i,d['init'][i]) for n,i in d['names']])
        from collections import Counter
        print(' ',Counter(u[0] for u in d['ugens']).most_common())
