# Prism with its reverb off (control 788, Reverb Mix -> 0): the voice alone
from plib import *
import state
DRY=state.write(W+'/presets/dry.vstpreset',{788:0.0})
D=0.09375
if __name__=='__main__':
    x=prism([(0.0,D,61,127)],W+'/nrt/d61.wav',10.0,preset=DRY); print('L==R',np.abs(x[:,0]-x[:,1]).max(), np.abs(x).max())
    # 24 strikes of the same note, 8 s apart
    x=prism([(8.0*k,D,61,127) for k in range(24)],W+'/nrt/d61x24.wav',8.0*24,preset=DRY)
    x=prism([(8.0*k,D,73,127) for k in range(24)],W+'/nrt/d73x24.wav',8.0*24,preset=DRY)
