# OHMBOYZ macro: its Formula (real evaluator, ../fx/fe) feeds the same nodes as the track; renders: defaults against the track's
# values, and changed Time / Feedback / Cutoff / Resonance / LFO Beats against what they should give.
import sys,os,json,subprocess,numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import graph,wf
from fit import rbj_lp
from scg import SR,LEAD,BPM
FX='/private/tmp/claude-501/s/082639364471/scratchpad/macros/fx'
MM='/Users/santiagovilanova/Documents/OF/of_playmodes/openFrameworks/addons/ofxOceanodeSuperCollider/tools/sandglassdust/macros'
sys.path.insert(0,MM); import make_macros as MK
open(FX+'/ohm_macro.f','w').write(MK.OHM_FORMULA)
LO=440*2**((69.98575-69)/12); HI=440*2**((69.98575+43.597-69)/12)
DEF=dict(bpm=80.0,time=0.75,lo=LO,hi=HI,q=2.18325,wet=0.446,pan=0.5041,panbeats=12.0,block=64.0,sr=44100.0,fb=0.499,lfo=32.02856688318077)
ORDER=['bpm','time','lo','hi','q','wet','pan','panbeats','block','sr']
def formula(s):
    inp=''.join('i%d %r\n'%(k+1,float(s[n])) for k,n in enumerate(ORDER))
    r=subprocess.run([FX+'/fe',FX+'/ohm_macro.f'],input=inp,capture_output=True,text=True); o=json.loads(r.stdout)['outputs']
    return {v['label']:v['v'][0] for v in o.values()}
def P_macro(**kw):
    s=dict(DEF); s.update(kw); f=formula(s); ref=graph.params(mode='B')
    P=dict(ref); P['fb']=s['fb']; P['predelay']=f['predelay']; P['time']=f['looptime']
    P['phasor']=dict(ref['phasor'],beats=s['lfo'])
    P['cut']=(f['cutmax'],f['cutmin']); P['cutcorr']=f['corrmax']; P['res']=(f['resmin'],f['resmax'])
    P['pan']=dict(ref['pan'],hz=f['panhz'],min=f['panmin'],max=f['panmax'])
    return P,s,f
def run(sig,P,name,dry=False):
    out=FX+'/../ohm/m_%s.wav'%name; graph.run(sig,out,P,dry=dry); return graph.load(out)
def db(p): return 10*np.log10(p+1e-30)
if not os.path.exists('p_noise.wav'):
    import sigs; sigs.noise(); 
def impulses(path,period,dur,amp=0.5,first=1.0):
    n=int(dur*SR); x=np.random.default_rng(4).standard_normal((n,2))*1e-9; t=first
    while t<dur-0.5: x[int(round(t*SR)),:]=amp/2; t+=period
    wf.write(path,x)
# ---- 1. defaults: the macro's values against the track's
P0=graph.params(mode='B'); Pm,s,f=P_macro()
print('1. defaults: formula vs track values')
print('   predelay %.9f | %.9f ms, loop delay %.6f | %.6f ms'%(Pm['predelay'],P0['predelay'],Pm['time'],P0['time']))
print('   Cutp a,b,c: %s | %s'%(np.round([Pm['cut'][1],Pm['cut'][0]-Pm['cut'][1],Pm['cutcorr']],6),np.round([P0['cut'][1],P0['cut'][0]-P0['cut'][1],P0['cutcorr']],6)))
print('   Res e,f: %s | %s;  pan hz/min/max %s | %s'%(np.round(Pm['res'],7),np.round(P0['res'],7),np.round([Pm['pan']['hz'],Pm['pan']['min'],Pm['pan']['max']],8),np.round([P0['pan']['hz'],P0['pan']['min'],P0['pan']['max']],8)))
for sig in (() if '--skip' in sys.argv else ('noise',)):
    a=run('p_%s.wav'%sig,Pm,'def_'+sig); b=run('p_%s.wav'%sig,P0,'trk_'+sig); n=min(len(a),len(b)); q=slice(int(2*SR),n)
    print('   %s through both (wet only, 2..64 s): residual %.1f dB of the echo, peak difference %.2e'%(sig,db(((a[q]-b[q])**2).sum()/(b[q]**2).sum()),np.abs(a[q]-b[q]).max()))
# ---- 2. changed settings
CH=dict(time=0.5,fb=0.7,lo=300.0,hi=3000.0,q=1.5,lfo=16.0)
Pc,sc_,fc_=P_macro(**CH)
dms=CH['time']*60000/80.0
print('\n2. changed: Time 0.5 beat (%.1f ms at 80 BPM), Feedback 0.7, Cutoff 300..3000 Hz, Resonance (Q) 1.5, LFO Beats 16'%dms)
print('   formula: predelay %.4f ms, loop delay %.4f ms, Cutp a,b,c %s, Res e,f %s'%(fc_['predelay'],fc_['looptime'],np.round([fc_['cutmin'],fc_['cutmax']-fc_['cutmin'],fc_['corrmax']],4),np.round([fc_['resmin'],fc_['resmax']],5)))
impulses('p_imp3.wav',3.0,40.0)
Pf,_,_=P_macro(time=0.5,fb=0.7,lo=19000.0,hi=19000.0,q=0.7071,lfo=16.0)
y=run('p_imp3.wav',Pf,'ch_imp3')
print('   (echo times and feedback measured with the filter held open: Cutoff 19 kHz, Q 0.707)')
x=np.zeros(1)
D=dms*SR/1000; rows=[]
for m in range(2,12):
    t0=1.0+3.0*m; k0=int(round(t0*SR)); seg=y[:,0]+y[:,1]
    cen=[];lv=[]
    for e in (1,2,3,4):
        a=int(round(k0+e*D))-300; w=seg[a:a+1500]
        cen.append(a+(np.arange(len(w))*w**2).sum()/(w**2).sum()-k0)
        W=np.abs(np.fft.rfft(w,8192)); F=np.fft.rfftfreq(8192,1/SR); lv.append(W[(F>40)&(F<110)].mean())
    rows.append(cen+[20*np.log10(lv[1]/lv[0]),20*np.log10(lv[2]/lv[1]),20*np.log10(lv[3]/lv[2])])
r=np.array(rows)
print('   echo arrival (energy centre, samples after the impulse), echoes 1..4: %s  expected %s'%(np.round(r[:,:4].mean(0),2),np.round([D*e for e in (1,2,3,4)],2)))
print('   gain from one echo to the next (40..110 Hz): %s dB  expected %.3f dB (20 log10 0.7)  (sd %s)'%(np.round(r[:,4:].mean(0),3),20*np.log10(0.7),np.round(r[:,4:].std(0),3)))
# single echoes: the filter's cutoff over time
Pc0=dict(Pc); Pc0['fb']=0.0
impulses('p_imp1.wav',0.25,34.0)
y=run('p_imp1.wav',Pc0,'ch_imp1')
F=np.fft.rfftfreq(8192,1/SR)
def fitq(a,fc0):
    m=(F>40)&(F<12000); d=20*np.log10(a[m]+1e-12); best=(1e9,0,0)
    for fc in np.geomspace(fc0*0.7,fc0*1.4,71):
        for Q in np.linspace(0.6,3.0,49):
            e=np.mean((d-20*np.log10(np.abs(rbj_lp(F[m],fc,Q))))**2); 
            if e<best[0]: best=(e,fc,Q)
    e,fc,Q=best
    for it in range(3):
        for fc2 in np.linspace(fc*0.985,fc*1.015,31):
            for Q2 in np.linspace(Q-0.04,Q+0.04,17):
                e2=np.mean((d-20*np.log10(np.abs(rbj_lp(F[m],fc2,Q2))))**2)
                if e2<best[0]: best=(e2,fc2,Q2)
        e,fc,Q=best
    return fc,Q,np.sqrt(e)
def u_at(t):     # the graph's triangle at render time t (timeline beat 0 at LEAD, Phasor synced, phoff)
    beat=(t-LEAD)*BPM/60.0; B=CH['lfo']; ph=(beat/B)%1.0; r=(-1+2*ph+Pc['phasor']['phoff']+1)%2-1; return abs(r)
out=[]
for m in range(4,130,3):
    ti=1.0+0.25*m; te=ti+dms/1000.0; a=int(round(te*SR))-int(0.0115*SR); seg=(y[:,0]+y[:,1])[a:a+int(0.0465*SR)]
    w=np.ones(len(seg)); k=64; w[:k]=np.sin(np.linspace(0,np.pi/2,k))**2; w[-k:]=w[:k][::-1]
    H=np.abs(np.fft.rfft(seg*w,8192)); H/=H[(F>40)&(F<90)].mean()
    u=u_at(te+LEAD+0.0); exp_fc=CH['lo']*(CH['hi']/CH['lo'])**(1-u)
    fc,Q,e=fitq(H,exp_fc); out.append((te,exp_fc,fc,Q,e))
o=np.array(out); cents=1200*np.log2(o[:,2]/o[:,1])
print('   single echoes 2..33 s: fitted cutoff / expected: mean %+.1f cents, sd %.1f, worst %.1f; fitted Q mean %.3f (sd %.3f), expected 1.5; fit rms %.2f dB'%(cents.mean(),cents.std(),np.abs(cents).max(),o[:,3].mean(),o[:,3].std(),o[:,4].mean()))
print('   lowest / highest fitted cutoff %.0f / %.0f Hz (expected 300 / 3000); per echo (t, expected, fitted):'%(o[:,2].min(),o[:,2].max()))
for i in range(0,len(o),6): print('     t %5.2f s  %7.1f  %7.1f Hz  Q %.3f'%(o[i,0],o[i,1],o[i,2],o[i,3]))
