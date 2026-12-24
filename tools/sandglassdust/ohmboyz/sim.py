# Model of OhmBoyz with this state (what the measurements say it does), sample by sample
import numpy as np
SR=44100.0
PITCH0,PITCHD,LFO1B=69.747,43.727,32.02856688318077     # cutoff (MIDI) = PITCH0 + PITCHD * tri(beat / LFO1B)
QF=2.22; PANP,LFO2B=0.5041,12.0; GWET=0.446; FB=0.5; DLY=24806.25
def lfo(n,beat0=80.0,bpm=80.0,off=0.0):
    beat=beat0+(np.arange(n)+off)/SR*bpm/60.0
    x=(beat/LFO1B)%1.0; tri=1-np.abs(2*x-1)
    return PITCH0+PITCHD*tri, PANP*np.sin(2*np.pi*beat/LFO2B)
def run(x,beat0=80.0,fb=FB,q=QF,gwet=GWET,dly=DLY,dry=1.0,off=0.0,sat=None,pitch0=PITCH0,pitchd=PITCHD):
    """x: (n,2) input as the plugin gets it. returns (n,2)"""
    n=len(x); m=x.sum(1); pitch,pan=lfo(n,beat0,off=off); pitch=pitch+(pitch0-PITCH0)+(pitchd-PITCHD)*(pitch-PITCH0)/PITCHD
    fc=440*2**((pitch-69)/12); w0=2*np.pi*fc/SR; al=np.sin(w0)/(2*q); c=np.cos(w0)
    b0=((1-c)/2/(1+al)).tolist(); a1=(-2*c/(1+al)).tolist(); a2=((1-al)/(1+al)).tolist()
    D=int(dly); fr=dly-D
    y=[0.0]*n; ml=m.tolist(); x1=x2=y1=y2=0.0
    for i in range(n):
        j=i-D
        if j>=1:
            w=(ml[j]+fb*y[j])*(1-fr)+(ml[j-1]+fb*y[j-1])*fr
        else: w=0.0
        v=b0[i]*(w+2*x1+x2)-a1[i]*y1-a2[i]*y2
        x2=x1;x1=w;y2=y1;y1=v
        if sat is not None: v=sat(v)
        y[i]=v
    y=np.array(y)*gwet
    return np.stack([x[:,0]*dry+y*(1-pan)/2,x[:,1]*dry+y*(1+pan)/2],1)
