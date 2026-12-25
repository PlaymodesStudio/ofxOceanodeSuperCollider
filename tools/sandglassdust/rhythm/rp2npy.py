# REAPER stems (4 ch float wav) -> npy (channels 1 and 3), then deletes the wav:  rp2npy.py name [name ...]
import sys,os,numpy as np
from rlib import read
for n in sys.argv[1:]:
    x,_=read('rp/%s.wav'%n); np.save('rp_%s.npy'%n,x[:,[0,2]].astype(np.float32)); os.remove('rp/%s.wav'%n); print(n,x.shape)
