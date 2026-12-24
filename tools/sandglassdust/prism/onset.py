# Mean power envelope of partials through the onset, Prism against the model (single strikes, 48 each)
import sys
from fitpart import *
import pmodel
ts=[0.0,0.005,0.01,0.015,0.02,0.03,0.04,0.05,0.06,0.07,0.08,0.09,0.10,0.11,0.12,0.14,0.16,0.2]
def env(p,tag,h,bw=None):
    tg=pmodel.targets()[p]; f=tg[h-1][0]; bw=bw or min(120.0,0.35*tg[0][0])
    Z=dem(load(p,tag),f,bw,T=0.4); return 10*np.log10((np.abs(Z)**2).mean(0)+1e-30)
if __name__=='__main__':
    for p in [int(x) for x in sys.argv[1:]] or (59,66,76):
        for h in (1,2,5):
            a=env(p,'s',h); b=env(p,'m',h)
            print('pitch %d partial %d  t ms : '%(p,h)+' '.join('%5d'%(t*1000) for t in ts))
            print('            Prism       : '+' '.join('%5.1f'%a[int(t*SR)] for t in ts))
            print('            model-Prism : '+' '.join('%+5.1f'%(b[int(t*SR)]-a[int(t*SR)]) for t in ts))
