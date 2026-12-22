#!/usr/bin/env python3.14
# Mixes the interpreter's per-strip render with the preset's own mixer data and compares with REAPER.
import json, os, glob, sys
import numpy as np
from wavio import read
HERE=os.path.dirname(os.path.abspath(__file__))
P=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/Presets/GENERATIVE_MUSIC/204--SANDGLASSDUST')
SR=44100; LEAD=0.5; SPB=0.75
tl=json.load(open(P+'/timeline.json'))['timelines'][0]
mix=json.load(open(P+'/Macro_1/SC_Mixer_Pro_1.json')); strips=mix['mixerPro']['tracks']
x,_=read(HERE+'/nrt/sim.wav'); x=x[int(LEAD*SR):]; n=min(len(x),int(156*SR)); x=x[:n]
beats=np.arange(n)/SR/SPB
def curve_eval(l,bt):
    pts=l['curvePoints']; b=np.array([p['beat'] for p in pts]); v=np.array([p['value'] for p in pts])
    idx=np.clip(np.searchsorted(b,bt,side='right')-1,0,len(b)-1); nxt=np.clip(idx+1,0,len(b)-1)
    span=np.maximum(b[nxt]-b[idx],1e-12); fr=np.where(nxt==idx,0,np.clip((bt-b[idx])/span,0,1))
    return l['valueMin']+(l['valueMax']-l['valueMin'])*(v[idx]+(v[nxt]-v[idx])*fr)
levels={}
for t in tl['tracks']:
    bind={b['id']:b for b in t['bindings']}
    for c in t['clips']:
        for l in c['lanes']:
            if l['laneType']=='Curve' and 'SC_Mixer_Pro_1/' in bind[l['bindingIds'][0]]['parameterPath']:
                pname=bind[l['bindingIds'][0]]['parameterPath'].split('SC_Mixer_Pro_1/')[1].replace('\u200b','')
                si=[i for i,s in enumerate(strips) if s['name'].replace(' ','_')==pname][0]
                levels[si+1]=curve_eval(l,beats-c['startBeat'])
tid={t['name']:t['id'] for t in tl['tracks']}
gate=np.ones((len(strips),n))
for t in tl['tracks']:
    if not t.get('isMuteTrack'): continue
    g=np.ones(n)
    for c in t['clips']:
        for blk in c['lanes'][0]['multiGateRows'][0]:
            a=int(round((c['startBeat']+blk['startBeat'])*SPB*SR)); b=int(round((c['startBeat']+blk['startBeat']+blk['durationBeats'])*SPB*SR)); g[a:b]=0
    for i,s in enumerate(strips):
        hit=(tid.get(s['name']) not in t['muteTracks']) if t['muteAll'] else (tid.get(s['name']) in t['muteTracks'])
        if hit: gate[i]*=g
def hp(sig,fc):
    X=np.fft.rfft(sig,axis=0); f=np.fft.rfftfreq(len(sig),1/SR); s=1j*f/fc; H=s*s/(s*s+np.sqrt(2)*s+1); return np.fft.irfft(X*H[:,None],len(sig),axis=0)
out=np.zeros((n,2)); per={}
for i,s in enumerate(strips):
    y=x[:,2*i:2*i+2].copy()
    if s['hp']['on']: y=hp(y,s['hp']['freq'])
    lv=levels.get(i+1,s['level'])*mix['Gain_Vec'][i]
    p=s['balance']*0.5+0.5; y=y*np.array([np.sqrt(1-p),np.sqrt(p)])[None,:]*np.asarray(lv).reshape(-1,1)*gate[i][:,None]
    per[i+1]=y; out+=y
ML=mix['Master_Level']; out*=ML
np.save(HERE+'/nrt/mix.npy',out.astype(np.float32))
ref,_=read(HERE+'/ref2/sgd_00_Master.wav'); ref=ref[:n,:2]
db=lambda e:20*np.log10(e+1e-7)
def bands(v):
    N=1<<int(np.log2(len(v))); X=np.abs(np.fft.rfft(v[:N].sum(1)))**2; f=np.fft.rfftfreq(N,1/SR); e=[20,60,120,250,500,1000,2000,4000,8000,16000]
    return np.array([10*np.log10(X[(f>=a)&(f<b)].sum()+1e-12) for a,b in zip(e[:-1],e[1:])])
def report(name,y,r,w=3.0):
    k=int(len(y)//(w*SR)); W=int(w*SR)
    ey=np.sqrt((y[:k*W].reshape(k,W,2)**2).mean(1)); er=np.sqrt((r[:k*W].reshape(k,W,2)**2).mean(1)); act=er.max(1)>3e-4
    d=(db(ey)-db(er))[act]
    print('%-22s rms L/R mine %6.1f %6.1f  ref %6.1f %6.1f | per-%gs diff mean %5.1f %5.1f sd %4.1f %4.1f | bands %s'%(name,*db(np.sqrt((y**2).mean(0))),*db(np.sqrt((r**2).mean(0))),w,
          *(d.mean(0) if len(d) else (0,0)),*(d.std(0) if len(d) else (0,0)),np.round(bands(y)-bands(r),1)))
print('MASTER'); report('master',out,ref)
print('master peak mine %.2f ref %.2f'%(np.abs(out).max(),np.abs(ref).max()))
print('PER TRACK (strip output x master level  vs  REAPER stem folded to stereo x master gain)')
for f in sorted(glob.glob(HERE+'/ref2/sgd_*.wav')):
    i=int(os.path.basename(f).split('_')[1])
    if i==0 or i>18: continue
    st,_=read(f); st=st[:n]; fold=np.stack([(st[:,0]+st[:,1])/2,(st[:,2]+st[:,3])/2],1)*0.3213
    # the stems do not carry the master mute: apply the same master gate to the reference stem
    mg=np.ones(n)
    for t in tl['tracks']:
        if t.get('isMuteTrack') and t['muteAll']:
            for c in t['clips']:
                for blk in c['lanes'][0]['multiGateRows'][0]:
                    a=int(round((c['startBeat']+blk['startBeat'])*SPB*SR)); b=int(round((c['startBeat']+blk['startBeat']+blk['durationBeats'])*SPB*SR)); mg[a:b]=0
    NAMES={1:'ritme_3_molt',2:'KICK',3:'NOISE',4:'sinus A',5:'sinus B',6:'TERREMOTo',7:'CLICKS',8:'MONARK',9:'rhythm',10:'QuadFX',11:'Arpegi HIRAJOSHI',
           12:'SpaceSystem HIRAJOSHI',13:'PolyComb A',14:'PolyComb B',15:'MASS',16:'Glass A',17:'Glass B',18:'ATONALS'}
    pos=[k for k,s in enumerate(strips) if s['name']==NAMES[i]]
    if pos: report(NAMES[i],per[pos[0]+1]*ML,fold*mg[:,None])
# time-resolved master difference
W=SR*12; k=n//W
print('master level diff per 12 s (L):',np.round(db(np.sqrt((out[:k*W,0].reshape(k,W)**2).mean(1)))-db(np.sqrt((ref[:k*W,0].reshape(k,W)**2).mean(1))),1))
print('master level diff per 12 s (R):',np.round(db(np.sqrt((out[:k*W,1].reshape(k,W)**2).mean(1)))-db(np.sqrt((ref[:k*W,1].reshape(k,W)**2).mean(1))),1))
