import numpy as np, struct
def read(path):
    b=open(path,'rb').read()
    assert b[:4] in(b'RIFF',b'RF64'); o=12; fmt=None; data=None
    while o<len(b)-8:
        cid=b[o:o+4]; sz=struct.unpack_from('<I',b,o+4)[0]
        if cid==b'fmt ': fmt=struct.unpack_from('<HHIIHH',b,o+8)
        if cid==b'data':
            if sz==0xffffffff or o+8+sz>len(b): sz=len(b)-o-8
            data=b[o+8:o+8+sz]; break
        o+=8+sz+(sz&1)
    tag,ch,sr,_,ba,bits=fmt
    if bits==16: x=np.frombuffer(data,'<i2').astype(np.float64)/32768
    elif bits==24:
        a=np.frombuffer(data[:len(data)//3*3],np.uint8).reshape(-1,3).astype(np.int32)
        x=(a[:,0]|(a[:,1]<<8)|(a[:,2]<<16)); x=np.where(x>=1<<23,x-(1<<24),x)/float(1<<23)
    elif bits==32 and tag in(3,0xfffe) : x=np.frombuffer(data[:len(data)//4*4],'<f4').astype(np.float64)
    elif bits==32: x=np.frombuffer(data,'<i4')/2.0**31
    n=len(x)//ch
    return x[:n*ch].reshape(n,ch),sr
