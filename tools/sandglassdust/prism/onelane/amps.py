# Resonator amplitudes of the one-lane design: exciter = EventADSR (gate held, decay time constant TAU0 x 2^(-0.3 oct from 60)) x
# (white noise + IMP), through HPF 0.8 f0 / LPF 6 f0; the partial holds (hold decay) while the key is down. amp so that the mean
# level at the note-off (93.75 ms) is Prism's (law.py's cubic in pitch). G = 10 log10 of the mean square at the note-off of a
# unit Ringz (incl. the filters), as a polynomial in pitch.
import json,numpy as np,pmodel,os
W=os.path.dirname(os.path.abspath(__file__)); L=json.load(open(W+'/prism_law.json')); SR=44100
TAU0=20.0; TAU_OCT=-0.3; IMP=0.65; GATE=0.09375
CL_R=[18.527/17.870,18.655/17.870,19.029/17.870,18.328/17.870,18.421/17.870]; CL_L=[-3.2,-3.0,-10.9,-6.0,-9.6]
RAT=L['ratios']+[L['ratios'][12]*r for r in CL_R]
def tau(p): return TAU0*2**(TAU_OCT*(p-60)/12)
def f0(p): return 440*2**((p-69)/12)*2**(np.polyval(L['cents_poly'],p)/1200)
def rate(k,p): return L['rate1_61']*L['k_partial']**k*L['k_semitone']**(p-61)        # k from 0
def pw(k,p):
    pc=min(max(p,30.0),102.0)
    if k<13: return np.polyval(L['level_poly'][k],pc)
    return np.polyval(L['level_poly'][12],pc)+CL_L[k-13]
def G(k,p):
    g=int(round(GATE*SR)); e=pmodel.envelope(gate_s=10.0,exc=dict(attack=0.01,decay=tau(p),sustain=0.0,release=1.0,peak=1.0),n=g)
    fr=f0(p)*RAT[k]
    if fr>0.45*SR: return None
    S,E=pmodel.expected(fr,L['hold']*rate(k,p),e,IMP)
    filt=dict(hp=0.8,lp=min(6.0,20000.0/f0(p)))
    return 10*np.log10((S+E))          # the exciter filters' gain is computed exactly in the Formula
if __name__=='__main__':
    PG=np.arange(24,109,1.0); out=dict(tau0=TAU0,tau_oct=TAU_OCT,imp=IMP,ratios=RAT,g_poly=[],g_span=[],cl_l=CL_L)
    for k in range(18):
        gs=[(p,G(k,p)) for p in PG]; gs=[(p,g) for p,g in gs if g is not None]
        ps=np.array([a for a,b in gs]); ys=np.array([b for a,b in gs])
        co=np.polyfit((ps-66)/42,ys,6); r=ys-np.polyval(co,(ps-66)/42)
        out['g_poly'].append([float(x) for x in co]); out['g_span'].append((float(ps.min()),float(ps.max())))
        print('partial %2d: G over %d..%d, degree-6 residual max %.3f dB; G(48)=%.1f G(84)=%s'%(k+1,ps.min(),ps.max(),np.abs(r).max(),np.polyval(co,(48-66)/42),'%.1f'%np.polyval(co,(84-66)/42) if ps.max()>=84 else '-'))
    json.dump(out,open(W+'/prism_amp.json','w'),indent=1)
