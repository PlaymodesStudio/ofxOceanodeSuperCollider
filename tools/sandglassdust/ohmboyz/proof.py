# All the comparisons of REPORT.md: plugin renders (ob.py) against the graph (graph.py), same input files.
# usage: proof.py [A|B] [nolim]     (plugin renders o_*.wav must exist: see README in this folder)
import sys,os,numpy as np
import ob,graph,compare,loop,fwd
from wavio import read
SR=44100
mode=sys.argv[1] if len(sys.argv)>1 else 'B'; lim='nolim' not in sys.argv
tag='g%s%s'%(mode,'' if lim else 'n')
def P(**kw): return graph.params(mode=mode,lim=lim,**kw)
def gr(sig,name,dry,**kw):
    out='%s_%s.wav'%(tag,name)
    graph.run('p_%s.wav'%sig,out,P(**kw),dry=dry); return graph.load(out)
db=lambda p: 10*np.log10(p+1e-30)
print('=== graph %s, limiter %s ==='%(mode,'on' if lim else 'off'))
# 1. single echo (feedback 0), pink noise
print('\n1. single echo (Feedback 0), pink noise -26 dBFS rms, wet only'); compare.report(gr('noise','noise_fb0',False,fb=0.0),compare.plugin_wet('noise','fb0'),'wet, feedback 0')
# 1b. the echo's filter and pan over time (impulse train, feedback 0)
y=gr('fwdL','fwdL',True,fb=0.0); 
def trajsum(y,shift):
    import traj,fit
    n=len(y); d=int(round(fwd.D*SR))+shift; out=[]
    m=0
    while m*fwd.P+d+fwd.P<n:
        if m%20==0 and (m*fwd.P+d)/SR>2.0:
            a=m*fwd.P+d-int(0.0115*SR); seg=y[a:a+int(0.0465*SR)]; w=np.ones(len(seg)); k=64; w[:k]=np.sin(np.linspace(0,np.pi/2,k))**2; w[-k:]=w[:k][::-1]
            H=np.fft.rfft(seg*w[:,None],fwd.NF,axis=0).T/0.5; lo=(fwd.F>40)&(fwd.F<90); gL=np.abs(H[0,lo]).mean(); gR=np.abs(H[1,lo]).mean()
            Hm=H[0]+H[1]; a_=np.abs(Hm)/np.abs(Hm[lo]).mean(); fc,Q,e=fit.fitmag(a_); out.append(((m*fwd.P+d)/SR,fc,Q,gL,gR))
        m+=1
    return np.array(out)
tp=trajsum(ob.load('o_fwdL.wav'),0); tg=trajsum(y,-4)
k=min(len(tp),len(tg)); tp=tp[:k]; tg=tg[:k]
print('1b. echo of an impulse every second, 2..63 s (plugin | graph): cutoff of the fitted 2-pole low pass, Q, wet gain L+R, pan (R-L)/(R+L)')
for i in range(0,k,6): print('   t %5.1f s  fc %7.1f | %7.1f Hz   Q %.3f | %.3f   gain %.4f | %.4f   pan %+.3f | %+.3f'%(tp[i,0],tp[i,1],tg[i,1],tp[i,2],tg[i,2],tp[i,3]+tp[i,4],tg[i,3]+tg[i,4],(tp[i,4]-tp[i,3])/(tp[i,3]+tp[i,4]),(tg[i,4]-tg[i,3])/(tg[i,3]+tg[i,4])))
print('   over all %d echoes: cutoff ratio graph/plugin mean %+.2f cents (sd %.2f, worst %.1f); Q diff mean %+.4f (worst %.3f); gain diff %+.3f dB (worst %.3f); pan diff worst %.4f'%(k,1200*np.log2(tg[:,1]/tp[:,1]).mean(),1200*np.log2(tg[:,1]/tp[:,1]).std(),1200*np.abs(np.log2(tg[:,1]/tp[:,1])).max(),(tg[:,2]-tp[:,2]).mean(),np.abs(tg[:,2]-tp[:,2]).max(),20*np.log10((tg[:,3]+tg[:,4])/(tp[:,3]+tp[:,4])).mean(),np.abs(20*np.log10((tg[:,3]+tg[:,4])/(tp[:,3]+tp[:,4]))).max(),np.abs((tg[:,4]-tg[:,3])/(tg[:,3]+tg[:,4])-(tp[:,4]-tp[:,3])/(tp[:,3]+tp[:,4])).max()))
# 2. echo times and feedback per repeat (impulses every 1.125 delays)
print('\n2. impulses every 1.125 delay times: level of echo n (L+R, 50..110 Hz) and gain from the echo before, plugin | graph')
kk=np.arange(0,SR*64,loop.P); yp=ob.load('o_loop.wav'); yg=gr('loop','loop',True)
Tp=loop.table(yp,kk,off=-30); Tg=loop.table(yg,kk,off=-34)
rows=[]
for (m,n),(t,g) in sorted(Tp.items(),key=lambda kv:kv[1][0]):
    if (m,n) in Tg and (m,n-1) in Tp and n<=8 and t>6: rows.append((n,20*np.log10(g.sum()/Tp[(m,n-1)][1].sum()),20*np.log10(Tg[(m,n)][1].sum()/Tg[(m,n-1)][1].sum()),20*np.log10(Tg[(m,n)][1].sum()/g.sum())))
rows=np.array(rows)
for n in range(2,9):
    r=rows[rows[:,0]==n]; print('   echo %d: gain from echo %d  plugin %.3f dB (sd %.3f) | graph %.3f dB (sd %.3f);  level graph - plugin %+.3f dB (worst %.3f)'%(n,n-1,r[:,1].mean(),r[:,1].std(),r[:,2].mean(),r[:,2].std(),r[:,3].mean(),np.abs(r[:,3]).max()))
def arrival(y,off):       # arrival of echo 1 and 2 of one impulse (the one at ~20 s): position of the envelope's centre of energy
    m=32; out=[]
    for n in (1,2,3):
        a=int(round(kk[m]+off+n*loop.D))-200; seg=y[a:a+1200].sum(1); out.append(a+ (np.arange(1200)*seg**2).sum()/(seg**2).sum()-kk[m]-off)
    return out
ap=arrival(yp,-30); ag=arrival(yg,-34); print('   energy centre of echoes 1,2,3 of the impulse at %.2f s, samples after the dry impulse: plugin %s | graph %s'%(kk[32]/SR,np.round(ap,2),np.round(ag,2)))
d=ob.load('o_loop_dry.wav'); x,_=read('p_loop.wav'); n=min(len(yp),len(yg),len(d),len(x)-34); compare.report(yg[:n]-x[34:34+n],yp[:n]-d[:n],'impulses, wet',t0=6.0)
# 3. full state: noise, bursts
print('\n3. full state, wet only (dry removed on both sides) and whole output')
for sig in ('noise','bursts'):
    g_=gr(sig,sig,True); x,_=read('p_%s.wav'%sig); pw=compare.plugin_wet(sig,'full'); n=min(len(g_),len(pw),len(x)-34)
    compare.report(g_[:n]-x[34:34+n],pw,'%s wet'%sig); compare.report(g_,ob.load('o_%s_full.wav'%sig),'%s whole output'%sig,quiet=False)
# 4. levels: sine bursts 110 Hz rising in level (wet limiter)
print('\n4. 110 Hz bursts, L = R, sum of the two = amp: wet of the burst\'s echo (L+R)/0.446, steady part: peak / amp, plugin | graph')
for kind,fb in (('fb0',0.0),('full',None)):
    g_=gr('sat','sat_'+kind,False,**({'fb':fb} if fb is not None else {})); d=ob.load('o_sat_dry.wav'); yp=ob.load('o_sat_%s.wav'%kind); n=min(len(g_),len(d),len(yp)); wp=(yp[:n]-d[:n]).sum(1)/0.446; wg=np.roll(g_[:n].sum(1),4)/0.446
    line=[]
    for k_,a in enumerate([0.05,0.1,0.25,0.5,0.75,1.0,1.25,1.5,2.0,3.0]):
        s=int((21.0+0.7*k_)*SR)-34+4+24806+int(0.1*SR); q=slice(s,s+int(0.15*SR)); line.append('%.2f: %.3f|%.3f'%(a,np.abs(wp[q]).max()/a,np.abs(wg[q]).max()/a))
    print('   %-4s '%kind+'  '.join(line)); s=slice(int(20.5*SR),int(29*SR)); print('        residual over the bursts (wet): %.1f dB'%db(((wg[s]-wp[s])**2).sum()/(wp[s]**2).sum()))
# 5. the real material
print('\n5. the track\'s instrument (Reaktor Prism, the track\'s notes, project 60..216 s) through both')
g_=gr('prism','prism',True); x,_=read('p_prism.wav'); pw=compare.plugin_wet('prism','full'); pt=ob.load('o_prism_full.wav'); n=min(len(g_),len(pw),len(x)-34); gw=g_[:n]-x[34:34+n]
# only where there is sound: the phrases (project 75, 87, 123, 135, 147, 159 s) and 12 s after each
compare.report(gw,pw,'prism wet',t0=14.0,seg=12.0); compare.report(g_,pt,'prism whole output',t0=14.0,seg=12.0)
a=np.roll(gw,4,axis=0); b=pw[:n]; at=np.roll(g_[:n],4,axis=0); bt=pt[:n]
for t0 in (15,27,63,75,87,99):
    q=slice(int(t0*SR),int((t0+8)*SR)); print('   phrase at %3d s, 8 s: wet residual %.1f dB, whole output %.1f dB; wet level graph - plugin L %+.2f R %+.2f dB; peak plugin %.3f graph %.3f'%(60+t0,db(((a[q]-b[q])**2).sum()/(b[q]**2).sum()),db(((at[q]-bt[q])**2).sum()/(bt[q]**2).sum()),*(db((a[q]**2).sum(0))-db((b[q]**2).sum(0))),np.abs(bt[q]).max(),np.abs(at[q]).max()))
# 6. tail
q=slice(int(40*SR),int(60*SR)); print('\n6. tail of the phrase at 87 s, seconds 100..120 of the project: plugin rms %.1f dBFS, graph %.1f dBFS; last non-zero sample of the plugin\'s wet before 120 s: %.2f s'%(db((bt[q]**2).mean()),db((at[q]**2).mean()),60+np.where(np.abs(b[:int(60*SR)]).max(1)>0)[0][-1]/SR))
