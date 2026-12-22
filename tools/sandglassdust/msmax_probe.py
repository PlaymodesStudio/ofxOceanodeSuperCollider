# One-line summaries of MSMAX behaviour for a set of parameter overrides (Reaktor render per configuration).
import sys,json,numpy as np,msmax_run
from msmax_an import *
def summary(name):
    x,_=read(HERE+'/msmax_in.wav'); sec=json.load(open(HERE+'/msmax_sec.json')); y0,_=read(HERE+'/'+name); y=y0[22017:]
    a,_=sect(x,sec,'noise-50'); b,_=sect(y,sec,'noise-50'); G=(b[:,0]*a[:,0]).sum()/(a[:,0]**2).sum()
    a,lv=sect(x,sec,'static1000'); b,_=sect(y,sec,'static1000'); n=int(0.6*SR)
    st=' '.join('%d:%.1f'%(l,db(np.abs(b[k*n+int(.35*n):(k+1)*n-200,0]).max())) for k,l in enumerate(lv) if l>=-20)
    ts=[s for s in sec if s[0]=='stephot'][0][1]; i0=int((ts+2.0)*SR); xs=x[i0:i0+int(.4*SR),0]*G; ys=y[i0:i0+int(.4*SR),0]; ok=np.abs(xs)>0.03*abs(G)/2.2
    g=np.where(ok,ys/np.where(ok,xs,1),np.nan); m=np.array([np.nanmedian(g[i:i+441]) for i in range(0,len(g)-441,441)])
    i1=int((ts+1.0)*SR); up=y[i1+2:i1+14,0]
    return 'gain %.3f dB | static peak dB %s\n     release dB/10ms %s\n     onset samples %s'%(db(G),st,' '.join('%.1f'%v for v in db(m[:30])),np.round(up,2))
if __name__=='__main__':
    for k,cfg in enumerate(sys.argv[1:]):
        ps=[p.split('=') for p in cfg.split(',') if p]; msmax_run.run('msmax_p.wav',ps); print(cfg or 'saved state','->',summary('msmax_p.wav'))
