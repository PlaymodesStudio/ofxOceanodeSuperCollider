#!/usr/bin/env python3
"""Render the Wave Track players: a clip that repeats its slice plays every pass,
and the grain player transposes."""
import pathlib
import struct
import subprocess
import sys
import tempfile
import wave
ROOT=pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/aliasingbox'))
from render_test import message,bundle,read_wav
DEFS=ROOT/'synthdefs/Defaults/WaveTrack/CompiledSynthdefs'
SCSYNTH='/Applications/SuperCollider.app/Contents/Resources/scsynth'
RATE=48000
START=.1   # the synth starts here; its slice is 1 s long (2 beats at 120 bpm)

def render(work,name,definition,controls,seconds,source='ramp.wav'):
    score=bundle(0,[message('/d_recv',definition.read_bytes()),message('/g_new',1,0,0),
                    message('/b_allocRead',0,str(work/source),0,0)])
    # As the node does: the synth exists first, and starts with one /n_set whose
    # changed jump counter latches the transport position sent with it.
    score+=bundle(START/2,[message('/s_new',definition.stem,1000,1,1,'buf0',0,'out',0)])
    score+=bundle(START,[message('/n_set',1000,'bpm',120.,'clipLenBeats',2.,'sourceFileDurationBeats',2.,
                                 'gain',1.,*controls,'jump',1.,'play',1.)])
    score+=bundle(START+seconds,[message('/g_freeAll',1)])
    osc=work/(name+'.osc');osc.write_bytes(score);wav=work/(name+'.wav')
    r=subprocess.run([SCSYNTH,'-N',str(osc),'_',str(wav),str(RATE),'WAV','float','-o','1','-i','0',
                      '-U','/Applications/SuperCollider.app/Contents/Resources/plugins'],capture_output=True,text=True,timeout=60)
    assert r.returncode==0 and 'FAILURE' not in r.stdout+r.stderr,r.stdout+r.stderr
    audio,channels,rate=read_wav(wav);assert channels==1 and rate==RATE
    render.audio=audio
    return lambda t:audio[round((START+t)*RATE)]

def pitch(work,name,definition,controls):
    # Hz of what plays between 0.2 and 0.8 s of a 400 Hz file, by its rising zero crossings.
    render(work,name,definition,controls,1.,'sine.wav')
    a=render.audio[round((START+.2)*RATE):round((START+.8)*RATE)]
    assert max(abs(v) for v in a)>.2,(name,'silent')
    return sum(1 for x,y in zip(a,a[1:]) if x<0<=y)/.6

with tempfile.TemporaryDirectory(prefix='wavetrack-loop-') as folder:
    work=pathlib.Path(folder)
    # One second rising from 0 to 1: a sample's value is its place in the slice.
    with wave.open(str(work/'ramp.wav'),'wb') as f:
        f.setnchannels(1);f.setsampwidth(2);f.setframerate(RATE)
        f.writeframes(b''.join(struct.pack('<h',round(32767*i/RATE)) for i in range(RATE)))
    plain=DEFS/'waveTrackPlayer/waveTrackPlayer1.scsyndef'
    stretch=DEFS/'waveTrackStretchPlayer/waveTrackStretchPlayer1.scsyndef'

    once=render(work,'once',plain,[],1.5)
    for t in (.1,.5,.9): assert abs(once(t)-t)<.002,(t,once(t))
    for t in (1.01,1.3): assert abs(once(t))<1e-6,(t,once(t))

    # 5 source beats of a 2-beat slice: two and a half passes, then silence.
    loop=render(work,'loop',plain,['playedBeats',5.,'beatTransport',0.],3.)
    for t in (.1,.5,.9,1.1,1.5,1.9,2.1,2.4): assert abs(loop(t)-t%1)<.002,(t,loop(t))
    for t in (2.51,2.8): assert abs(loop(t))<1e-6,(t,loop(t))

    # The first pass starts half a beat into the slice.
    offset=render(work,'offset',plain,['playedBeats',5.,'loopOffsetBeats',.5,'beatTransport',0.],3.)
    for t in (.1,.5,.9,1.1,1.5,2.1,2.4): assert abs(offset(t)-(t+.25)%1)<.002,(t,offset(t))
    assert abs(offset(2.6))<1e-6

    # A seek into the second pass (3 source beats in) lands there, and plays on to the end.
    seek=render(work,'seek',plain,['playedBeats',5.,'beatTransport',3.],1.5)
    for t in (.1,.4,.6,.9): assert abs(seek(t)-(t+.5)%1)<.002,(t,seek(t))
    assert abs(seek(1.05))<1e-6

    reverse=render(work,'reverse',plain,['playedBeats',5.,'beatTransport',0.,'reverse',1.],3.)
    for t in (.1,.5,1.1,1.5,2.4): assert abs(reverse(t)-(1-t%1))<.002,(t,reverse(t))

    grains=render(work,'grains',stretch,['playedBeats',5.,'beatTransport',0.],3.)
    for t in (.5,1.5,2.3): assert abs(grains(t)-t%1)<.08,(t,grains(t))
    assert abs(grains(2.8))<1e-6
    grainsOnce=render(work,'grainsOnce',stretch,[],1.5)
    assert abs(grainsOnce(.5)-.5)<.08 and abs(grainsOnce(1.3))<1e-6
    import math
    with wave.open(str(work/'sine.wav'),'wb') as f:
        f.setnchannels(1);f.setsampwidth(2);f.setframerate(RATE)
        f.writeframes(b''.join(struct.pack('<h',round(30000*math.sin(2*math.pi*400*i/RATE))) for i in range(RATE)))
    # (400 Hz: the regular grains of the stretch player comb some other pitches out.)
    def near(hz,want): assert abs(hz/want-1)<.03,(hz,want)
    near(pitch(work,'tape',plain,[]),400)
    near(pitch(work,'tapeSlow',plain,['playbackRate',.5]),200)
    # Timestretched: the file's pitch whatever the speed, times the transposition.
    near(pitch(work,'keep',stretch,['playbackRate',.5]),400)
    near(pitch(work,'keepUp',stretch,['playbackRate',.5,'pitchRate',2**(7/12)]),400*2**(7/12))
    # Tape speed, transposed: the pitch the speed gives, times the transposition.
    near(pitch(work,'tapeGrains',stretch,['keepPitch',0.]),400)
    near(pitch(work,'tapeUp',stretch,['keepPitch',0.,'pitchRate',2.]),800)
    near(pitch(work,'tapeSlowDown',stretch,['keepPitch',0.,'playbackRate',.5,'pitchRate',.5]),100)
print('PASS: one pass, repeats, loop offset, seek into a later pass, reverse, the stretch player and its transposition.')
