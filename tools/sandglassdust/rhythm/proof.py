# proof table: REAPER (sampled bar -> Reaktor blackholes / LiveBuffer -> ReaComp -> MSMAX, 3 runs) against
# today's chain and the new chain (app SynthDefs offline, 3 runs each), over the song's active rhythm passages
import numpy as np,glob
from metrics import *
def prep(x,shift=34,extra_mute=None):
    x=np.r_[np.zeros(shift),x][:6879600]
    if extra_mute: x=x.copy(); x[int((extra_mute[0]-60)*SR):int((extra_mute[1]-60)*SR)]=0
    return x
sets={'REAPER reference':[np.load('rp_bar_full_%d.npy'%k)[:,0] for k in (1,2,3)],
      'today (band-pass steps)':[prep(np.load('out_today_%d.npy'%k)) for k in range(3)],
      'new (no filter, gate +14 ms, fitted comp, 72.0-72.75 muted)':[prep(np.load('out_new_%d.npy'%k),extra_mute=(72.0,72.75)) for k in range(3)],
      'new without the gate delay':[prep(np.load('out_new_nodelay_%d.npy'%k),extra_mute=(72.0,72.75)) for k in range(3)],
      'today without the band-pass':[prep(np.load('out_today_nofilter_%d.npy'%k)) for k in range(3)]}
S={k:[summary(x,name=k) for x in v] for k,v in sets.items()}
ref=S['REAPER reference']
rb=np.mean([r['bands']-r['rms'] for r in ref],0); rr=np.mean([r['rms'] for r in ref])
print('%-58s %6s %7s %7s %7s %7s %7s %7s %7s   %s'%('chain (mean of 3 runs)','rms','hitpk50','env5_50','env5_10','hitrms50','hitrms10','crest50','attack50','band shape vs ref 20..10k (dB, level removed)'))
for k,v in S.items():
    m=lambda f:np.mean([f(r) for r in v])
    b=np.mean([r['bands']-r['rms'] for r in v],0)-rb
    print('%-58s %6.1f %7.1f %7.1f %7.1f %7.1f %7.1f %7.1f %7.1f   %s'%(k,m(lambda r:r['rms']),m(lambda r:r['hit_peak'][1]),m(lambda r:r['env5'][1]),m(lambda r:r['env5'][0]),
        m(lambda r:r['hit_rms'][1]),m(lambda r:r['hit_rms'][0]),m(lambda r:r['hit_crest'][1]),m(lambda r:r['attack'][1]),' '.join('%5.1f'%x for x in b)))
print('run-to-run spread of the reference: rms %s'%np.round([r['rms'] for r in ref],1))
