"""Measure SC against dry Wasp_Eng renders, with identical pitches and gates."""
import sys,json,time,subprocess
from pathlib import Path
import numpy as np, soundfile as sf
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'tools/aliasingbox'))
from render_test import message,bundle
work=Path('/tmp/transcendance')
package=root/'output/TRANSCENDANCE'
ref=root/'output/FL11'
dest=root/'output/WaspBox-comparison'
dest.mkdir(exist_ok=True)
sc=Path('/Applications/SuperCollider.app/Contents/Resources')
plugins=root/'ugens/OceanodeWasp'
defs=package/'Supercollider/Synthdefs/boxSynths/WaspBox'
sr=44100
names='osc1shape osc1coarse osc1fine osc2shape osc2coarse osc2fine osc3shape osc3amount oscmix pulsewidth fm ringmod ampattack ampdecay ampsustain amprelease filterattack filterdecay filtersustain filterrelease keytrack filtertype cutoff resonance filterenv lfo1shape lfo1target lfo1amount lfo1speed lfo1sync lfo1reset lfo2shape lfo2target lfo2amount lfo2speed lfo2sync lfo2reset distortion drive tone dualvoice'.split()

def render(test,old=False,stress=1,rate=44100,mono=False,outputs=1,stereo=False):
    # mono: every note on the first voice, so its two dual voices keep their history
    lines=(ref/(test+'.txt')).read_text().splitlines()
    dur=int(lines[0].split()[2])/sr
    ev={}
    def add(t,*m):ev.setdefault(t,[]).extend(m)
    voices=8 if test=='p18' and not old else 4
    # WaspBox<voices>_<outputs>: one output here, the dual voices summed as Wasp_Eng does
    name=('Wasp4_3' if test.endswith('18') else 'Wasp4_2') if old else 'WaspBox%d_%d'%(voices,outputs)
    path=(work/'wasp-efficient/0/Wasp' if old else defs)/(name+'.scsyndef')
    add(0,message('/d_recv',path.read_bytes()))
    for i in range(stress):
        add(.01,message('/s_new',name,100+i,0,0,'out',0))
    def send(t,k,v):add(t,message('/n_setn',0,k,voices,*map(float,v)))
    for k,v in zip(names,np.fromfile(ref/(test+'.bin'),'<i4',41,offset=4)):
        send(.02,k,[v]*voices)
    send(.02,'gain',[1]*voices)
    gate=[0]*voices;pitch=[60]*voices;idx=0
    for line in lines[1:]:
        f,k,v=map(float,line.split()[:3])
        t=.1+f/sr
        # optional fourth column: the voice's FCut, as wasp_probe takes it
        if v and len(line.split())>3:send(t,'notecut',[float(line.split()[3])*512]*voices)
        if stress>1:
            send(t,'pitch',[k]*voices);send(t,'gate',[v]*voices);continue
        if v:
            j=0 if mono else idx%voices;idx+=1;pitch[j]=k;gate[j]=v
            send(t,'pitch',pitch)
        else:
            for j in range(voices):
                if pitch[j]==k:gate[j]=0
        send(t,'gate',gate)
    add(.1+dur,message('/g_freeAll',0))
    score=work/'compare.osc'
    score.write_bytes(b''.join(bundle(t,ev[t]) for t in sorted(ev)))
    start=time.monotonic()
    r=subprocess.run([sc/'scsynth','-N',score,'_',work/'compare.wav',str(rate),'WAV','float','-o',str(voices),'-i','0','-D','0','-w','4096','-U',str(sc/'plugins')+':'+str(plugins)],capture_output=True,text=True)
    elapsed=time.monotonic()-start
    assert not r.returncode and not any(k in r.stdout+r.stderr for k in ['FAILURE','ERROR','exception','not installed']), (r.stdout+r.stderr)[:1200]
    x=sf.read(work/'compare.wav')[0]
    x=(x[:,:2] if stereo else x.sum(1))[round(.1*rate):][:round(dur*rate)]
    assert np.isfinite(x).all() and abs(x).max()>1e-5
    return x,elapsed

def measures(x):
    win=2048
    w=np.lib.stride_tricks.sliding_window_view(x,win)[::512]
    power=abs(np.fft.rfft(w*np.hanning(win)))**2
    env=np.sqrt((w*w).mean(1))
    edges=np.array([0,40,65,112,180,300,500,850,1400,2400,4000,8000,16000,22050])
    bins=np.round(edges*win/sr).astype(int)
    bands=np.array([power[:,a:b].sum() for a,b in zip(bins,bins[1:])])
    return env,10*np.log10(1e-10+bands/bands.sum())
if __name__=='__main__':
    work.mkdir(parents=True,exist_ok=True)
    listen=[]
    for test in sys.argv[1:] or ['n15','p15','n18','p18']:
        orig=np.fromfile(ref/(test+'.f32'),'<f4')[::2]
        clip=[orig]
        for old in ([True,False] if (work/'wasp-efficient/0/Wasp').exists() else [False]):
            x,t=render(test,old)
            clip.append(x)
            e,b=measures(orig);f,c=measures(x)
            print(test,'old' if old else 'box',round(t,3),'env',round(np.corrcoef(e,f)[0,1],3),'band dB',round(np.abs(b-c).mean(),2),'lvl',round(20*np.log10(x.std()/orig.std()),1))
            if not old:print('orig',b.round().astype(int),'\n box',c.round().astype(int))
        sf.write(dest/(test+'.wav'),np.concatenate([x*.78/max(abs(x)) for x in clip]),sr,subtype='PCM_24')

        if test in ['p15','p18']:
            for take in [orig,x]:
                out=take[:4*sr].copy()*(.78/max(abs(take)))
                out[-441:]*=np.linspace(1,0,441)
                listen.append(out)
    if listen:
        sf.write(dest/'Listen.wav',np.concatenate(listen),sr,subtype='PCM_24')
        sf.write(package/'WASP-preview.wav',np.concatenate(listen[1::2]),sr,subtype='PCM_24')
