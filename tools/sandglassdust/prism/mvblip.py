# Short pings (Modal TIME at 0) through Prism's reverb against the same dry pings through MetaVerb2
from scr import *
from an import ld,spec,peaks
LEAD=0.5
def mv(dry_mono_wav,dur,size=0.73,locut=0.305,hicut=0.555,mix=0.65,t=0.01,out='t_mvb'):
    g=G(); g.synth(t,'MetaVerb2',dict(**{'in':16,'out':0},size=size,locut=locut,hicut=hicut,mix=mix)); g.play(LEAD,dry_mono_wav,16)
    return g.render(W+'/nrt/%s.wav'%out,dur+LEAD)[int(LEAD*SR):]
def edc(x,t0,t1,step=0.25):
    return np.array([10*np.log10((x[int(t*SR):int((t+step)*SR)]**2).mean()+1e-30) for t in np.arange(t0,t1,step)])
if __name__=='__main__':
    d=ld('blip_dry')[:,0]; wf.write(W+'/nrt/blip_dry_mono.wav',d)
    for mix,ref in ((1.0,'blip_wet'),(0.65,'blip_sav')):
        y=mv(W+'/nrt/blip_dry_mono.wav',len(d)/SR,mix=mix); s=ld(ref); n=min(len(y),len(s))
        for i,p in enumerate((48,61,73,85,97)):
            a=y[i*8*SR:(i+1)*8*SR]; b=s[i*8*SR:(i+1)*8*SR]
            ea=edc(a.sum(1)/2,0,6); eb=edc(b.sum(1)/2,0,6)
            print('mix',mix,'note',p,'level diff (mine-prism) per 250 ms, dB:',np.round((ea-eb)[:16],1),' first 250ms L/R mine',np.round(edc(a[:,0],0,.25)-edc(a[:,1],0,.25),1),'prism',np.round(edc(b[:,0],0,.25)-edc(b[:,1],0,.25),1))
