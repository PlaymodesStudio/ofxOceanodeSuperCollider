# CompensatedSVF settings (Cutp, Res) whose low pass is the same biquad as the plugin's filter (bilinear 2-pole, Q constant),
# as functions of the triangle u = |2 ph - 1| (1 = lowest cutoff), and the fits the graph's math nodes can make
import numpy as np
SR=44100.0
P0,PD,Q=69.747,43.727,2.22       # measured: cutoff pitch = P0 + PD * (1 - u), Q
def target(u,p0=P0,pd=PD,q=Q):
    fc=440*2**((p0+pd*(1-u)-69)/12); w0=2*np.pi*fc/SR; al=np.sin(w0)/(2*q)
    w=2*np.sin(w0/2)/np.sqrt(1+al); wwd=2*al/(1+al); wd=wwd/w
    d=2*wd*(2-w)/(4-w*w-2*w*wd)
    return 69+12*np.log2(w*SR/(2*np.pi)/440), 1-d/2
def fits(p0=P0,pd=PD,q=Q):
    u=np.linspace(0,1,2001); c,r=target(u,p0,pd,q); s=(1-u)**2
    A=np.stack([np.ones_like(u),u,s],1); kc=np.linalg.lstsq(A,c,rcond=None)[0]
    A2=np.stack([np.ones_like(u),s],1); kr=np.linalg.lstsq(A2,r,rcond=None)[0]
    kl=np.polyfit(u,c,1)
    return dict(cut=kc,res=kr,cut_lin=kl[::-1],res_const=r.mean(),
                err=dict(cut=np.abs(A@kc-c).max(),res=np.abs(A2@kr-r).max(),cut_lin=np.abs(np.polyval(kl,u)-c).max(),res_const=np.abs(r-r.mean()).max()),
                ends=(c[0],c[-1],r[0],r[-1]))
if __name__=='__main__':
    f=fits(); print(f)
    for u in (0,0.25,0.5,0.75,1): print(u,target(u))
