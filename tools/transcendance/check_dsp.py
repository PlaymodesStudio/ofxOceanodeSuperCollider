#!/usr/bin/env python3
"""Meaningful audio checks: preserve legacy ADSRs sample for sample, honor
peak hold and release."""
from pathlib import Path
import sys,subprocess,math,json
ROOT=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve();out.mkdir(parents=True,exist_ok=True)
sys.path.insert(0,str(ROOT/'tools/aliasingbox'));from render_test import message,bundle,read_wav
old=subprocess.check_output(['git','show','HEAD:synthdefs/Defaults/Modulation/modulation.scd'],cwd=ROOT,text=True)
for name,s in [('legacy',old.replace('"ModEnv"','"LegacyModEnv"')),('new',(ROOT/'synthdefs/Defaults/Modulation/modulation.scd').read_text())]:
 (out/(name+'.scd')).write_text(s.replace('(1..32).do','[1].do'))
conf=out/'config.yaml';conf.write_text('includePaths:\n'+''.join('  - '+str(ROOT/p)+'\n' for p in ['sclang/SCClassLibrary','sclang/Extensions','synthdefs/Oceanode'])+'excludeDefaultPaths: true\n')
script=''.join('this.executeFile('+json.dumps(str(out/(name+'.scd')))+');\n' for name in ['legacy','new'])
script+='SynthDef(\\StageGate,{Out.ar(16,K2A.ar(\\value.kr(0))));Out.ar(20,K2A.ar(\\other.kr(0)))}).writeDefFile('+json.dumps(str(out))+');\n'
# Correct delimiter in the small probe source, kept explicit for readable compile errors.
script=script.replace('K2A.ar(\\value.kr(0))));','K2A.ar(\\value.kr(0)));')
script+='SynthDef(\\StageProbe,{Out.ar(0,K2A.ar(In.kr(100,3)))}).writeDefFile('+json.dumps(str(out))+');"STAGES_COMPILED".postln;0.exit;\n'
(out/'compile.scd').write_text(script)
r=subprocess.run([str(ROOT/'sclang/osx/sclang'),'-u','0','-l',str(conf),str(out/'compile.scd')],capture_output=True,text=True,timeout=120)
(out/'compile.log').write_text(r.stdout+r.stderr)
if r.returncode or 'ERROR:' in r.stdout or 'STAGES_COMPILED' not in r.stdout:raise RuntimeError((r.stdout+r.stderr)[-5000:])
defs=out/'CompiledSynthdefs/Modulation';ev={}
def add(t,*m):ev.setdefault(t,[]).extend(m)
for n in ['LegacyModEnv1','ModEnv1']:add(0,message('/d_recv',(defs/(n+'.scsyndef')).read_bytes()))
for n in ['StageGate','StageProbe']:add(0,message('/d_recv',(out/(n+'.scsyndef')).read_bytes()))
add(.01,message('/g_new',1,0,0),message('/s_new','StageGate',100,1,1))
for i,n in enumerate(['LegacyModEnv1','ModEnv1','ModEnv1']):add(.02,message('/s_new',n,200+i,1,1,'gate',16,'out',100+i,'atk',.1,'dec',.3,'sus',.4,'rel',.2,'cA',0.,'cD',0.,'cR',0.,'hold',.2 if i==2 else 0.))
add(.03,message('/s_new','StageProbe',300,1,1));add(.1,message('/n_set',100,'value',1.));add(.85,message('/n_set',100,'value',0.));add(1.2,message('/g_freeAll',0));add(1.25,message('/c_set',0,0.))
score=out/'stages.osc';score.write_bytes(b''.join(bundle(t,ev[t]) for t in sorted(ev)))
r=subprocess.run(['/Applications/SuperCollider.app/Contents/Resources/scsynth','-N',str(score),'_',str(out/'stages.wav'),'48000','WAV','float','-o','3','-i','0','-D','0','-U','/Applications/SuperCollider.app/Contents/Resources/plugins'],capture_output=True,text=True,timeout=60)
(out/'render.log').write_text(r.stdout+r.stderr)
assert r.returncode==0 and 'FAILURE' not in r.stdout+r.stderr,r.stdout+r.stderr
a,ch,sr=read_wav(out/'stages.wav');assert ch==3 and all(math.isfinite(x) for x in a)
err=max(abs(a[i]-a[i+1]) for i in range(0,len(a),3));assert err==0,err
value=lambda t,c:a[round(t*sr)*3+c]
assert abs(value(.3,2)-1)<1e-4,value(.3,2)
assert abs(value(.75,2)-.4)<1e-4,value(.75,2)
assert value(1.1,2)==0,value(1.1,2)
print('PASS: new envelope with zero delay/hold equals legacy ADSR sample for sample; 200 ms peak hold, sustain and release render correctly.')
