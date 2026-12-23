import numpy as np,struct
def write(path,x,sr=44100):
    x=np.asarray(x,'<f4'); 
    if x.ndim==1: x=x[:,None]
    d=x.tobytes(); ch=x.shape[1]
    with open(path,'wb') as f:
        f.write(b'RIFF'+struct.pack('<I',36+len(d))+b'WAVEfmt '+struct.pack('<IHHIIHH',16,3,ch,sr,sr*ch*4,ch*4,32)+b'data'+struct.pack('<I',len(d))+d)
