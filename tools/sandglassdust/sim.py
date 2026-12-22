#!/usr/bin/env python3.14
# Plays the generated preset FILES through scsynth offline, the way the app would, and compares with the REAPER master.
import json, os, sys, base64, re, glob
import numpy as np
from nrtlib import *
from wavio import read
P=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Presets/GENERATIVE_MUSIC/204--SANDGLASSDUST')
DATA=P.split('/Presets/')[0]
SR=44100; LEAD=0.5; BPM=json.load(open(P+'/transport.json'))['bpm']; SPB=60/BPM
T_END=float(sys.argv[1]) if len(sys.argv)>1 else 208.0      # beats to render
ONLY=[int(x) for x in sys.argv[2].split(',')] if len(sys.argv)>2 else None
tl=json.load(open(P+'/timeline.json'))['timelines'][0]
SONG=P+'/Macro_1'; sconn=json.load(open(SONG+'/connections.json')); smods=json.load(open(SONG+'/modules.json'))
MIDX=json.load(open(SC+'/Synthdefs/Defaults/VSTMatrix/index.json'))
sc=Score()
def dload(path): sc.add(0.0,'/d_recv',open(path,'rb').read())
for f in ['Defaults/VST/vstStereo','Defaults/VSTMatrix/vstMatrix4_4s','Effect/Dynamics/CompressorPro/CompressorPro2','Routing/ChannelMapper/ChannelMapper2',
          'Routing/ChannelMapper/ChannelMapper4','Mixing/AudioMerge/AudioMerge2_3','Effect/Dynamics/LinearGain/LinearGain2']:
    dload(SC+'/Synthdefs/'+f+'.scsyndef')
dload(SC+'/Synthdefs/Effect/Filter/BandpassFilter/BandpassFilter2.scsyndef'); dload(HERE+'/nrt/defs/sgdPlay2.scsyndef'); dload(HERE+'/nrt/defs/sgdPlay4b.scsyndef')
os.makedirs(HERE+'/nrt/tmp',exist_ok=True)
_n={'node':2000,'bus':200,'buf':0}
def newnode(): _n['node']+=1; return _n['node']
def newbus(): _n['bus']+=8; return _n['bus']
def setn(node,name,vals): sc.add(0.0,'/n_setn',node,name,len(vals),*[float(v) for v in vals])
def bt(b): return LEAD+b*SPB
def curve_eval(l,beats):
    pts=l['curvePoints']; b=np.array([p['beat'] for p in pts]); v=np.array([p['value'] for p in pts])
    # two points on one beat = a jump: the later one holds from that beat on
    order=np.arange(len(b)); out=np.empty(len(beats))
    idx=np.searchsorted(b,beats,side='right')-1; idx=np.clip(idx,0,len(b)-1)
    nxt=np.clip(idx+1,0,len(b)-1); span=np.maximum(b[nxt]-b[idx],1e-12); fr=np.clip((beats-b[idx])/span,0,1)
    fr=np.where(nxt==idx,0,fr); y=v[idx]+(v[nxt]-v[idx])*fr
    return l['valueMin']+(l['valueMax']-l['valueMin'])*y
vstinfo={}   # (macro, nodekey) -> (synth node id, defname)
def make_vst(mdir,key,inbus,outbus):
    j=json.load(open(mdir+'/'+key+'.json')); vn=list(j['vstNodes'].values())[0]; node=newnode()
    tmp=HERE+'/nrt/tmp/%d.vstpreset'%node; open(tmp,'wb').write(base64.b64decode(vn['fxpData']))
    if j.get('Matrix_Mode')=='1':
        d='vstMatrix%s_%ss'%(j['N_Chan'],j['Plugin_Channels']); IDX[d]=MIDX[d]
        sc.add(0.0,'/s_new',d,node,1,0,'in',inbus,'out',outbus,'mix',1.0)
        setn(node,'inMap',j['In_Map']); setn(node,'outMap',j['Out_Map']); setn(node,'thruMap',j['Thru_Map'])
    else:
        d='vstStereo'; IDX[d]=2; sc.add(0.0,'/s_new',d,node,1,0,'in',inbus,'out',outbus,'mix',1.0)
    sc.ucmd(0.0,node,d,'/open',vn.get('currentPluginKey') or vn['currentPluginPath'],0,0,0)
    sc.ucmd(0.0,node,d,'/program_read',tmp,0)
    if j.get('Sync_To_Transport')=='1':
        sc.ucmd(0.0,node,d,'/tempo',float(BPM)); sc.ucmd(0.0,node,d,'/transport_set',float(j['Beat_Offset'])-LEAD/SPB); sc.ucmd(0.0,node,d,'/transport_play',1.0)
    for idx,pv in vn.get('vstParameters',{}).items(): sc.ucmd(0.05,node,d,'/set',int(idx),float(pv['value']))
    return node,d,{pv['name']:int(i) for i,pv in vn.get('vstParameters',{}).items()}
def generic(mdir,key,ins,outbus):
    j=json.load(open(mdir+'/'+key+'.json')); node=newnode(); n=int(j['N_Chan'])
    if key.startswith('SC_CompressorPro'):
        sc.add(0.0,'/s_new','CompressorPro%d'%n,node,1,0,'in',ins.get('In',190),'sidechain',ins.get('Sidechain',190),'out',outbus,'grout',196)
        for k,v in j.items():
            if k in('N_Chan','expanded'): continue
            setn(node,k.lower(),[v]*n)
    elif key.startswith('SC_ChannelMapper'):
        sc.add(0.0,'/s_new','ChannelMapper%d'%n,node,1,0,'in',ins['In'],'out',outbus); setn(node,'mapping',j['Mapping']); setn(node,'gaincomp',j['Gaincomp'])
    elif key.startswith('SC_LinearGain'):
        sc.add(0.0,'/s_new','LinearGain%d'%n,node,1,0,'in',ins['In'],'out',outbus); setn(node,'gain',[j['Gain']]*n)
    elif key.startswith('SC_BandpassFilter'):
        sc.add(0.0,'/s_new','BandpassFilter%d'%n,node,1,0,'in',ins['In'],'out',outbus); setn(node,'q',[j['Q'][0]]*n)
        # its cutoff is cabled from Random Values, fired by a Phasor every (Div/Mult) beats: stepped here the same way
        ph=json.load(open(mdir+'/Phasor_1.json')); rv=json.load(open(mdir+'/Random_Values_1.json')); step=float(ph['Div'])/float(ph['Mult'])
        rng=np.random.default_rng(7)
        for b in np.arange(0,T_END,step): sc.add(bt(b),'/n_setn',node,'cutp',n,*[float(rng.uniform(float(rv['Min']),float(rv['Max'])))]*n)
    elif key.startswith('SC_AudioMerge'):
        sc.add(0.0,'/s_new','AudioMerge%d_%s'%(n,j['nInputs']),node,1,0,'in1',ins['In1'],'in2',ins['In2'],'in3',ins['In3'],'out',outbus)
    else: raise Exception(key)
    return node
def incoming(conn,dst):
    r={}
    for s,ports in conn.items():
        for sp,d in ports.items():
            for dn,dps in d.items():
                if dn==dst:
                    for dp in dps: r[dp]=(s,sp)
    return r
tracks_by_canvas={}
for t in tl['tracks']:
    if t.get('channelCanvas'): tracks_by_canvas[t['channelCanvas']]=t
macro_out={}
for k in sorted(int(x) for x in smods['Macro']):
    mdir=SONG+'/Macro_%d'%k; conn=json.load(open(mdir+'/connections.json')); mods=json.load(open(mdir+'/modules.json'))
    keys=[typ.replace(' ','_')+'_%d'%int(n) for typ,inst in mods.items() for n in inst]
    # chain order: follow from source to router
    CONTROL=('Phasor','Random_Values')      # control-rate nodes: no synth, no audio
    outbus={x:None for x in keys if x.startswith(CONTROL)}; order=[]; pending=[x for x in keys if not x.startswith(('Router',)+CONTROL)]
    while pending:
        for x in list(pending):
            inc=incoming(conn,x)
            if all(s in outbus for s,_ in inc.values()): 
                order.append(x); pending.remove(x); outbus[x]=newbus(); break
        else: raise Exception('cycle '+mdir)
    KNOWN=('SC_VST','SC_Timeline_Wave_Track','SC_CompressorPro','SC_ChannelMapper','SC_LinearGain','SC_AudioMerge','SC_BandpassFilter','SC_analogBox')
    if any(not x.startswith(KNOWN) for x in order):       # a macro of native nodes this interpreter does not play: its strip stays silent
        rin=incoming(conn,'Router_ScBus_1'); macro_out['Macro_%d'%k]=newbus(); continue
    canvas='Macro 1 / Macro %d'%k; t=tracks_by_canvas.get(canvas)
    active = (ONLY is None) or (k in ONLY)
    for x in order:
        inc=incoming(conn,x); ins={dp:outbus[s] for dp,(s,sp) in inc.items() if outbus[s] is not None}
        if not active: continue
        if x.startswith('SC_analogBox'): continue          # (native Box: not played by this interpreter, its strip stays silent)
        if x.startswith('SC_Timeline_Wave_Track'):
            for c in t['clips']:
                if c['startBeat']>=T_END: continue
                f=DATA+'/'+c['waveFilePath']; _n['buf']+=1; b=_n['buf']; xw,_=read(f); ch=xw.shape[1]
                sc.add(0.0,'/b_allocRead',b,f,0,0)
                sc.add(bt(c['startBeat']),'/s_new','sgdPlay2' if ch==2 else 'sgdPlay4b',newnode(),0,0,'out',outbus[x],'buf',b,'amp',float(c['waveGain']))
        elif x.startswith('SC_VST'):
            node,d,pub=make_vst(mdir,x,ins.get('In',190),outbus[x]); vstinfo[(canvas,x)]=(node,d,pub)
        else: generic(mdir,x,ins,outbus[x])
    rin=incoming(conn,'Router_ScBus_1'); macro_out['Macro_%d'%k]=outbus[rin['Value'][0]]
# timeline: notes and plugin parameter curves
for t in tl['tracks']:
    for b in t['bindings']: pass
    bind={b['id']:b for b in t['bindings']}
    for c in t['clips']:
        for l in c['lanes']:
            if l['laneType']=='PianoRoll':
                path=bind[l['pianoGateBindingId']]['parameterPath']; canvas,rest=path.split('::'); key=rest.split('/')[0]
                if (canvas,key) not in vstinfo: continue
                node,d,_=vstinfo[(canvas,key)]
                for nt in l['pianoNotes']:
                    b0=c['startBeat']+nt['startBeat']
                    if b0>=T_END: continue
                    vel=max(1,int(nt['velocity']*127.0))
                    sc.note(node,d,bt(b0),nt['durationBeats']*SPB,int(nt['pitch']),vel)
            elif l['laneType']=='Curve':
                path=bind[l['bindingIds'][0]]['parameterPath']; canvas,rest=path.split('::'); key,par=rest.split('/')
                if (canvas,key) not in vstinfo: continue
                node,d,pub=vstinfo[(canvas,key)]; name=[n for n in pub if n.replace(' ','_')==par][0]
                beats=np.arange(0,T_END,1/60/SPB); vals=curve_eval(l,beats-c['startBeat']); last=None
                for bb,v in zip(beats,vals):
                    if last is None or abs(v-last)>1e-5: sc.ucmd(bt(bb),node,d,'/set',pub[name],float(v)); last=v
# Song canvas nodes other than macros / mixer / output, in dependency order
skeys=[typ.replace(' ','_')+'_%d'%int(n) for typ,inst in smods.items() for n in inst]
sout=dict(macro_out); pend=[x for x in skeys if not x.startswith(('Macro_','SC_Mixer_Pro','SC_Output'))]
while pend:
    for x in list(pend):
        inc=incoming(sconn,x)
        if all(s in sout for s,_ in inc.values()):
            ob=newbus(); 
            if ONLY is None or 15 in ONLY: generic(SONG,x,{dp:sout[s] for dp,(s,sp) in inc.items()},ob)
            sout[x]=ob; pend.remove(x); break
    else: raise Exception('song cycle')
mix=json.load(open(SONG+'/SC_Mixer_Pro_1.json')); strips=mix['mixerPro']['tracks']; minc=incoming(sconn,'SC_Mixer_Pro_1')
# each strip's source, adapted the way its "adapt" says, lands on two output channels
for i,s in enumerate(strips):
    src=sout[minc[s['name']][0]]; node=newnode()
    if os.environ.get('RAWMASS') and s['name']=='MASS': src=macro_out['Macro_15']
    if s['adapt'][0]==2:   # Blocks 4 -> 2: (c1+c2)/sqrt2 ; ChannelMapper gives (c1+c2)/2, the sqrt2 is put back below
        tb=newbus()
        sc.add(0.0,'/s_new','ChannelMapper4',node,1,0,'in',src,'out',tb); setn(node,'mapping',[1,1,2,2]); setn(node,'gaincomp',[1,1,1,1])
        n2=newnode(); sc.add(0.0,'/s_new','LinearGain2',n2,1,0,'in',tb,'out',2*i); setn(n2,'gain',[2**0.5]*2)
    else:
        sc.add(0.0,'/s_new','LinearGain2',node,1,0,'in',src,'out',2*i); setn(node,'gain',[1.0,1.0])
out=HERE+'/nrt/sim.wav'; dur=LEAD+T_END*SPB+1.0
r=sc.render(out,dur,nch=2*len(strips))
txt='\n'.join(l for l in r.stdout.split('\n') if 'nextOSC' not in l and 'not found' not in l)
print('scsynth exit',r.returncode); import collections; print(collections.Counter(l for l in r.stdout.split(chr(10)) if 'nextOSC' not in l).most_common(12))
