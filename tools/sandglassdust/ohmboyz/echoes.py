import sys,numpy as np
from ob import *
def echoes(path,thr=1e-5,n=60):
    y=load(path); print(path,y.shape, 'peak',np.abs(y).max(0))
    w=220; e=np.sqrt((y[:len(y)//w*w].reshape(-1,w,2)**2).mean(1))
    act=np.where(e.max(1)>thr)[0]; groups=[]
    for i in act:
        if groups and i-groups[-1][1]<=4: groups[-1][1]=i
        else: groups.append([i,i])
    for a,b in groups[:n]:
        seg=y[a*w:(b+1)*w]; pk=np.abs(seg).argmax(0)
        print('t %.4f..%.4f  peakL %.5f @%.5f  peakR %.5f @%.5f  energy dB %s'%(a*w/SR,(b+1)*w/SR,np.abs(seg[:,0]).max(),(a*w+pk[0])/SR,np.abs(seg[:,1]).max(),(a*w+pk[1])/SR,np.round(10*np.log10((seg**2).sum(0)+1e-20),1)))
if __name__=='__main__': echoes(sys.argv[1])
