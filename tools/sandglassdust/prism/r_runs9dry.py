# Prism dry (reverb mix 0) on the 9.14 s sets, to feed the graph's reverb stage with Prism's own voices at every LFO phase
import sys
from r_runs import *
for a in sys.argv[1:]:
    x=render(runs(a,NR8,RP9),W+'/nrt/runs9%s_dry.wav'%a,(L0+NR8*RP9)/SR,W+'/presets/dry.vstpreset'); print(a,x.shape,flush=True)
