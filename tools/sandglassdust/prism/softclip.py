# Prism's output soft clipper, measured: the same events (same noise) with the mixer's Sum at its saved value and 14.3 dB lower (control 1003), reverb off
from plib import *
import state
from r_runs import runs,render,L0,RP
if __name__=='__main__':
    lo=state.write(W+'/presets/dry_low.vstpreset',{788:0.0,1003:0.39})
    ev=runs('A',6)+[(t+4.0,d,p) for t,d,p in runs('B',6)]
    a=render(ev,W+'/nrt/sc_hi.wav',(L0+6*RP)/SR,W+'/presets/dry.vstpreset')[:,0]; b=render(ev,W+'/nrt/sc_lo.wav',(L0+6*RP)/SR,lo)[:,0]
    # gain between them where the signal is small (linear range)
    m=(np.abs(a)<0.05)&(np.abs(a)>1e-3); g=(a[m]*b[m]).sum()/(b[m]**2).sum(); x=b*g
    print('gain of the low render to the saved one in the linear range: %.4f (%.2f dB); residual there %.1f dB'%(g,20*np.log10(g),10*np.log10(((a[m]-x[m])**2).sum()/(a[m]**2).sum())))
    print('peak in %.3f out %.3f'%(np.abs(x).max(),np.abs(a).max()))
    edges=np.arange(0,np.abs(x).max()+0.05,0.05); curve=[]
    for lo_,hi_ in zip(edges[:-1],edges[1:]):
        k=(np.abs(x)>=lo_)&(np.abs(x)<hi_)
        if k.sum()>20: curve.append((float(np.abs(x[k]).mean()),float(np.abs(a[k]).mean()),int(k.sum()),float(np.std(np.abs(a[k])-np.abs(x[k])))))
    for c in curve: print('  in %.3f  out %.3f  (%.2f dB)  n %d  spread %.4f'%(c[0],c[1],20*np.log10(c[1]/c[0]),c[2],c[3]))
    # sign symmetry
    for s in (1,-1):
        k=(s*x>0.6); print('  sign',s,'in>0.6: mean in %.3f out %.3f'%(np.abs(x[k]).mean() if k.sum() else 0,np.abs(a[k]).mean() if k.sum() else 0))
    np.save(W+'/nrt/sc_xy.npy',np.stack([x,a]))
    # the law the graph uses: y = c - 4/27 c^3, c = x limited to +-1.5
    c=np.clip(x,-1.5,1.5); y=c-(4/27)*c**3; m=np.abs(x)>0.02
    print('cubic law against the measured curve: residual %.1f dB over the samples with |in| > 0.02 (n = %d), largest error %.4f'%(10*np.log10(((y[m]-a[m])**2).sum()/(a[m]**2).sum()),m.sum(),np.abs(y-a).max()))
