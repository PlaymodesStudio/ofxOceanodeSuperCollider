#!/usr/bin/env python3
"""The voice contract of the voice SynthDefs (synthdefs/README.md, "Voice SynthDefs"),
rendered offline with the messages the node (scSynthdefVoices) sends:

  python3 tools/synthdef_voices_test/voice_contract_test.py [work folder]

Compiles builds of OteyPiano and MDAPiano (voices: 1 and 8 channels; fixed slots: 2) with the bundled
sclang and renders with the installed SuperCollider's scsynth and the UGens of
OceanAudio's data folder. Per piano it prints: two notes on one lane both
sounding, a released voice freeing itself, a stolen voice ending in 20 ms, a
pitch sent at the same instant as the voice being the note's, the gate's level
as loudness, Pan and Width with PanAz and PanX over 8 channels, a held note
ringing out and freeing itself, and the fixed-slot build still working as one synth.
"""
import sys, pathlib, math, re, subprocess
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/flutepro'))
import sc
APP = ROOT.parents[1] / 'apps/Playmodes/OceanAudio/bin/data/Supercollider'
sc.PLUGINS = ':'.join(['/Applications/SuperCollider.app/Contents/Resources/plugins',
                       str(APP / 'Extensions/SC3plugins/OteyPianoUGens'), str(APP / 'Extensions/SC3plugins/MdaUGens'),
                       str(APP / 'Extensions/SC3plugins/JoshUGens')])
work = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '/tmp/synthdef-voices-test').resolve()
out = work / 'renders'; out.mkdir(parents=True, exist_ok=True)

def compile_exact(source, n, voice):
    w = work / 'compile'; w.mkdir(exist_ok=True); (w / 'home').mkdir(exist_ok=True)
    lines = [f'"{ROOT}/synthdefs/Oceanode/mainDefinitions.scd".load;', f'd = "{w / "exact"}";', 'File.mkdir(d);',
             f'~useExactSynthCreator.({n}, [{voice}]);', f'"{ROOT / "synthdefs" / source}".load;', '"COMPILED_OK".postln;', '0.exit;']
    (w / 'run.scd').write_text(chr(10).join(lines) + chr(10))
    # the whole bundled extensions folder: PanX (JoshUGens) needs classes of its neighbours
    paths = [ROOT / 'sclang/SCClassLibrary', ROOT / 'synthdefs/Oceanode', ROOT / 'sclang/Extensions/user']
    config = ['includePaths:'] + [f'    - {p}' for p in paths] + ['excludePaths: []', 'postInlineWarnings: false', 'excludeDefaultPaths: true']
    (w / 'config.yaml').write_text(chr(10).join(config) + chr(10))
    r = subprocess.run([str(ROOT / 'sclang/osx/sclang'), '-l', str(w / 'config.yaml'), str(w / 'run.scd')], capture_output=True, text=True,
                       timeout=240, stdin=subprocess.DEVNULL, env={'HOME': str(w / 'home'), 'PATH': '/usr/bin:/bin'})
    if 'COMPILED_OK' not in r.stdout: raise RuntimeError(r.stdout[-3000:])
    return w / 'exact'

def f0(seg, sr, lo=25, hi=2500):
    seg = seg - np.mean(seg); n = len(seg); S = np.fft.rfft(seg * np.hanning(n), 2 * n); ac = np.fft.irfft(np.abs(S) ** 2)
    a = int(sr / hi); b = int(sr / lo); k = a + np.argmax(ac[a:b]); thr = 0.9 * ac[k]
    for j in range(a + 1, b - 1):
        if ac[j] > thr and ac[j] >= ac[j - 1] and ac[j] >= ac[j + 1]: k = j; break
    return 69 + 12 * math.log2(sr / k / 440) if k > 0 and ac[0] > 0 else 0.0
def setp(t, node, **kw): return sc.bundle(t, [sc.message('/n_set', node, *[x for k, v in kw.items() for x in (k, float(v))])])
def end(t): return sc.bundle(t, [sc.message('/c_set', 0, 0.0)])
def S(t,name,node,**kw): return sc.bundle(t,[sc.message('/s_new',name,node,1,0,*[x for k,v in kw.items() for x in (k,float(v))])])
def F(t,node): return sc.bundle(t,[sc.message('/n_free',node)])
def has(x,sr,t,note,win=8192):
    seg=x[int(t*sr):int(t*sr)+win]; 
    if len(seg)<win: return 0.0
    S_=np.abs(np.fft.rfft(seg*np.hanning(win),65536)); f=np.arange(len(S_))*sr/65536; f0=440*2**((note-69)/12)
    return float(np.max(S_[(f>f0*0.97)&(f<f0*1.03)]))/win*4
def rms(x,sr,a,b): 
    s=x[int(a*sr):int(b*sr)]; return float(np.sqrt(np.mean(s**2))) if len(s) else 0
def notfound(node): return bool(re.search(r'/n_free Node %d not found'%node, sc.LAST))
def go(tag,score,dur,ch=1):
    x,_,sr=sc.render(score+end(dur),out/(tag+'.wav'),ch); return np.array(x).reshape(-1,ch),sr
def suite(name,path,vel_hi,extra):
    L=lambda: sc.bundle(0,[sc.message('/d_load',path)])
    D=name+'1_2'
    print('==',name)
    # 1 overlap on one lane + self free + alive check
    s=L()+S(0.1,D,1000,gate=0.8,pitch=48,**extra)+setp(0.4,1000,gate=0)+S(0.45,D,1001,gate=0.8,pitch=60,**extra)+F(0.9,1001)+F(3.0,1000)+F(3.0,1001)
    x,sr=go(name+'_overlap',s,3.2)
    print(' overlap: at 0.55 s note48 %.4f note60 %.4f (both must sound); after 1001 freed at 0.9: note60 %.5f'%(has(x[:,0],sr,0.55,48),has(x[:,0],sr,0.55,60),has(x[:,0],sr,1.0,60)))
    print(' self-free: voice 1000 gone by 3.0 s:',notfound(1000),' rms 2.5-3.0 %.6f'%rms(x[:,0],sr,2.5,3.0))
    # 2 steal
    s=L()+S(0.1,D,1000,gate=0.8,pitch=48,**extra)+setp(0.5,1000,gate=-1.02)+F(0.7,1000)
    x,sr=go(name+'_steal',s,1.0)
    print(' steal: rms before %.4f, 30-80 ms after %.6f, freed:'%(rms(x[:,0],sr,0.4,0.5),rms(x[:,0],sr,0.53,0.58)),notfound(1000))
    # 3 same-instant pitch change, both orders; first 3 ms must hold no blip
    for order in ('s_new first','n_set first is impossible; pitch set after'):
        s=L()+S(0.1,D,1000,gate=0.8,pitch=40,**extra)+setp(0.1,1000,pitch=67)
        x,sr=go(name+'_same',s,0.9); a=int(0.1*sr)
        print(' same instant: f0 %.2f (67 wanted), note40 %.5f note67 %.4f, peak in first block %.6f'%(f0(x[a+2880:a+2880+8192,0],sr),has(x[:,0],sr,0.16,40),has(x[:,0],sr,0.16,67),np.max(np.abs(x[a:a+64,0])))); break
    # 4 gate level = loudness
    s=L()+S(0.1,D,1000,gate=0.2,pitch=60,**extra)+F(0.9,1000)+S(1.0,D,1001,gate=1.0,pitch=60,**extra)
    x,sr=go(name+'_level',s,1.9)
    print(' level: gate 0.2 rms %.4f, gate 1.0 rms %.4f'%(rms(x[:,0],sr,0.12,0.5),rms(x[:,0],sr,1.02,1.4)))
    # 5 pan and width over 8 channels: speaker 6 is pan 5/8 (PanAz, a ring) or 5/7 (PanX, a line)
    D8=name+'8_2'; L8=sc.bundle(0,[sc.message('/d_load',path.replace(name+'1_2.',name+'8_2.'))])
    for label,kw in [('PanAz pan 5/8 width 2',dict(voicepan=5/8,voicewidth=2,voicepanner=0)),('PanAz pan 5.5/8 width 2',dict(voicepan=5.5/8,voicewidth=2,voicepanner=0)),
                     ('PanAz pan 5/8 width 4',dict(voicepan=5/8,voicewidth=4,voicepanner=0)),('PanAz pan 1 (wraps)',dict(voicepan=1,voicewidth=2,voicepanner=0)),
                     ('PanX pan 5/7 width 2',dict(voicepan=5/7,voicewidth=2,voicepanner=1)),('PanX pan 1 (last)',dict(voicepan=1,voicewidth=2,voicepanner=1)),
                     ('PanX pan 0 (first)',dict(voicepan=0,voicewidth=2,voicepanner=1))]:
        x,sr=go(name+'_pan',L8+S(0.1,D8,1000,gate=0.8,pitch=60,**kw,**extra),0.6,8)
        r=[rms(x[:,c],sr,0.1,0.6) for c in range(8)]; m=max(r)
        print(' %-24s'%label,' '.join('%3d'%round(100*v/m) for v in r),' (% of loudest speaker, 1..8)')
    # 6 held note rings out and frees by itself
    s=L()+S(0.1,D,1000,gate=0.8,pitch=100,**extra)+F(25.0,1000)
    x,sr=go(name+'_ringout',s,25.2)
    last=np.nonzero(np.abs(x[:,0])>1e-5)[0]
    print(' held note 100 rings until %.1f s, freed by itself:'%(last[-1]/sr if len(last) else 0),notfound(1000))
    # 7 fixed slots: the 2-channel build as one synth, never frees, retriggers
    P=path.replace(name+'1_2.',name+'2_1.')
    s=sc.bundle(0,[sc.message('/d_load',P)])+S(0.1,name+'2_1',1000,**extra)
    for i,nt in enumerate([48,55,60]): s+=sc.bundle(0.3+0.6*i,[sc.message('/n_setn',1000,'pitch',2,float(nt),float(nt+7)),sc.message('/n_setn',1000,'gate',2,0.8,0.8)])+sc.bundle(0.6+0.6*i,[sc.message('/n_setn',1000,'gate',2,0.0,0.0)])
    s+=F(8.0,1000)
    x,sr=go(name+'_fixed',s,8.1,2)
    print(' fixed slots, 2 channels: f0 ch0',[round(f0(x[int((0.36+0.6*i)*sr):int((0.36+0.6*i)*sr)+8192,0],sr),1) for i in range(3)],'ch1',[round(f0(x[int((0.36+0.6*i)*sr):int((0.36+0.6*i)*sr)+8192,1],sr),1) for i in range(3)],'still there at 8 s:',not notfound(1000))

for source, name, extra in [('Source/PhysicalModelling/oteypiano.scd', 'OteyPiano', dict(rel=0.3)), ('Source/PhysicalModelling/mdapiano.scd', 'MDAPiano', dict(levels=1))]:
    for n, voice in ((1, 2), (8, 2), (2, 1)): defs = compile_exact(source, n, voice)
    suite(name, str(defs / name / (name + '1_2.scsyndef')), 1, extra)
