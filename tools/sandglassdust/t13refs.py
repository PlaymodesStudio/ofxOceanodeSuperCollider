from chain import *
from pccmp import peaks,spec,bands
for t,note in ((13,57),(14,57)):
    tr=TS[t-1]; F={f['slot']:f for f in tr['fx']}
    sc=Score(); loaddefs(sc)
    vq(sc,1000,F[1],np.eye(4),np.eye(4),np.zeros((4,4)),16,0)       # the instrument alone, before quad_fx, saved settings
    sc.note(1000,'vstQuad',LEAD,30.0,note,96)
    sc.render(HERE+'/nrt/c%ds.wav'%t,LEAD+20.0); x=load(HERE+'/nrt/c%ds.wav'%t)
    seg=x[int(6*SR):int(18*SR)]
    print('track',t,'note',note,'rms per ch dB',np.round(20*np.log10(np.sqrt((seg**2).mean(0))+1e-9),1))
    for ch in (0,2):
        f,X=spec(seg[:,ch]); print('  ch',ch,'peaks Hz/dB',peaks(f,X,12)); print('     bands',bands(f,X))
