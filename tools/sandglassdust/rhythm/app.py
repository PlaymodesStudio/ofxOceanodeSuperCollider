# The app's rhythm chain offline, with the app's own SynthDef builds (gdefs/), sent the way scSynthdef does
# (arrays by /n_setn, audio cables as <name>_sel 1 + /n_mapan <name>_ar).
#   run(cfg) -> dict of stage taps (numpy, song time 60 s at index 0)
# cfg: src (npy mono, starts at song 60 s) | gate (True: the blackholes graph, Division 1, chance 0.5)
#      filt: None | ('bpf', {...}) today's BandpassFilter with the 1/8 random stepper | ('svf', {...}) etc.
#      comp: dict of CompressorPro controls or None ; msmax: dict or None ; dur ; seed (RandomValues Seed, 0 = fresh)
import os,struct,numpy as np
from rlib import Score,HERE,SR,LEAD,load,msg
G=HERE+'/gdefs'
def wavwrite(path,x):
    x=np.asarray(x,np.float32).reshape(len(x),-1); n,ch=x.shape
    open(path,'wb').write(b'RIFF'+struct.pack('<I',36+x.nbytes)+b'WAVEfmt '+struct.pack('<IHHIIHH',16,3,ch,SR,SR*ch*4,ch*4,32)+b'data'+struct.pack('<I',x.nbytes)+x.tobytes())
class App:
    def __init__(s):
        s.sc=Score(); s.nid=2000; s.bus=64
        for f in sorted(os.listdir(G)):
            if f.endswith('.scsyndef'): s.sc.add(0.0,'/d_recv',open(G+'/'+f,'rb').read())
        for f in ('play1','play2'): s.sc.add(0.0,'/d_recv',open(HERE+'/nrt/defs/%s.scsyndef'%f,'rb').read())
    def newbus(s,n=2): b=s.bus; s.bus+=max(n,2); return b
    def node(s,defn,ctl,arrays={},t=0.0):
        s.nid+=1; a=[]
        for k,v in ctl.items(): a+=[k,v]
        s.sc.add(t,'/s_new',defn,s.nid,1,0,*a)
        for k,v in arrays.items(): s.sc.add(t,'/n_setn',s.nid,k,len(v),*[float(x) for x in v])
        return s.nid
    def cable(s,node,name,bus,n=2,t=0.0):
        s.sc.add(t,'/n_set',node,name+'_sel',1); s.sc.add(t,'/n_mapan',node,name+'_ar',bus,n)
def run(cfg,name='app'):
    a=App(); sc=a.sc; dur=cfg.get('dur',156.0)
    src=np.load(cfg['src']).astype(np.float32)[:int(dur*SR)]
    if src.ndim==1: src=np.stack([src,src],1)
    wavwrite(HERE+'/nrt/src_%s.wav'%name,src); sc.add(0.0,'/b_allocRead',0,HERE+'/nrt/src_%s.wav'%name,0,0)
    taps={}; out=0
    def tap(bus,label,n=2):
        nonlocal out
        a.node('ChannelDuplicator2',{'in':bus,'out':out},{'idx':[0,1][:n] if n==2 else [0,0]}); taps[label]=(out,n); out+=2
    sb=a.newbus(); sc.add(LEAD,'/s_new','play2',a.nid+1,0,0,'out',sb,'buf',0); a.nid+=1
    tp={'beattransport':80.0-LEAD*80/60,'bpm':80.0,'playing':1.0,'barbeats':4.0}     # transport running from the start: beat 80 at song 60 s
    def stepper(division,lo,hi,seed,bias=0.5):
        b1=a.newbus(1); b2=a.newbus(1); b3=a.newbus(2)
        p=a.node('TransportPulse1',dict(tp,division=division,out=b1))
        r=a.node('RandomValues1',{'out':b2},{'min':[lo],'max':[hi],'bias':[bias],'iquantize':[0],'duplicate':[0],'reseed':[0],'seed':[seed]}); a.cable(r,'trigger',b1,1)
        d=a.node('ChannelDuplicator2',{'in':b2,'out':b3},{'idx':[0,0]})
        return b3
    cur=sb; tap(cur,'src')
    if cfg.get('gate',True):
        g=stepper(1,-0.5,0.5,cfg.get('gseed',0)); gb=a.newbus()
        if cfg.get('gdelay'):      # the gate 14 ms behind the grid, as Reaktor's blackholes plays in REAPER
            db_=a.newbus(); a.node('Delay2',{'in':g,'out':db_},{'delayms':[cfg['gdelay']]*2,'mix':[1.0,1.0]}); g=db_
        a.node('LogicOps2',{'in1':g,'in2':cur,'out':gb},{'operation':[10,10],'threshold':[0.0,0.0]}); cur=gb; tap(cur,'gate')
    f=cfg.get('filt')
    if f:
        kind,p=f; fb=a.newbus()
        if kind=='bpf':
            c=stepper(5,p.get('lo',20.0),p.get('hi',120.0),cfg.get('fseed',0)); tap(c,'cutp')
            n=a.node('BandpassFilter2',{'in':cur,'out':fb},{'cutp':[70,70],'q':[p.get('q',0.65)]*2,'amp':[1,1],'levels':[1,1]}); a.cable(n,'cutp',c,2)
        elif kind=='ramps':      # LiveBuffer's Filter Ramps (preset of note 82): band-pass, a new random cutoff every 1/8 (audio-rate step), top roll-off
            if p.get('lcg',True):    # Reaktor's own random: 32-bit LCG seed 0 per 1/8 pulse, mapped -1..1 -> From..To
                b1=a.newbus(1); b2=a.newbus(2); c=a.newbus(2)
                a.node('TransportPulse1',dict(tp,division=5,out=b1))
                r=a.node('CongruentialRandom1',{'out':b2},{'seed':[0.0],'reset':[0],'mode':[0]}); a.cable(r,'trigger',b1,1)
                d2=a.newbus(2); a.node('ChannelDuplicator2',{'in':b2,'out':d2},{'idx':[0,0]})
                a.node('Mapper2',{'in':d2,'out':c},{'mininput':[-1.0]*2,'maxinput':[1.0]*2,'minoutput':[p.get('from',92.43)]*2,'maxoutput':[p.get('to',19.18)]*2,'iquantize':[0,0]})
            else:
                c=stepper(5,p.get('lo',20.0),p.get('hi',92.5),cfg.get('fseed',0),bias=p.get('bias',0.4725))
            tap(c,'cutp')
            sv=a.newbus()
            n=a.node('CompensatedSVF2',{'in':cur,'out':sv},{'cutp':[70,70],'res':[p.get('res',0.75)]*2,'type':[1,1]}); a.cable(n,'cutp',c,2)
            if p.get('resmap'):    # resonance falling with the cutoff below about P 55, as Reaktor's band-pass does: cutoff -> Mapper -> Res (audio cable)
                p0,p1,r0,r1=p['resmap']; rb=a.newbus()
                a.node('Mapper2',{'in':c,'out':rb},{'mininput':[p0]*2,'maxinput':[p1]*2,'minoutput':[r0]*2,'maxoutput':[r1]*2,'iquantize':[0,0]}); a.cable(n,'res',rb,2)
            if p.get('sat') is not None:   # LiveBuffer's waveshaper (instrument on the same notes 76-83) as SoftSaturator after the low-pass
                st_=a.newbus()     # band-pass -> saturator -> low-pass (the waveshaper's own Filt low-pass comes after its curve)
                a.node('SoftSaturator2',{'in':sv,'out':st_},{'amount':[p['sat']]*2,'mix':[1.0,1.0]})
                a.node('Filter4Pole2',{'in':st_,'out':fb},{'cutp':[p.get('lpcut',118.0)]*2,'q':[p.get('lpq',2.0)]*2,'type':[0,0],'mix':[1,1],'fm_in':[0,0]})
            else:
                a.node('Filter4Pole2',{'in':sv,'out':fb},{'cutp':[p.get('lpcut',118.0)]*2,'q':[p.get('lpq',2.0)]*2,'type':[0,0],'mix':[1,1],'fm_in':[0,0]})
        elif kind=='svf':
            n=a.node('CompensatedSVF2',{'in':cur,'out':fb},{'cutp':[p['cutp']]*2,'res':[p['res']]*2,'type':[p['type']]*2})
        cur=fb; tap(cur,'filt')
    if cfg.get('pregain') is not None:
        pass
    if cfg.get('gain_db') is not None:   # a plain gain stage (LiveBuffer's -0.7 dB), done by the compressor's makeup when set
        pass
    c=cfg.get('comp')
    if c:
        cb=a.newbus(); arr={k.lower():[float(v)]*2 for k,v in c.items()}
        a.node('CompressorPro2',{'in':cur,'out':cb,'grout':a.newbus(),'sidechain':a.newbus()},arr); cur=cb; tap(cur,'comp')
    m=cfg.get('msmax')
    if m:
        mb=a.newbus(); arr={k.lower():[float(v)]*2 for k,v in m.items()}
        a.node('MSMax2',{'in':cur,'out':mb},arr); cur=mb; tap(cur,'msmax')
    o=HERE+'/nrt/%s.wav'%name; r=sc.render(o,dur+LEAD,nch=out)
    if r.returncode: print(r.stdout[-2000:])
    y=load(o); os.remove(o); os.remove(HERE+'/nrt/src_%s.wav'%name)
    return {k:y[:,i:i+n] for k,(i,n) in taps.items()}
