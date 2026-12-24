from an import *
def demod(x,f,bw=40.0):
    """complex envelope of the component at f (Hz); low-pass = 3 cascaded moving averages (first null at bw), by running sums"""
    n=np.arange(len(x)); y=x*np.exp(-2j*np.pi*f*n/SR); L=int(SR/bw)
    for _ in range(3):
        c=np.concatenate([[0],np.cumsum(y)]); h=L//2
        hi=np.minimum(np.arange(len(y))+L-h,len(y)); lo=np.maximum(np.arange(len(y))-h,0)
        y=(c[hi]-c[lo])/L
    return 2*y
def strikes(x,period,n,pre=0.05):
    k=int(period*SR); return [x[max(0,i*k-int(pre*SR)):(i+1)*k-int(pre*SR)] for i in range(n)]
if __name__=='__main__':
    import sys
    name=sys.argv[1]; p=int(sys.argv[2]); f0=440*2**((p-69)/12); x=ld(name)[:,0]
    x=np.concatenate([np.zeros(int(0.05*SR)),x])
    S=[x[i*8*SR:(i+1)*8*SR] for i in range(24)]
    ts=[0.02,0.04,0.06,0.08,0.10,0.12,0.15,0.2,0.3,0.4,0.6,0.8,1.0,1.5,2.0,2.5,3.0,4.0]
    for h,fr in ((1,f0),(2,2*f0),(3,3*f0),(4,4*f0)):
        E=np.array([np.abs(demod(s[:int(5*SR)],fr)) for s in S])
        mp=10*np.log10((E**2).mean(0)+1e-20)
        print('partial',h,'mean power dB at t-0.05:',' '.join('%.2f:%.1f'%(t-0.05,mp[int(t*SR)]) for t in ts))
        if h==1:
            for i in (0,1,2,3): print('   strike',i,' '.join('%.1f'%(20*np.log10(E[i][int(t*SR)]+1e-12)) for t in ts))
            # instantaneous frequency stability of strike 0 in the tail
            z=demod(S[1][:int(5*SR)],fr); ph=np.unwrap(np.angle(z)); 
            for a,b in ((0.2,0.5),(0.5,1.0),(1.0,2.0),(2.0,3.0)):
                i0,i1=int((a+0.05)*SR),int((b+0.05)*SR); print('   freq offset Hz over %.1f-%.1f: %.3f'%(a,b,(ph[i1]-ph[i0])/(2*np.pi*(b-a))))
