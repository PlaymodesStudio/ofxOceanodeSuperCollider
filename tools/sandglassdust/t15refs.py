from chain import *
tr=TS[14]; F={f['slot']:f for f in tr['fx']}; fx=F[1]
for cut in (0.3,0.6,1.0):
    sc=Score(); loaddefs(sc)
    vq(sc,1000,fx,np.eye(4),np.eye(4),np.zeros((4,4)),16,0)
    sc.ucmd(0.05,1000,'vstQuad','/set',81,float(cut))
    sc.note(1000,'vstQuad',LEAD,30.0,64,126)
    sc.render(HERE+'/nrt/c15s_%02d.wav'%int(cut*10),LEAD+26.0)
    x=load(HERE+'/nrt/c15s_%02d.wav'%int(cut*10)); print('cut',cut,'rms dB',np.round(20*np.log10(np.sqrt((x[4*SR:,:2]**2).mean(0))+1e-9),1),flush=True)
