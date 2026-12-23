import numpy as np,sys
from wavio import read
SR=44100
def run(pa,pb,segs=((0.5,6,'impulses'),(6.5,21,'sines'),(22.5,26.5,'noise ch0'),(28.5,32.5,'noise all'),(33,40,'tail'))):
    a,_=read(pa); b,_=read(pb); n=min(len(a),len(b)); a=a[:n]; b=b[:n]
    for (t0,t1,nm) in segs:
        s=slice(int(t0*SR),int(t1*SR)); r=b[s]-a[s]
        print('%-10s residual %6.1f dB   level b-a per ch %s'%(nm,10*np.log10((r**2).mean()/(a[s]**2).mean()),np.round(10*np.log10((b[s]**2).mean(0)/(a[s]**2).mean(0)),2)))
if __name__=='__main__': run(sys.argv[1],sys.argv[2])
