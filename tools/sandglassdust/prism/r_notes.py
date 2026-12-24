# Prism alone: one note of every pitch the track uses (velocity 127, the track's length 93.75 ms), 14 s each
from plib import *
P=sorted(set(n[2] for n in NOTES)); D=0.09375
if __name__=='__main__':
    for p in P:
        x=prism([(0.0,D,p,127)],W+'/nrt/n%d.wav'%p,14.0); print(p,x.shape,np.round(db(np.abs(x).max(0)),2),np.round(db(rms(x[:SR])),2))
    # repeats: same note second render; two strikes in one render; held note
    x=prism([(0.0,D,61,127)],W+'/nrt/n61b.wav',14.0)
    x=prism([(0.0,D,61,127),(14.0,D,61,127),(28.0,D,61,127)],W+'/nrt/n61x3.wav',42.0)
    x=prism([(0.0,3.0,61,127)],W+'/nrt/n61held.wav',14.0)
    x=prism([(0.0,D,61,127)],W+'/nrt/n61notp.wav',14.0,tp=False)
    for v in (1,32,64,100):
        x=prism([(0.0,D,61,v)],W+'/nrt/n61v%d.wav'%v,14.0)
