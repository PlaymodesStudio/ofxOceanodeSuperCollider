import app,numpy as np,json,sys
from cmpsig import *
t=np.load('fit_tg.npy'); x=np.load('fit_in.npy')
def traj(p,label):
    y=app.run(dict(src='fit_in.npy',gate=False,comp=p,dur=48.0),'chk')['comp'][:,0]
    y=np.r_[np.zeros(34),y][:len(t)]; xx=np.r_[np.zeros(34),x][:len(t)]
    e=lambda v: np.sqrt(np.convolve(v**2,np.ones(44)/44,'same'))
    r1=20*np.log10((e(t)+1e-9)/(e(xx)+1e-9)); r2=20*np.log10((e(y)+1e-9)/(e(xx)+1e-9))
    on=[int((k*0.375)*SR)+34 for k in range(126)]; ex=e(xx); r1[ex<3e-3]=np.nan; r2[ex<3e-3]=np.nan
    print(label,'resid %.2f dB'%resid(y,t),'per-8th level diff',np.round(gaindiff(y,t)[0],2))
    print('   t(ms)  '+' '.join('%5d'%ms for ms in [0,2,5,8,12,20,30,50,80,120,200,300,500,700]))
    print('   ReaComp'+' '.join('%5.1f'%np.nanmedian([r1[o+int(ms*44.1)] for o in on]) for ms in [0,2,5,8,12,20,30,50,80,120,200,300,500,700]))
    print('   CompPro'+' '.join('%5.1f'%np.nanmedian([r2[o+int(ms*44.1)] for o in on]) for ms in [0,2,5,8,12,20,30,50,80,120,200,300,500,700]))
    return y
if __name__=='__main__':
    OLD=dict(Threshold=-24.35,Ratio=6.7,Knee=4.71,Attack=5.3,Release=83.0,Range=60.0,Makeup=8.65,Automakeup=0,Link=1.0,Rms=1.0,Schpf=104.0,Keysource=0,Lookahead=0,Mix=1.0,Rmswindow=25.3,Sclpf=490.0)
    traj(OLD,'today'); traj(json.load(open('compfit.json')),'fitted')
