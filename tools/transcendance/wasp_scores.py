"""Generate FLHost inputs or convert the resulting stereo streams to WAV."""
import json, struct, sys
from pathlib import Path
import numpy as np
import soundfile as sf

root = Path(__file__).resolve().parents[2]
work = root/'output/FL11'
dest = root/'output/WASP-reference'
rate = 44100
bpm = 175
states = json.loads(Path(__file__).with_name('wasp-recovered.json').read_text())
names = ['WASP-2','WASP-3','WASP-4','WASP']
def score(base, data, notes, frames):
    events = []
    for pos, length, pitch, velocity in notes:
        events.extend([(pos,velocity,pitch),(pos+length,0,pitch)])
    events.sort()
    (work/(base+'.bin')).write_bytes(data)
    (work/(base+'.txt')).write_text(f'{rate} {bpm} {frames}\n'+''.join(
        f'{p} {k} {v}\n' for p,v,k in events))

def generate(flp):
    from build import arrange, legacy_notes
    from flp_events import events
    playlist = json.loads((root/'output/TRANSCENDANCE/source/recovered.json').read_text())['playlist']
    patterns = legacy_notes(flp)
    channel = None
    raw = {}
    for eid, block in events(flp):
        if eid == 64: channel = int.from_bytes(block,'little')
        if eid == 213 and channel in range(15,19) and len(block)==169:
            raw.setdefault(channel,block)
    def frame(tick): return round(tick*60*rate/(96*bpm))
    for ch in range(15,19):
        state = raw[ch]
        assert state == struct.pack('<42iB',*states[str(ch)].values())
        notes = arrange(patterns,playlist,ch)
        print(ch,len(notes),sorted(set(n['key'] for n in notes)))
        part = [(frame(n['position']),frame(n['position']+n['length'])-frame(n['position']),
                 n['key'],min(1,n['velocity']/128)) for n in notes]
        score(f'p{ch}',state,part,frame(6144)+rate*3)
        score(f'n{ch}',state,[(i*3*rate,rate,k,100/128) for i,k in enumerate([29,41,53,65])],12*rate)

    for label, ids in variants.items():
        data=bytearray(raw[15])
        for i in ids:
            data[4+i*4:8+i*4]=bytes(4)
        (work/(label+'.bin')).write_bytes(data)
        (work/(label+'.txt')).write_bytes((work/'n15.txt').read_bytes())

variants={'repeat':[], 'nodist':[37], 'nolfo':[27], 'single':[40], 'static':[27,40,37]}

def export():
    dest.mkdir(exist_ok=True)
    probes=dest/'probes'
    probes.mkdir(exist_ok=True)
    previews=[]
    listening=dest/'listening'
    listening.mkdir(exist_ok=True)
    def convert(base, target):
        b=work/base
        audio=np.fromfile(b.with_suffix('.f32'),'<f4').reshape(-1,2)
        frames=int(b.with_suffix('.txt').read_text().split()[2])
        assert len(audio)==frames and np.isfinite(audio).all()
        sent=[int(line.split('\t')[-1]) for line in b.with_suffix('.params').read_text().splitlines()]
        assert struct.pack('<41i',*sent)==b.with_suffix('.bin').read_bytes()[4:-1]
        peak=np.abs(audio).max()
        print(base,'peak',peak,'RMS',np.mean(audio**2)**.5)
        assert peak>1e-6
        sf.write(target,audio,rate,subtype='FLOAT')
        assert np.array_equal(audio,sf.read(target,dtype='float32')[0])
        return audio
    for ch,label in enumerate(names,15):
        for kind,desc in [('p','part'),('n','notes')]:
            base=f'{kind}{ch}'
            audio=convert(base,dest/f'{label}-{desc}.wav')
            if kind=='p':
                sf.write(listening/f'{label}.wav',audio*(.75/np.abs(audio).max()),rate,subtype='PCM_24')
                start=max(0,int((work/(base+'.txt')).read_text().splitlines()[1].split()[0])-rate//10)
                segment=audio[start:start+4*rate].copy()
                segment[-2205:]*=np.linspace(1,0,2205)[:,None]
                previews.append(segment*(.75/np.abs(segment).max()))
    for name in variants:
        convert(name,probes/f'{name}.wav')
    sf.write(dest/'Listen.wav',np.concatenate(previews),rate,subtype='PCM_24')

if __name__=='__main__':
    if len(sys.argv)==2: generate(Path(sys.argv[1]))
    else: export()
