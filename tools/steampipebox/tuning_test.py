#!/usr/bin/env python3
"""Perfect Tuning: how far every factory sound is from the played note, off and on.

Part 1 renders the voice kernel directly (no SuperCollider) for all factory
states at five pitches, three sample rates and both delay interpolators, and
measures the sounding fundamental by autocorrelation (octaves folded, nothing
else), then how soon a note arrives in tune. Part 2 (--server, default the installed scsynth; skipped when missing)
plays the compiled SteamPipeBoxVoice SynthDef through the built extension.

Compile steampipeBox.scd and build the UGen first for part 2.
"""
import argparse,ctypes,importlib.util,json,math,pathlib,statistics,subprocess,tempfile
ROOT=pathlib.Path(__file__).resolve().parents[2];FOLDER=ROOT/'synthdefs/Defaults/SteamPipeBox'
def load(name,path):
 spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
gen=load('gen',ROOT/'tools/steampipebox/generate_ugen.py')
code,params=gen.translate(FOLDER/'steamPipeBox.eel2','PipeKernel')
pre='''#include <cmath>
#include <algorithm>
#include <vector>
#include "PrimaryCompat.h"
#include "PerfectTuning.h"
inline double clip(double x,double a,double b){return std::clamp(x,a,b);}
inline double min(double a,double b){return std::min(a,b);}
inline double max(double a,double b){return std::max(a,b);}
inline double mod(double a,double b){return std::fmod(a,b);}
using std::floor;using std::abs;using std::pow;using std::exp;using std::sin;using std::atan;
'''
harness=r'''
// Fundamental of x against a note of `period` samples, octaves folded away
// (a pipe an octave below the note is in tune; one a fifth above is not).
// Coarse: the shortest lag within 1.5 octaves of the note where the signal
// repeats nearly as well as anywhere. Fine: the same peak about eight periods on.
// -> cents (positive = sharp), and how well it repeats (1 = exactly).
static double repeat(const std::vector<double>& x,int lag,int n) {
 double s=0,a=0,b=0;for(int i=0;i<n;++i){s+=x[i]*x[i+lag];a+=x[i]*x[i];b+=x[i+lag]*x[i+lag];}
 return s/std::sqrt(a*b+1e-30);
}
static void pitch(const std::vector<double>& x,double period,double* cents,double* repeats) {
 *cents=0;*repeats=0;
 double energy=0;for(double v:x)energy+=v*v;
 if(energy<1e-9*x.size()) return;
 const int lo=std::max(2,int(period/2.83)),hi=int(period*2.83)+2,n=std::min(int(x.size())-hi-2,int(period*24));
 if(n<hi) return;
 std::vector<double> r(hi+2);double best=-1;
 for(int lag=lo-1;lag<=hi+1;++lag){r[lag]=repeat(x,lag,n);best=std::max(best,r[lag]);}
 double found=0;
 for(int lag=lo;lag<=hi;++lag) if(r[lag]>=r[lag-1]&&r[lag]>=r[lag+1]&&r[lag]>0.93*best){
  const double a=r[lag-1],b=r[lag],c=r[lag+1];found=lag+((a-2*b+c)!=0 ? 0.5*(a-c)/(a-2*b+c) : 0);*repeats=b;break;}
 if(found<=0) return;
 const int many=std::max(1,std::min(int(8*period/found+.5),int((x.size()/2)/found)));
 const double centre=many*found;const int from=int(centre-std::max(2.0,0.25*found)),to=int(centre+std::max(2.0,0.25*found))+1,m=int(x.size())-to-2;
 int at=from;double top=-2;std::vector<double> q(to-from+3);
 for(int lag=from-1;lag<=to+1;++lag){q[lag-from+1]=repeat(x,lag,m);if(lag>=from&&lag<=to&&q[lag-from+1]>top){top=q[lag-from+1];at=lag;}}
 const double a=q[at-from],b=q[at-from+1],c=q[at-from+2];
 const double fine=(at+((a-2*b+c)!=0 ? 0.5*(a-c)/(a-2*b+c) : 0))/many;
 const double off=1200*std::log2(period/fine);*cents=off-1200*std::round(off/1200);
}
// One held note of 2 s on a new voice (gate down for its last quarter); measured from..to seconds.
// then: when >= 0, a second note at that pitch follows on the same voice and is the one measured.
extern "C" void note(const float* p,double srate,double pitch,double target,double from,double to,double then,double* cents,double* repeats,double* peak) {
 PipeKernel k;std::vector<double> b(98304);k.buf=b.data();k.srate=srate;k.init();
 SETPARAMS
 k._pitch=pitch;const int n=int(srate*2);std::vector<double> x;x.reserve(int(srate));*peak=0;
 for(int pass=0;pass<(then>=0 ? 2 : 1);++pass) {
  if(pass) k._pitch=then;
  const bool last=pass==(then>=0 ? 1 : 0);
  for(int i=0;i<n;++i){k._gate=i<n*3/4;k.sample();if(last&&i>=int(from*srate)&&i<int(to*srate))x.push_back(k.out0);*peak=std::max(*peak,std::abs(k.out0));}
 }
 double mean=0;for(double v:x)mean+=v;mean/=x.size();for(double& v:x)v-=mean;
 pitch(x,srate/(440*std::pow(2.0,(target-69)/12)),cents,repeats);
}
'''.replace('SETPARAMS',''.join(f'k.{p}=p[{i}];' for i,p in enumerate(params))).replace('static void pitch(','static void pitchOf(').replace(' pitch(x,',' pitchOf(x,')
def kernel(*flags):
 folder=pathlib.Path(tempfile.mkdtemp(prefix='steam-tuning-'));(folder/'k.cpp').write_text(pre+code+harness)
 subprocess.run(['clang++',*flags,'-std=c++17','-O2','-ffp-contract=off','-shared','-I'+str(ROOT/'ugens/OceanodeSteamPipe'),str(folder/'k.cpp'),'-o',str(folder/'k.dylib')],check=True)
 lib=ctypes.CDLL(str(folder/'k.dylib'));D=ctypes.POINTER(ctypes.c_double)
 lib.note.argtypes=[ctypes.POINTER(ctypes.c_float)]+[ctypes.c_double]*6+[D,D,D];return lib
controls=json.loads((FOLDER/'controls.json').read_text());factory=json.loads((FOLDER/'factory.json').read_text())
def measure(lib,preset,pitch,rate=48000,target=None,window=(.5,1.5),then=-1,**extra):
 v={'_'+c['sc']:preset['values'][c['name']] for c in controls};v.update(_amp_original=1,_velocity=.8,_vibrato_amount=0,_mod_wheel=0)
 v.update({'_'+k:x for k,x in extra.items()})
 p=(ctypes.c_float*len(params))(*(v.get(k,0) for k in params));c,r,peak=ctypes.c_double(),ctypes.c_double(),ctypes.c_double()
 lib.note(p,rate,pitch,(then if then>=0 else pitch) if target is None else target,window[0],window[1],then,c,r,peak);return c.value,r.value,peak.value
def summary(errors):
 within=lambda t:100*sum(e<=t for e in errors)/len(errors)
 return f'n {len(errors):4d}  median {statistics.median(errors):5.1f} c  within 2 c {within(2):3.0f}%  5 c {within(5):3.0f}%  10 c {within(10):3.0f}%'
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--server',default='/Applications/SuperCollider.app/Contents/Resources/scsynth');ap.add_argument('--list',action='store_true',help='print every state');a=ap.parse_args()
 lib=kernel();solveOnly=kernel('-DPERFECT_TUNING_TRIM_GAIN=0');pitches=(36,48,60,69,84)
 results={}
 for label,use,extra,rate in [('original',lib,dict(),48000),('solve only (no trim)',solveOnly,dict(perfect_tuning=1),48000),('perfect',lib,dict(perfect_tuning=1),48000),
   ('perfect, SteamPipe 2',lib,dict(perfect_tuning=1,steampipe2=1),48000),('perfect, 44.1 kHz',lib,dict(perfect_tuning=1),44100),('perfect, 96 kHz',lib,dict(perfect_tuning=1),96000)]:
  for group,on in [('harmonic',False),('allpass',True)]:
   errors=[];rows=[]
   for i,x in enumerate(factory):
    if (x['values']['Allpass On']>=.5)!=on: continue
    row=[measure(use,x,p,rate,**extra) for p in pitches];rows.append((i,x['name'],row))
    errors+=[abs(c) for c,r,peak in row if r>.9 and math.isfinite(peak) and peak<50]
   results[label,group]=(errors,rows);print(f'{label:22s} {group:9s} {summary(errors)}')
   if a.list:
    for i,name,row in rows:print(f'   {i:3d} {name[:22]:22s} '+'  '.join('    --   ' if r<=.9 else f'{c:+7.1f} c' for c,r,_ in row))
 # Clearly pitched sounds (they repeat) only; noise and chaos have no pitch to judge.
 within=lambda label,group,t:sum(e<=t for e in results[label,group][0])/len(results[label,group][0])
 assert within('original','harmonic',10)<.3,'The original tuning changed: this test measures against it'
 for label in ['perfect','perfect, SteamPipe 2','perfect, 44.1 kHz','perfect, 96 kHz']:
  assert within(label,'harmonic',5)>.78 and within(label,'harmonic',10)>.85 and statistics.median(results[label,'harmonic'][0])<1.5,(label,summary(results[label,'harmonic'][0]))
  assert within(label,'allpass',10)>.65,(label,summary(results[label,'allpass'][0]))
  assert all(math.isfinite(peak) and peak<50 for g in ('harmonic','allpass') for _,_,row in results[label,g][1] for _,_,peak in row),label+': unstable'
 assert within('solve only (no trim)','harmonic',10)>.7,summary(results['solve only (no trim)','harmonic'][0])
 print('PASS: factory sounds land on the note with Perfect Tuning, at 44.1 / 48 / 96 kHz and with both interpolators')
 # A note has to arrive in tune, not only end there: a new voice, and a voice that just played another note.
 named=lambda n:next(x for x in factory if x['name']==n)
 early=[];late=[];reused=[]
 for name in ['Harmonix','SoloPhone','Pipe Organ 1','Bariton Sax','Sax','organic','MiddleAges','Fagot','Ethnic II','war_of_worlds2']:
  for p in (48,60,72):
   for bucket,window,then in [(early,(.04,.12),-1),(late,(.12,.3),-1),(reused,(.04,.12),p+7)]:
    c,r,_=measure(lib,named(name),p,window=window,then=then,perfect_tuning=1)
    if r>.9: bucket.append(abs(c))
 print(f'   new voice, 40-120 ms    {summary(early)}  worst {max(early):.1f} c');print(f'   new voice, 120-300 ms   {summary(late)}  worst {max(late):.1f} c');print(f'   next note, 40-120 ms    {summary(reused)}  worst {max(reused):.1f} c')
 assert statistics.median(early)<8 and max(early)<30 and statistics.median(late)<3 and statistics.median(reused)<8 and max(reused)<30
 print('PASS: notes arrive within a few cents and settle within about a quarter of a second')
 # The knobs stop detuning; Tune modulation, bend and the wheel still move the note.
 for name in ['Harmonix','Pan','organic','Fagot']:
  x=named(name);tune=x['values']['Tune']
  for what,extra,target in [('Fine',dict(fine=.3),60),('Sample Correction',dict(sample_correction=-5),60),('Tune + 2',dict(tune=tune+2),60),('Tune + 5',dict(tune=tune+5),65),
    ('Tune modulation',dict(tune=tune+2,tune_mod=2),62),('Bend',dict(bend=-3),57),('Wheel',dict(mod_wheel=1,tune_mw=1,hp1=x['values']['HP 0'],lp1=x['values']['LP 0']),61)]:
   if what.startswith('Tune +') and name!='Harmonix': continue   # the register rule is about one sound's own Tune (0.47 here)
   c,r,_=measure(lib,x,60,target=target,perfect_tuning=1,**extra)
   assert r>.9 and abs(c)<6,(name,what,c,r)
 print('PASS: Fine / Sample Correction / small Tune offsets no longer detune; Tune + 5 is a fourth; Tune modulation, bend and wheel move the note exactly')
 # Changing the note under a held gate, and vibrato: the trim must not run away.
 for name in ['Harmonix','Bariton Sax']:
  c,r,_=measure(lib,named(name),67,perfect_tuning=1,vibrato_amount=.3,vibrato_frequency=5)
  assert abs(c)<8,(name,'vibrato',c)
 print('PASS: vibrato stays centred on the note')
 server=pathlib.Path(a.server);compiled=FOLDER/'CompiledSynthdefs/SteamPipeBox'
 if not server.exists() or not (compiled/'SteamPipeBoxVoice.scsyndef').exists():print('SKIP: no scsynth / compiled SynthDef for the server render');return
 rt=load('render_test',ROOT/'tools/steampipebox/render_test.py');message,bundle=rt.message,rt.bundle
 score=bundle(0,[*[message('/d_recv',(compiled/f).read_bytes()) for f in ['SteamPipeBoxVoice.scsyndef','SteamPipeBoxGate1.scsyndef']],message('/g_new',1,0,0),message('/c_setn',32,16,*([0.0]*16))])
 mods=['mpitch','mtune','maptune','mnoise','mnoiseres','mdiffusion','mpush','moffset','mfeedback','mhp','mlp','mmw','mamp']
 cases=[(named(n),on) for n in ['Harmonix','Pan','organic'] for on in (0,1)]
 for i,(preset,on) in enumerate(cases):
  t=i*2.5+.016;values=sum(([c['sc'],float(preset['values'][c['name']])] for c in controls),[])
  score+=bundle(t,[message('/s_new','SteamPipeBoxGate1',1000,0,1,'out',16,'velout',48,'gate',1.0,'velocity',.8,'vel',0,'rnd',1),
   message('/s_new','SteamPipeBoxVoice',1001,1,1,'gatebus',16,'velabus',48,'pitch',60.0,'master',1.0,'normalization',1.0,'vis',2048,'out',0,*values,'vibrato_amount',0.0,'perfect_tuning',float(on),*sum(([m,32] for m in mods),[]))])
  score+=bundle(t+2.4,[message('/n_free',1000,1001)])
 score+=bundle(len(cases)*2.5,[message('/c_set',32,0.0)])
 out=pathlib.Path(tempfile.mkdtemp(prefix='steam-tuning-nrt-'))/'tuning.wav';audio,ch,rate=rt.render(str(server),out,score,channels=1)
 period=rate/(440*2**(-9/12))
 def cents(x):   # within half a semitone either way of the note: enough for the three sounds played here
  mean=sum(x)/len(x);x=[v-mean for v in x];centre=8*period;lo,hi=int(centre*.9659),int(centre*1.0353)+2;n=len(x)-hi-2;e0=sum(v*v for v in x[:n]);r=[]
  for lag in range(lo,hi+1):
   s=sum(x[i]*x[i+lag] for i in range(n));e=sum(v*v for v in x[lag:lag+n]);r.append(s/math.sqrt(e0*e+1e-30))
  b=max(range(1,len(r)-1),key=lambda i:r[i]);d=.5*(r[b-1]-r[b+1])/(r[b-1]-2*r[b]+r[b+1]);return 1200*math.log2(centre/(lo+b+d))
 for i,(preset,on) in enumerate(cases):
  start=round((i*2.5+1.0)*rate);c=cents(list(audio[start:start+rate//4]))
  print(f'   server: {preset["name"]:10s} Perfect Tuning {"on " if on else "off"} {c:+7.1f} c')
  if on: assert abs(c)<3,(preset['name'],c)
  else: assert abs(c)>20,(preset['name'],c,'the original tuning changed')
 print('PASS: the compiled SynthDef and built extension play in tune with perfect_tuning 1, and as before with 0')
if __name__=='__main__':main()
