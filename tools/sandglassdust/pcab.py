# PolyComb A / B on PolyCombBox: the converted slot + overrides, per-voice pitches from the node's pitch maps, rendered offline
# and compared with the Reaktor instrument alone (static state, note 57): band levels (all channels summed) and pitch peaks.
import os,json,sys,io,contextlib,numpy as np,pcrender,pcmap
from pccmp import *
from pcpitch import peaks as ppeaks
HIRA=[0.0,2.0,3.0,7.0,8.0]
BASE={'A':dict(Osc_Map_Mode=1,Osc_Map_Table=HIRA,Osc_Map_Transpose=-27.0,Osc_Map_Interval=1.0,Osc_Map_First=1.0,Osc_Map_Version=2,
               Comb_Map_Mode=1,Comb_Map_Table=HIRA,Comb_Map_Transpose=-20.0,Comb_Map_Interval=0.0,Comb_Map_First=1.0,Comb_Map_On=True),
      'B':dict(Osc_Map_Mode=1,Osc_Map_Table=HIRA,Osc_Map_Transpose=-3.0,Osc_Map_Interval=1.0,Osc_Map_First=1.0,Osc_Map_Version=2,
               Comb_Map_Mode=1,Comb_Map_Table=HIRA,Comb_Map_Transpose=-3.0,Comb_Map_Interval=1.0,Comb_Map_First=1.0,Comb_Map_On=True)}
E_=[30,60,120,240,480,960,1920,3840,7680,16000]
def bandsum(x):
    out=np.zeros(len(E_)-1)
    for ch in range(x.shape[1]):
        f,X=spec(x[:,ch],1<<15); out+=np.array([X[(f>=a)&(f<b)].sum() for a,b in zip(E_[:-1],E_[1:])])
    return 10*np.log10(out+1e-30)
def slot(which,over,note=57,n=16):
    s=json.load(open('polycomb/polycomb%s_converted.json'%which))['slots'][0]; c=dict(s['controls']); c.update(BASE[which]); c.update(over)
    o,k=pcmap.pitches(c,note,n); c['_Osc_Pitches']=[float(v) for v in o]; c['Comb_Mode']=1; c['Comb_Pitch']=[float(v) for v in k]
    return dict(s,controls=c),o,k
def render(which,over,dur=22,tag='ab'):
    s,o,k=slot(which,over); tag=tag+'_%d'%os.getpid()      # one folder per process: parallel runs must not share bank.wav
    with contextlib.redirect_stdout(io.StringIO()): w=pcrender.render(s,57,80,16,dur,'pc/'+tag)
    return read(str(w))[0],o,k
def main():
    which=sys.argv[1]; ref,_=read('nrt/c%ds.wav'%{'A':13,'B':14}[which]); r=ref[int(4.5*SR):int(19*SR)]; R=bandsum(r)
    print('reaktor bands',np.round(R,0)); print('reaktor peaks ch1',ppeaks(r[:,0],SR,12)); print('reaktor peaks ch3',ppeaks(r[:,2],SR,12))
    for o in sys.argv[2:]:
        y,op,kp=render(which,json.loads(o)); m=y[int(4*SR):int(19*SR)]
        print(o[:90]); print('  osc',[round(v) for v in op]); print('  comb',[round(v) for v in kp])
        print('  diff bands   ',np.round(bandsum(m)-R,0)); print('  peaks L',ppeaks(m[:,0],SR,12))
def wstat(x):
    rows=[]
    for i in range(0,len(x)-SR,SR//2):
        tot=np.zeros(len(E_)-1)
        for ch in range(x.shape[1]):
            X=np.abs(np.fft.rfft(x[i:i+SR,ch]*np.hanning(SR)))**2; f=np.fft.rfftfreq(SR,1/SR); tot+=np.array([X[(f>=a)&(f<b)].sum()/SR for a,b in zip(E_[:-1],E_[1:])])
        rows.append(10*np.log10(tot+1e-30))
    r=np.array(rows); return np.percentile(r,10,0),np.median(r,0),np.percentile(r,90,0)
def statcmp(which,overs,n=2):
    ref,_=read(os.environ.get('REF') or 'nrt/c%ds.wav'%{'A':13,'B':14}[which]); R=wstat(ref[int(4.5*SR):int(19*SR)])
    f=lambda v:' '.join('%4.0f'%x for x in v[2:])
    print('bands from',E_[2],'| reaktor p10',f(R[0]),'| med',f(R[1]),'| p90',f(R[2]))
    for o in overs:
        ys=[render(which,json.loads(o))[0][int(4*SR):int(19*SR)] for _ in range(n)]; M=wstat(np.concatenate(ys))
        print(o.replace('"','')[:100]); print('   diff p10',f(M[0]-R[0]),'| med',f(M[1]-R[1]),'| p90',f(M[2]-R[2]))
if __name__=='__main__':
    if sys.argv[1]=='stat': statcmp(sys.argv[2],sys.argv[3:])
    elif sys.argv[1]=='move':
        import pcmove
        for o in sys.argv[3:]:
            tag='mv'+sys.argv[2]+os.environ.get('TAG',''); render(sys.argv[2],json.loads(o),dur=70,tag=tag); r=pcmove.report('pc/%s_%d/bank.wav'%(tag,os.getpid()),5,58,quiet=True); print(o[-110:],'|',' '.join('%s'%(np.round(v,1) if not isinstance(v,list) else v) for v in r.values()))
    else: main()
