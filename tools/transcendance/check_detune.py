"""Measure four-channel detuning in the offline scores captured by check_native.py."""
import os, sys, subprocess
from pathlib import Path
import numpy as np
import soundfile as sf
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'tools/aliasingbox'))
from render_test import message,bundle
work=Path(os.environ.get('TRANSCENDANCE_CHECK_DIR','/tmp/transcendance/native'))
defs=root.parent.parent/'apps/Playmodes/OceanAudio/bin/data/Supercollider/Synthdefs/Defaults'
for inst,channels in [('pad',2),('keys',4)]:
 score=(work/(inst+'.osc')).read_bytes()
 needed=[f for f in defs.rglob('*.scsyndef') if f.stem.encode()+bytes(1) in score]
 data=b''.join(bundle(0,[message('/d_recv',d.read_bytes())]) for d in needed)
 path=work/(inst+'-render.osc')
 path.write_bytes(data+score)
 dest=path.with_suffix('.wav')
 r=subprocess.run(['/Applications/SuperCollider.app/Contents/Resources/scsynth','-N',path,'_',dest,'48000','WAV','float','-o',str(channels),'-i','0','-D','0','-w','4096','-a','4096','-m','131072','-U','/Applications/SuperCollider.app/Contents/Resources/plugins:'+str(root/'ugens')],capture_output=True,text=True,timeout=45)
 errors=[line for line in (r.stdout+r.stderr).splitlines() if any(k in line for k in ('FAILURE','exception','ERROR'))]
 assert r.returncode==0 and not errors,errors[:8]
 x,sr=sf.read(dest)
 print(inst,'peak by output',abs(x).max(axis=0))
 assert np.isfinite(x).all() and (abs(x).max(axis=0)>.001).all()
 if inst=='pad':
  assert np.std(x[:,0]-x[:,1])>.001
  continue
 for start,expected in [(.65,[-30,-10,10,30]),(2.75,[30,10,-10,-30]),(5.65,[0])]:
  for ch,ct in enumerate(expected):
   a=x[round(start*sr):round((start+(.75 if start>5 else 1.5))*sr),ch]
   peak=abs(np.fft.rfft(a*np.hanning(len(a)),sr*16)).argmax()/16
   print(start,ch,peak)
   assert abs(peak-440*2**(ct/1200))<.15
