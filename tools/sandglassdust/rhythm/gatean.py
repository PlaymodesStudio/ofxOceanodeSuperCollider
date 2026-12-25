# gate edges of a blackholes output against its source: sample times of 0<->1 changes, offset from the 1/32 grid
import numpy as np,sys
SR=44100
def edges(src,out,t0=12.0,t1=84.0):
    i0=int(t0*SR); i1=int(t1*SR); s=src[i0:i1]; o=out[i0:i1]
    ok=np.abs(s)>0.003; r=np.full(len(s),np.nan); r[ok]=o[ok]/s[ok]
    st=np.where(r>0.5,1,np.where(r<0.5,0,-1))
    idx=np.flatnonzero(st>=0); v=st[idx]; ch=np.flatnonzero(np.diff(v)!=0)
    res=[]
    for c in ch:
        a,b=idx[c],idx[c+1]
        if b-a<4: res.append(((a+b)/2+i0)/SR)
    return np.array(res)
def gate_frac(src,out,act):
    pass
if __name__=='__main__':
    src=np.load(sys.argv[1]); out=np.load(sys.argv[2]); out=out[:,0] if out.ndim>1 else out
    e=edges(src,out); sl=60/80/8
    off=((e-0.0)%sl)*1000; off=np.where(off>sl*500,off-sl*1000,off)
    print(len(e),'edges; offset from the 1/32 grid (ms) p5/50/95',np.round(np.percentile(off,[5,50,95]),2))
