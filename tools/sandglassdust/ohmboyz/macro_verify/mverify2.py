import numpy as np,sys
sys.argv=['x','--skip']
exec(open('mverify.py').read().split("# single echoes: the filter's cutoff over time")[0].replace("print(","(lambda *a,**k: None)("))
# open-filter echo 1 response (same Time: same fractional delay, same interpolation)
yf=graph.load(FX+'/../ohm/m_ch_imp3.wav')
F=np.fft.rfftfreq(8192,1/SR)
def resp(y,te):
    a=int(round(te*SR))-int(0.0115*SR); seg=(y[:,0]+y[:,1])[a:a+int(0.0465*SR)]
    w=np.ones(len(seg)); k=64; w[:k]=np.sin(np.linspace(0,np.pi/2,k))**2; w[-k:]=w[:k][::-1]
    H=np.abs(np.fft.rfft(seg*w,8192)); return H/H[(F>40)&(F<90)].mean()
Ho=np.mean([resp(yf,1.0+3.0*m+dms/1000.0-33.67/SR) for m in range(2,10)],0)
for f in (1000,4000,8000,11000,15000): print('open echo: %5d Hz %.2f dB'%(f,20*np.log10(Ho[np.argmin(abs(F-f))])))
exec("def fitq"+open('mverify.py').read().split("def fitq")[1].split("def u_at")[0].replace('(F<12000)','(F<FMAX)'))
exec("def u_at"+open('mverify.py').read().split("def u_at")[1].split("out=[]")[0])
y=graph.load(FX+'/../ohm/m_ch_imp1.wav')
for FMAX in (4000.0,2500.0):
  out=[]
  for m in range(4,130,3):
    ti=1.0+0.25*m; te=ti+dms/1000.0-33.67/SR
    H=resp(y,te); u=u_at(te+33.67/SR+LEAD); exp_fc=CH['lo']*(CH['hi']/CH['lo'])**(1-u)
    fc,Q,e=fitq(H,exp_fc); out.append((te,exp_fc,fc,Q,e))
  o=np.array(out); cents=1200*np.log2(o[:,2]/o[:,1])
  print('fit 40..%d Hz: '%FMAX+'single echoes / open echo: cutoff vs expected mean %+.1f cents (sd %.1f, worst %.1f); Q %.3f (sd %.3f); fit rms %.2f dB; range %.0f..%.0f Hz'%(cents.mean(),cents.std(),np.abs(cents).max(),o[:,3].mean(),o[:,3].std(),o[:,4].mean(),o[:,2].min(),o[:,2].max()))
