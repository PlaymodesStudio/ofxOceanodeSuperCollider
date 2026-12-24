# The Prism voice as numbers: per pitch, 18 resonators (frequency Hz, T60 s, amplitude) fitted on tab/s<pitch>.json
import json,os,numpy as np
W=os.path.dirname(os.path.abspath(__file__)); SR=44100
PITCHES=[59,61,62,63,64,66,67,68,69,71,73,74,75,76]
NP=18
# exciter: EventADSR (attack, decay time constant, sustain, release, ms) x (white noise + IMP)
EXC=dict(attack=0.01,decay=25.0,sustain=0.0,release=1.0,peak=1.0); IMP=0.65
KEEP=0.7        # dB
RISE=0.008      # s: Prism's partials reach their key-down level this long after the note-on (half-energy point of its 38 ms exciter burst)
GATE=0.09375
# The exciter's gate is shorter than the note: Prism's exciter envelope is a burst that falls to zero in D1 = 31.5 dB = 37.58 ms
# (control 970), shorter on higher notes (Time Sc. -0.15, control 979: x 2^(-0.3 octaves from note 60), as the manual gives the law).
# The envelope's 25 ms time constant cut at that length puts the burst's energy in time as Prism's linear fall does.
BURST=0.03758; BURST_OCT=-0.3
def burst(p): return BURST*2**(BURST_OCT*(p-60)/12.0)
# exciter filters (existing HPF / LPF SynthDefs: 2nd order Butterworth), cutoffs as multiples of the voice's fundamental; None = no filter
FILT=dict(hp=0.8,lp=6.0)
def filt_gain2(f,f0,filt=None):
    """power gain of the exciter filters at f for a voice whose fundamental is f0 (bilinear Butterworth, as SC's HPF / LPF)"""
    filt=FILT if filt is None else filt; g=1.0; t=lambda x:np.tan(np.pi*min(x,0.499*SR)/SR)
    if filt.get('hp'): g*=1/(1+(t(filt['hp']*f0)/t(f))**4)
    if filt.get('lp'): g*=1/(1+(t(f)/t(filt['lp']*f0))**4)
    return g
# the cluster of partials above the 13th (ratio to partial 13, level against it in dB, decay as a multiple of its decay), measured at pitches 71 and 76
CLUSTER=[(18.527/17.870,-3.2,1.2025),(18.655/17.870,-3.0,1.2025**2),(19.029/17.870,-10.9,1.2025**3),(18.328/17.870,-6.0,1.2025**4),(18.421/17.870,-9.6,1.2025**5)]
def raw(): return {p:json.load(open(W+'/tab/s%d.json'%p)) for p in PITCHES}
def targets():
    """{pitch: [(freq Hz, decay dB/s, power at note-off dB)] x 18}: powers and decays smoothed over the 14 pitches (straight lines in pitch)"""
    T=raw(); ps=np.array(PITCHES,float); out={p:[] for p in PITCHES}
    for k in range(13):
        pw=np.polyfit(ps,[T[p][k]['power_off_db'] for p in PITCHES],1); dc=np.polyfit(ps,np.log([T[p][k]['decay_db_s'] for p in PITCHES]),1)
        for p in PITCHES: out[p].append((T[p][k]['freq'],float(np.exp(np.polyval(dc,p))),float(np.polyval(pw,p))))
    for p in PITCHES:
        f13,d13,p13=out[p][12]
        for r,l,d in CLUSTER: out[p].append((f13*r,d13*d,p13+l))
    return out
def envelope(gate_s=GATE,exc=EXC,n=None):
    """EventADSRKernel sample by sample for one note (gate up gate_s seconds)"""
    n=n or int((gate_s+0.02)*SR); e=np.zeros(n); env=0.0; peak=exc['peak']; target=peak*exc['sustain']; res=peak-target; stage=3; g=int(round(gate_s*SR))
    for i in range(n):
        if i>=g: stage=0
        if stage==0: env=(env+1e-12)*max(0.0,1-1000/(exc['release']*SR))
        elif stage==1: res=(res+1e-12)*max(0.0,1-1000/(exc['decay']*SR)); env=target+res
        elif stage==3:
            env+=1000/(exc['attack']*SR)*peak
            if env>peak: env=peak; stage=1
        e[i]=env
    return e
def expected(freq,decay_db_s,e,imp=IMP,sigma2=1/3.0):
    """mean square amplitude at the note-off of a unit Ringz driven by e x (white noise + imp): random part, coherent part"""
    g=int(round(GATE*SR)); n=np.arange(len(e)); R=10**(-decay_db_s/(20*SR)); w=R**(g-n)        # amplitude weights (growing after the note-off: the exciter's short release)
    S=sigma2*np.sum((e*w)**2); E=np.abs(np.sum(e*w*np.exp(-2j*np.pi*freq*n/SR)))**2*imp**2
    return S,E
# Voices of the graph: one per pitch, plus pitch 73 a second time for when it is the 7th note of a run.
# Prism has 6 voices: the 7th and 8th note of a run take the voices of the 1st and 2nd, still ringing (0.5625 s old); the
# taken voice's resonators are not cleared, so the new note starts with what was left in them and comes out louder.
# BOOST: dB on partials 1..4 of those notes (r_steal2.py, 96 runs of each kind; steal_fit.py brings the model's runs onto Prism's).
VOICES=[(p,'') for p in PITCHES]+[(73,'s')]
BOOST={(75,''):[4.2,2.9,1.5,1.2],(76,''):[1.8,2.3,0.9,0.3],(73,'s'):[4.1,1.9,1.7,1.6],(74,''):[3.7,2.2,0.4,0.9]}
try: BOOST={(int(k.split(',')[0]),k.split(',')[1]):v for k,v in json.load(open(W+'/boost.json')).items()}
except Exception: pass
def energy(freq,decay_db_s,e,imp=IMP,sigma2=1/3.0):
    """energy (integral of the mean square amplitude, s) of a unit Ringz driven by e x (white noise + imp), and Prism's for a partial
    of unit amplitude at the note-off: level held from RISE to the note-off, then the release decay"""
    n=len(e); R2=10**(-decay_db_s/(10*SR)); R=np.sqrt(R2); S=0.0; C=0j; rot=np.exp(-2j*np.pi*freq/SR); tot=0.0
    for i in range(n):
        S=S*R2+sigma2*e[i]**2; C=C*R*rot+imp*e[i]; tot+=S+abs(C)**2
    tot+= (S+abs(C)**2)*R2/(1-R2)                       # the free decay after the envelope's end
    return tot/SR, (GATE-RISE)+10/(np.log(10)*decay_db_s)
def table(imp=IMP,exc=EXC,corr=None,boost=None,filt=None):
    """[dict(pitch, role, freq[18], t60[18], amp[18], ...)] in voice order"""
    tg=targets(); out=[]; boost=BOOST if boost is None else boost
    for (p,role) in VOICES:
        e=envelope(gate_s=burst(p),exc=exc,n=int((GATE+0.02)*SR))
        fr=[];t60=[];amp=[];coh=[];offs=[]; b=boost.get((p,role),[])
        for k,(f,d,pw) in enumerate(tg[p]):
            S,E=expected(f,d,e,imp); em,ep=energy(f,d,e,imp)
            # The resonator decays at the release rate from the start, Prism's holds its level while the key is down (94 ms).
            # Level at the note-off = Prism's (so the ring is exact) for the partials whose energy over the note then comes out
            # within KEEP dB of Prism's (partials 1..6); the faster ones are set KEEP dB above equal energy (lower at the note-off).
            B=-10*np.log10((S+E)*ep/em); off=-max(0.0,B-KEEP)
            a=np.sqrt(10**((pw+off)/10)/((S+E)*filt_gain2(f,tg[p][0][0],filt)))
            if k<len(b): a*=10**(b[k]/20)
            fr.append(f); t60.append(60/d); amp.append(float(a)); coh.append(float(E/(S+E))); offs.append(float(off))
        out.append(dict(pitch=p,role=role,burst=burst(p),f0=tg[p][0][0],freq=fr,t60=t60,amp=amp,coherent=coh,target_db=[x[2] for x in tg[p]],decay_db_s=[x[1] for x in tg[p]],boost_db=list(b),noteoff_db=offs))
    return out
if __name__=='__main__':
    t=table()
    for v in t[:2]+t[-1:]: print(v['pitch'],v['role'],'amp',np.round(v['amp'],5))
    print('max amp',max(max(v['amp']) for v in t))
