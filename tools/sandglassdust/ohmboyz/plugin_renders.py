# every plugin render proof.py compares against (run once in the working copy, after sigs.py and prism.py)
import numpy as np,wf,fwd,loop
from ob import *
D=W+'/presets/dryonly.vstpreset'; F=W+'/presets/fb0.vstpreset'
y=load('prism_dry.wav'); wf.write('p_prism.wav',y)                    # the instrument's render without the 0.5 s lead: the plugin's input
fwd.make('p_fwdL.wav'); loop.make('p_loop.wav')
import iso                                                           # (iso.py: isolated impulses, the test that shows the wake-up ramp)
jobs=[('noise','full',PRESET),('noise','dry',D),('noise','fb0',F),('bursts','full',PRESET),('bursts','dry',D),('bursts','fb0',F),
      ('sat','full',PRESET),('sat','dry',D),('sat','fb0',F),('lim','full',PRESET),('lim','dry',D),('lim','fb0',F),
      ('prism','full',PRESET),('prism','dry',D),('loop','full',PRESET),('loop','dry',D),('fwdL','fb0',F)]
for sig,kind,pre in jobs:
    out={'loop':{'full':'o_loop.wav','dry':'o_loop_dry.wav'},'fwdL':{'fb0':'o_fwdL.wav'}}.get(sig,{}).get(kind,'o_%s_%s.wav'%(sig,kind))
    if os.path.exists('p_%s.wav'%sig): run('p_%s.wav'%sig,out,preset=pre); print(out)
    else: print('missing p_%s.wav: run sigs.py first'%sig)
