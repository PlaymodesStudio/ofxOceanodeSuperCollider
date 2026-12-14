#!/usr/bin/env python3
"""Recover the edited TRANSCENDANCE FLP without altering either archive."""
import argparse,struct,json,pathlib,zipfile,hashlib,collections
from flp_events import events

def main():
 ap=argparse.ArgumentParser();ap.add_argument('archive');ap.add_argument('output');a=ap.parse_args();out=pathlib.Path(a.output);out.mkdir(parents=True,exist_ok=True)
 with zipfile.ZipFile(a.archive) as z:
  for n in z.namelist():
   if pathlib.Path(n).suffix.lower() in ['.flp','.wav']:(out/pathlib.Path(n).name).write_bytes(z.read(n))
 flp=next(out.glob('*.flp'));ev=list(events(flp));channels=[];cur=None;patterns=[];pat=None;playlist=[]
 # The FL trial save scrambles New IDs, but leaves rack order and playlist's pattern ordinals intact.
 # Nonempty modern runs matched against the legacy project by note content:
 nonempty_ordinals=[1,2,7,13,14,15,16,17,21,26]
 for id,b in ev:
  if id==64:
   cur={'index':len(channels),'source_id':int.from_bytes(b,'little'),'envs':[]};channels.append(cur)
  elif cur is not None:
   if id==201 and 'plugin' not in cur:cur['plugin']=b.decode('utf-16le').rstrip('\0')
   if id==203:cur.setdefault('name',b.rstrip(b'\0').decode('utf-16le',errors='replace') if False else b.decode('utf-16le').rstrip('\0'))
   if id==213 and 'oscillators' not in cur and cur.get('plugin')=='3x Osc':cur['oscillators']=list(struct.unpack_from('<23i',b))
   if id==218 and len(cur['envs'])<5:cur['envs'].append(list(struct.unpack_from('<17i',b)))
   if id==219:cur['levels']=list(struct.unpack_from('<5i',b))
   if id==145:cur['mixer_track']=int.from_bytes(b,'little')
  if id==65:pat={'source_id':int.from_bytes(b,'little')}
  if id==224:
   ns=[]
   for pos in range(0,len(b),24):
    p,flags,ch,length,key,grp,fine,unk,rel,midi,pan,vel,x,y=struct.unpack_from('<IHHIHH8B',b,pos)
    ns.append(dict(position=p,length=length,key=key,channel=ch,velocity=vel,pan=pan,mod_x=x,mod_y=y,flags=flags))
   pat.update(index=nonempty_ordinals[len(patterns)],notes=ns);patterns.append(pat)
  if id==233:
   assert len(b)%80==0
   for pos in range(0,len(b),80):
    p,base,item,length,track,group=struct.unpack_from('<IHHIHH',b,pos);flags=struct.unpack_from('<H',b,pos+18)[0];start,end=struct.unpack_from('<ii',b,pos+24)
    playlist.append(dict(position=p,pattern=item-base,length=length,track=499-track,flags=flags,start_offset=start,end_offset=end))
 result={'source_sha256':hashlib.sha256(flp.read_bytes()).hexdigest(),'bpm':175,'ppq':96,'length_beats':64,'channels':channels,'patterns':patterns,'playlist':playlist}
 (out/'recovered.json').write_text(json.dumps(result,indent=2));print([(c.get('name'),c.get('plugin'),c.get('mixer_track')) for c in channels]);print(len(patterns),'patterns',len(playlist),'playlist clips')
if __name__=='__main__':main()
