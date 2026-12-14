"""Cut the isolated FL inserts into editable Wave Track clips at 175 BPM."""
from pathlib import Path
import wave

# (track, FL insert, clip boundaries in beats). TS404 has continuous delay tails.
PARTS = [
 ('Crash','cain',[(0,16)]),
 ('GOLEM','GOLEM2',[(31,42),(62.5,64)]),
 ('Track 53.6','Track 53.6',[(0,6),(32,38),(56,62)]),
 ('Jovica','TS404',[(5.5,21.5),(21.5,37.5),(37.5,53.5),(53.5,64)]),
 ('Amunt',None,[]),
 ('Hats','3xOsc #3_2',[(4,7),(12.5,15),(20,23),(28.5,31),(36.5,39),(44.5,47),(52.5,55)])]

def waves(out,refs,amunt):
 folder=out/'waves'
 folder.mkdir(exist_ok=True)
 result=[]
 for i,(name,insert,regions) in enumerate(PARTS):
  clips=[]
  if not insert:
   path=out/'samples/amunt.wav'
   with wave.open(str(path)) as f: length=f.getnframes()/f.getframerate()*175/60
   starts=[n['position']/96 for n in amunt]
   regions=[(t,min(t+length,next_t)) for t,next_t in zip(starts,starts[1:]+[64])]
  for j,(start,end) in enumerate(regions):
   if insert:
    path=folder/f'{name}-{j+1}.wav'
    if refs:
     with wave.open(str(refs/f'FL-reference_{insert}.wav')) as src, wave.open(str(path),'wb') as dst:
      sr=src.getframerate()
      first,last=[round(t*sr*60/175) for t in (start,end)]
      src.setpos(first)
      dst.setparams(src.getparams())
      dst.writeframes(src.readframes(last-first))
    if not path.exists(): raise FileNotFoundError(path)
    length=end-start
   clips.append(dict(id=f'timeline_clip_{100+i*100+j}',name=name,startBeat=start,durationBeats=end-start,
    contentDurationBeats=end-start,contentStretch=1,repeatContent=False,muted=False,lanes=[],
    waveFilePath=str(path),waveFileDurationBeats=length,waveSourceStartBeat=0,wavePlaybackRate=1,
    waveGain=.42 if insert else .32,waveTimestretch=False,waveReverse=False))
  result.append(dict(id=f'timeline_track_{11+i}',name=name,isWaveTrack=True,collapsed=False,
    waveVolume=1,waveVolumeAutomationEnabled=True,waveVolumePoints=[],waveVolumeTensions=[],
    bindings=[],noteGroups=[],clips=clips))
 return result
