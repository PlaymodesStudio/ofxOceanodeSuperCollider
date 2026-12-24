from an import *
def est_ir(d,w,L,eps=1e-4):
    """IR (length L) such that w ~ d * ir : regularized spectral division over the whole render"""
    N=1<<int(np.ceil(np.log2(len(d)+L))); D=np.fft.rfft(d,N); Wf=np.fft.rfft(w,N)
    P=np.abs(D)**2; H=Wf*np.conj(D)/(P+eps*P.max()); h=np.fft.irfft(H,N); return h[:L]
def conv(d,h):
    N=1<<int(np.ceil(np.log2(len(d)+len(h)))); return np.fft.irfft(np.fft.rfft(d,N)*np.fft.rfft(h,N),N)[:len(d)]
def resdb(y,r): n=min(len(y),len(r)); return 10*np.log10(((y[:n]-r[:n])**2).sum()/(r[:n]**2).sum())
if __name__=='__main__':
    dA=ld('revA_dry')[:,0]; sA=ld('revA_sav'); wA=ld('revA_wet')
    dR=ld('revR_dry')[:,0]; sR=ld('revR_sav'); wR=ld('revR_wet')
    for ch in (0,1):
        M=np.stack([dA,wA[:,ch]],1); co,_,_,_=np.linalg.lstsq(M,sA[:,ch],rcond=None)
        print('ch',ch,'saved = %.5f dry + %.5f wet, resid %.1f dB'%(co[0],co[1],resdb(M@co,sA[:,ch])))
    for eps in (1e-3,1e-4,1e-5,1e-6):
        for L in (int(3*SR),int(6*SR)):
            out=[]
            for ch in (0,1):
                h=est_ir(dA,sA[:,ch],L,eps)
                out.append('fit %.1f  run %.1f'%(resdb(conv(dA,h),sA[:,ch]),resdb(conv(dR,h),sR[:,ch])))
            print('eps',eps,'L',L/SR,' | '.join(out))
