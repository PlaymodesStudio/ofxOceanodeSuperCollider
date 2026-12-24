# Prism's dry render through the installed MetaVerb2 against Prism's own wet render (same notes, same noise)
import sys
from scr import *
from an import ld
from revsys import resdb
LEAD=0.5
def run(nm,size=0.73,locut=0.305,hicut=0.555,mix=0.65,t=0.01,tag='mv'):
    g=G(); rv=g.synth(t,'MetaVerb2',dict(**{'in':16,'out':0},size=size,locut=locut,hicut=hicut,mix=mix))
    g.play(LEAD,W+'/nrt/%s_dry_mono.wav'%nm,16)
    d=ld(nm+'_dry'); return g.render(W+'/nrt/%s_%s.wav'%(nm,tag),len(d)/SR+LEAD)[int(LEAD*SR):]
if __name__=='__main__':
    for nm in ('revR','revA'):
        y=run(nm); s=ld(nm+'_sav'); n=min(len(y),len(s))
        print(nm,'rms mine',np.round(20*np.log10(np.sqrt((y[:n]**2).mean(0))),2),'prism',np.round(20*np.log10(np.sqrt((s[:n]**2).mean(0))),2))
        best=min((resdb(np.roll(y[:n,0],lag),s[:n,0]),lag) for lag in range(-80,81)); print('  best lag',best, 'R at that lag %.1f'%resdb(np.roll(y[:n,1],best[1]),s[:n,1]))
