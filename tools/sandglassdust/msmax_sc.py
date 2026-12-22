# Renders msmax_in.wav through the MSMax SynthDef offline -> msmax_sc.wav, and compares it with Reaktor's render (msmax_rk.wav).
import sys,os,json,numpy as np
from nrtlib import *
from msmax_an import *
def run(out='msmax_sc.wav',params=None,defp=None):
    sc=Score(); loaddefs(sc)
    sc.add(0.0,'/d_recv',open(defp or HERE+'/nrt/msmax_out/MSMax/MSMax2.scsyndef','rb').read())
    x,_=read(HERE+'/msmax_in.wav'); dur=len(x)/SR
    sc.add(0.0,'/b_allocRead',0,HERE+'/msmax_in.wav',0,0)
    sc.add(0.0,'/s_new','MSMax2',1000,1,0,'in',16,'out',0)
    for k,v in (params or {}).items(): sc.add(0.0,'/n_setn',1000,k,2,float(v),float(v))
    sc.add(LEAD,'/s_new','sgdPlay2',900,0,0,'out',16,'buf',0)
    r=sc.render(HERE+'/'+out,dur+LEAD+0.5,nch=2)
    bad=[l for l in r.stdout.split('\n') if 'FAIL' in l or 'rror' in l]
    if bad: print(bad[:5])
def compare(a='msmax_rk.wav',b='msmax_sc.wav',offa=22017,offb=22016):
    x,_=read(HERE+'/msmax_in.wav'); sec=json.load(open(HERE+'/msmax_sec.json')); ya,_=read(HERE+'/'+a); yb,_=read(HERE+'/'+b); ya=ya[offa:]; yb=yb[offb:]
    print('%-11s %9s %9s %9s %10s %10s'%('section','rk rms','sc rms','diff dB','null dB','sc peak'))
    for n,t,d,info in sec:
        i=int(t*SR); m=int(d*SR); p=ya[i:i+m]; q=yb[i:i+m]; e=db(rms(p.ravel())); 
        print('%-11s %9.2f %9.2f %9.3f %10.1f %10.4f'%(n,e,db(rms(q.ravel())),db(rms(q.ravel()))-e,db(rms((p-q).ravel()))-e,np.abs(q).max()))
if __name__=='__main__':
    ps=dict((a.split('=')[0],float(a.split('=')[1])) for a in sys.argv[1:]); run(params=ps)
    # alignment of the SynthDef render
    x,_=read(HERE+'/msmax_in.wav'); y,_=read(HERE+'/msmax_sc.wav'); sec=json.load(open(HERE+'/msmax_sec.json')); t=[s for s in sec if s[0]=='impulse'][0][1]
    offb=int(np.abs(y[:int(.7*SR),0]).argmax()-np.abs(x[:int(.2*SR),0]).argmax()); print('SynthDef render offset',offb)
    compare(offb=offb)
