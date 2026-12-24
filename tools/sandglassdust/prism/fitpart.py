# Per pitch: partial table of Prism's dry voice (frequency, power at note-off, release decay, key-down behaviour, coherent part)
from partials import *
def dem(S,fr,bw,T=4.6):
    pre=int(0.08*SR); n=int(T*SR)
    return np.array([demod(np.concatenate([np.zeros(pre),s[:n]]),fr,bw)[pre:] for s in S])
def analyse(p,tag='s',verbose=True,nmax=24):
    f0=440*2**((p-69)/12); S=load(p,tag); pk=find(S,f0,nmax=nmax,thr=-62); rows=[]
    for fr,l in pk:
        bw=60.0 if fr<2.5*f0 else 100.0
        Z=dem(S,fr,bw); P=(np.abs(Z)**2).mean(0); dB=10*np.log10(P+1e-30); t=np.arange(len(P))/SR
        # refine frequency from the mean phase slope 0.12..0.3 s (power weighted)
        i0,i1=int(0.12*SR),int(0.30*SR); dph=np.angle((Z[:,i1]*np.conj(Z[:,i0])).sum()); fr2=fr+dph/(2*np.pi*(0.18))
        if abs(fr2-fr)>0.02: Z=dem(S,fr2,bw); P=(np.abs(Z)**2).mean(0); dB=10*np.log10(P+1e-30)
        # release decay: from 0.14 s until 40 dB down or the floor
        a=int(0.14*SR); lvl=dB[a]; stop=np.argmax((dB[a:]<lvl-40)|(dB[a:]<-112)); b=a+(stop if stop>0 else len(dB)-a-1); b=max(b,a+int(0.03*SR))
        sl,ic=np.polyfit(t[a:b],dB[a:b],1)
        off=0.09375; lev_off=sl*off+ic                       # release line extrapolated to the note-off
        kd=dB[int(0.045*SR):int(0.075*SR)].mean()-(sl*0.06+ic)  # key-down level against the release line at 60 ms
        c=int(0.11*SR); coh=np.abs(Z[:,c].mean())**2/(np.abs(Z[:,c])**2).mean()
        sd=np.std(20*np.log10(np.abs(Z[:,c])+1e-12))
        en=10*np.log10(P.sum()/SR+1e-30)                      # energy of the partial over the note (mean over strikes), dB re 1 s at amplitude 1
        rows.append(dict(energy_db=float(en),freq=float(fr2),ratio=float(fr2/f0),power_off_db=float(lev_off),decay_db_s=float(-sl),keydown_db=float(kd),coherent=float(coh),sd_db=float(sd),fit_s=float((b-a)/SR)))
        if verbose: print('  %9.2f Hz  ratio %8.4f  power@off %6.1f dB  decay %6.1f dB/s (T60 %5.2f s)  keydown %+5.1f dB  coherent %.2f  sd %.1f dB  fit %.2fs'%(fr2,fr2/f0,lev_off,-sl,60/(-sl),kd,coh,sd,(b-a)/SR))
    return rows
if __name__=='__main__':
    import sys,json
    tag=sys.argv[1]
    for p in sys.argv[2:]:
        print('pitch',p,flush=True); r=analyse(int(p),tag); json.dump(r,open(W+'/tab/%s%s.json'%(tag,p),'w'),indent=1)
