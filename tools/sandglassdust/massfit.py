import json,sys,numpy as np,pcrender
from pccmp import *
def slot(over,cut):
    bank=json.load(open('pc/mass_v2.json')); s=bank['slots'][0]; c=dict(s['controls'])
    c['Comb_Pitch']=[64-39.0]; c['Post_Cutoff']=[min(135.0,20+115*cut)]; c.update(over); return dict(s,controls=c)
def run(over,cut,tag):
    return pcrender.render(slot(over,cut),64,80,16,14,'pc/'+tag)
if __name__=='__main__':
    over=json.loads(sys.argv[1]) if len(sys.argv)>1 else {}
    for cut,reff in ((0.0,'nrt/c15s.wav'),(0.3,'nrt/c15s_03.wav'),(0.6,'nrt/c15s_06.wav'),(1.0,'nrt/c15s_10.wav')):
        import os
        if not os.path.exists(reff): continue
        import io,contextlib
        with contextlib.redirect_stdout(io.StringIO()): w=run(over,cut,'mf')
        ref,_=read(reff); r=ref[int(4.5*SR):int(12.5*SR),0]; y,_=read(str(w)); m=y[int(4*SR):int(12*SR),0]
        f,X=spec(r); br=np.array(bands(f,X)); f,Y=spec(m); bm=np.array(bands(f,Y))
        print('cut %.1f | level reaktor %.1f polycomb %.1f | band diff (20-45 .. 12k-20k) %s'%(cut,20*np.log10(np.sqrt((r**2).mean())+1e-12),20*np.log10(np.sqrt((m**2).mean())+1e-12),np.round(bm-br,0)))
