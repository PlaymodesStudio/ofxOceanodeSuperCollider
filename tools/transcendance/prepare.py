#!/usr/bin/env python3
"""Compile the preset's generic nodes and the extended production envelopes.
Native Box dependencies are copied, not rebuilt or changed here.
"""
from pathlib import Path
import json,subprocess,re,shutil,sys
ROOT=Path(__file__).resolve().parents[2]
work=Path(sys.argv[1]).resolve();package=Path(sys.argv[2]).resolve();work.mkdir(parents=True,exist_ok=True)
conf=work/'sclang_conf.yaml';conf.write_text('includePaths:\n'+''.join('    - "'+str(ROOT/p)+'"\n' for p in ['sclang/SCClassLibrary','sclang/Extensions','synthdefs/Oceanode','ugens/OceanodeAnalog','ugens/OceanodePrimitives','ugens/OceanodeWasp'])+'excludeDefaultPaths: true\n')
sources={}
for p in (ROOT/'synthdefs').rglob('*.scd'):
 if 'Compatibility' in p.parts or 'WIP' in p.parts:continue
 for name in re.findall(r'~synthCreator.value\("([^"]+)"',p.read_text(errors='replace')):sources[name]=p
builds={}
for p in (package/'Presets').rglob('SC_*.json'):
 v=json.loads(p.read_text());name=re.sub(r'^SC_|\*_\d+$','',p.stem)
 if '*' not in p.stem:continue
 var=tuple(int(v[x]) for x in ['NumSpeakers','NumOut','nInputs','Circuit'] if x in v)
 builds.setdefault(name,set()).add((int(v['N_Chan']),*var))
builds['WaspBox'].update([(4,),(8,)])
ext=package/'Supercollider/Extensions/OceanodeWasp'
ext.mkdir(parents=True,exist_ok=True)
for suffix in ['sc','scx']:
 shutil.copy2(ROOT/'ugens/OceanodeWasp'/('OceanodeWasp.'+suffix),ext)
args=[]
for name,variants in sorted(builds.items()):args.append(str(sources[name])+'::'+','.join('_'.join(map(str,v)) for v in sorted(variants)))
cmd=[str(ROOT/'sclang/osx/sclang'),'-u','0','-l',str(conf),str(ROOT/'synthdefs/Oceanode/syncCompile.scd'),'stereo',str(work/'defs'),*args]
r=subprocess.run(cmd,capture_output=True,text=True,timeout=180);(work/'compile.log').write_text(r.stdout+r.stderr)
if r.returncode or 'FAILED' in r.stdout or 'ERROR:' in r.stdout:raise RuntimeError((r.stdout+r.stderr)[-6000:])
for i,(name,variants) in enumerate(sorted(builds.items())):
 source=sources[name];target=package/'Supercollider/Synthdefs'/source.relative_to(ROOT/'synthdefs').parent/name
 target.mkdir(parents=True,exist_ok=True)
 for p in (work/'defs'/str(i)/name).iterdir():shutil.copy2(p,target/p.name)
 dest=package/'Supercollider/SynthdefSources'/source.relative_to(ROOT/'synthdefs');dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(source,dest)
# The production modulation script writes beside itself, so compile a staged copy.
(work/'modulation.scd').write_text((ROOT/'synthdefs/Defaults/Modulation/modulation.scd').read_text())
r=subprocess.run([str(ROOT/'sclang/osx/sclang'),'-u','0','-l',str(conf),str(ROOT/'synthdefs/Oceanode/syncCompile.scd'),'script',str(work/'unused'),str(work/'modulation.scd')],capture_output=True,text=True,timeout=180)
(work/'modulation-compile.log').write_text(r.stdout+r.stderr)
if r.returncode or 'FAILED' in r.stdout or 'ERROR:' in r.stdout:raise RuntimeError((r.stdout+r.stderr)[-6000:])
for name in ['AnalogBox','Modulation','WaveTrack','PolyComb','MixerPro']:
 src=(work/'CompiledSynthdefs/Modulation') if name=='Modulation' else ROOT/f'synthdefs/Defaults/{name}/CompiledSynthdefs/{name}'
 if not src.exists() and name!='Modulation':
  src=ROOT.parent.parent/'apps/Playmodes/OceanAudio/bin/data/Supercollider/Synthdefs/Defaults'/name
 if not src.exists():raise RuntimeError(str(src))
 dst=package/f'Supercollider/Synthdefs/Defaults/{name}';shutil.copytree(src,dst,dirs_exist_ok=True)
write=package/'Supercollider/SynthdefSources/Defaults/Modulation/modulation.scd';write.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(work/'modulation.scd',write)
print('Compiled generic nodes:',', '.join(sorted(builds)));print('Staged production native dependencies and new envelopes:',package/'Supercollider')
